// The scene dock (Godot's "Scene" panel): the node tree of the open scene.
//
// - click: select (the inspector shows it, the 3D view shows its handles)
// - double click: look at it in the 3D view
// - drag a node onto another: it becomes that node's child (its place in the world stays)
// - right click: add child / rename / duplicate / copy / paste / up / down / out of the parent / hide / delete
// - "+ ノードを追加": the list of node classes (ClassDB), as a tree like Godot's "Create New Node"
//
// Groups and markers (3D nodes that are not objects) are drawn as small diamonds in the 3D view,
// so they can be clicked there too.

#include <algorithm>
#include <cstring>
#include <functional>

#include <imgui.h>

#include "devibe/nodes/transform.h"
#include "devibe/platform/window.h"
#include "devibe/scene/components.h"
#include "devibe/scene/picking.h"
#include "devibe/ui/theme.h"
#include "editor.h"
#include "modules.h"

namespace devibe::app {

namespace {
const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

std::string classLabel(bool ja, const std::string& type) {
  const nodes::ClassInfo* c = nodes::ClassDB::instance().find(type);
  if (!c) return type + (ja ? "（知らない種類）" : " (unknown)");
  return ja && !c->labelJa.empty() ? c->labelJa : c->name;
}

constexpr const char* kDragPayload = "DEVIBE_NODE";

// The color of the small square in front of a node's name: what kind of thing it is, at a glance
// (the same colors as the place panel and the content browser use).
ImVec4 chipColor(const nodes::Node& n) {
  const nodes::ClassDB& db = nodes::ClassDB::instance();
  const std::string& t = n.type();
  auto isA = [&](const char* base) { return db.exists(base) && db.isA(t, base); };
  if (isA("Light3D")) return ui::palette().accentYellow;
  if (isA("PostProcessVolume3D")) return ui::palette().accentPurple;
  if (isA("Sequence") || isA("Camera3D") || isA("Camera2D")) return ui::assetColor(ui::AssetColor::Sequence);
  if (t.find("Particle") != std::string::npos) return ui::assetColor(ui::AssetColor::Particle);
  if (t.find("Collision") != std::string::npos) return ui::palette().accentGreen;
  if (t.find("AudioStream") != std::string::npos) return ui::assetColor(ui::AssetColor::Audio);
  if (isA("Player3D")) return ui::palette().accentPink;
  if (isA("VisualInstance3D")) return ui::assetColor(ui::AssetColor::Mesh);
  switch (n.family()) {
    case nodes::Family::Spatial3D: return ui::palette().accentRed;
    case nodes::Family::Canvas2D: return ui::palette().accentBlue;
    case nodes::Family::Control: return ui::assetColor(ui::AssetColor::Ui);
    default: break;
  }
  return ui::palette().accentGray;
}

// "sun" finds "Sun": letters are compared without their case (other writing systems as they are).
bool containsNoCase(const std::string& text, const std::string& part) {
  auto lower = [](std::string s) {
    for (char& c : s)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
  };
  return lower(text).find(lower(part)) != std::string::npos;
}
}  // namespace

// ---------------------------------------------------------------- 3D view: diamonds for non-object nodes

glm::vec2 Editor::projectToScreen(glm::vec3 world, bool* inFront) const {
  const platform::Input& in = window_.input();
  const glm::vec2 size{in.windowWidth(), in.windowHeight()};
  const float aspect = size.y > 0.0f ? size.x / size.y : 1.0f;
  const glm::vec4 clip = camera_.projection(aspect) * camera_.view() * glm::vec4(world, 1.0f);
  if (inFront) *inFront = clip.w > 1e-4f;
  if (std::abs(clip.w) < 1e-6f) return glm::vec2{-1e6f};
  const glm::vec2 ndc = glm::vec2(clip) / clip.w;
  return {(ndc.x * 0.5f + 0.5f) * size.x, (0.5f - ndc.y * 0.5f) * size.y};
}

namespace {
bool isMarkerNode(const nodes::Node& n, const scene::NodeWorld& world) {
  return n.parent() && n.family() == nodes::Family::Spatial3D && world.entityOf(n.id()) == ecs::kNullEntity &&
         !scene::isWorldClass(n.type()) && nodes::isVisibleInTree(n);
}
}  // namespace

void Editor::drawNodeMarkers() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const ImVec4 view = gameViewRect();
  for (const nodes::Node* n : tree_.all()) {
    if (!isMarkerNode(*n, world_)) continue;
    bool front = false;
    const glm::vec2 p = projectToScreen(nodes::globalPosition3D(*n), &front);
    if (!front || p.x < view.x || p.y < view.y || p.x > view.x + view.z || p.y > view.y + view.w) continue;
    const bool sel = n->id() == selNode_;
    const float r = sel ? 8.0f : 6.0f;
    const ImU32 col = sel ? IM_COL32(255, 220, 60, 255) : IM_COL32(240, 150, 60, 230);
    const ImVec2 c{p.x, p.y};
    dl->AddQuadFilled({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, IM_COL32(0, 0, 0, 120));
    dl->AddQuad({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, col, 2.0f);
    if (sel) dl->AddText({c.x + r + 4, c.y - 8}, col, n->name().c_str());
  }
}

nodes::NodeId Editor::pickNodeMarker(glm::vec2 mouse) const {
  nodes::NodeId best = nodes::kNoNode;
  float bestD = 10.0f;  // pixels
  for (const nodes::Node* n : tree_.all()) {
    if (!isMarkerNode(*n, world_)) continue;
    bool front = false;
    const glm::vec2 p = projectToScreen(nodes::globalPosition3D(*n), &front);
    const float d = glm::distance(p, mouse);
    if (front && d < bestD) {
      bestD = d;
      best = n->id();
    }
  }
  return best;
}

// ---------------------------------------------------------------- new nodes

void Editor::initNewNode(nodes::Node& n) {
  // in front of the camera, on what is there (like dropping it into the view)
  glm::vec3 spot = camera_.target;
  const float grid = settings_.gridSnap ? settings_.gridSize : 0.0f;
  spot.x = scene::snapToGrid(spot.x, grid);
  spot.z = scene::snapToGrid(spot.z, grid);
  spot.y = scene::surfaceHeightAt(reg_, {spot.x, spot.z});
  if (auto d = scene::objectOfNode(n)) {
    scene::ObjectData o = scene::makeDefaultObject(d->kind, spot);
    if (d->kind == scene::PrefabKind::PostVolume) o.volume = scene::PostVolume{};
    scene::writeObjectToNode(n, o);
  } else if (n.family() == nodes::Family::Spatial3D) {
    nodes::setGlobalPosition3D(n, spot);
  } else if (n.family() == nodes::Family::Canvas2D) {
    // the middle of the 2D view (or of the game screen)
    const ImVec4 v = gameViewRect();
    const glm::vec2 c = view2D_ ? screenToCanvas({v.x + v.z * 0.5f, v.y + v.w * 0.5f}) : nodes::kBaseViewport * 0.5f;
    nodes::setGlobalPosition2D(n, glm::round(c));
  } else if (n.family() == nodes::Family::Control && !(n.parent() && n.parent()->family() == nodes::Family::Control)) {
    // a UI root: the whole game screen, like a new Godot UI scene
    if (n.isA("Container") || n.type() == "Control") {
      n.set("anchors_preset", 16);  // full rect
    }
  }
  if (initNodeHook_) initNodeHook_(n);  // modules (2D, UI) place their nodes
  // modules complete their nodes (a particle system gets its first emitter, a camera sees what the view sees)
  sandbox_modules::EditorHost host = moduleHost(true);
  sandbox_modules::nodeCreated(tree_, n, view2D_ ? nullptr : &host.view);
}

// ---------------------------------------------------------------- the dock

void Editor::drawSceneDock(bool ja) {
  if (!ImGui::Begin(T(ja, "シーン###outliner", "Scene###outliner"), nullptr, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  if (ImGui::Button(T(ja, "+ ノードを追加", "+ Add node"))) {
    addNodePopup_ = true;
  }
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", T(ja, "選んでいるノードの子として足します（Ctrl+A）", "Adds a child of the selected node (Ctrl+A)"));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", T(ja, "名前で絞り込む", "Filter"), outlinerFilter_, sizeof(outlinerFilter_));
  const std::string filter = outlinerFilter_;

  bool changed = false;  // a finished edit: one undo step
  nodes::NodeId toDelete = nodes::kNoNode, toDuplicate = nodes::kNoNode;

  auto keepPlaceReparent = [&](nodes::Node& n, nodes::NodeId parent, int index) {
    const glm::mat4 world3 = nodes::globalTransform3D(n);
    const glm::vec2 world2 = nodes::globalPosition2D(n);
    const std::string before = n.path();
    if (!tree_.reparent(n.id(), parent, index)) return false;
    if (n.family() == nodes::Family::Spatial3D) nodes::setGlobalTransform3D(n, world3);
    if (n.isA("Node2D")) nodes::setGlobalPosition2D(n, world2);
    nodePathChanged(before, n);  // sequences that move it follow it to its new place in the tree
    return true;
  };

  auto contextMenu = [&](nodes::Node& n) {
    if (!ImGui::BeginPopupContextItem("##ctx")) return;
    selectNode(n.id());
    if (ImGui::MenuItem(T(ja, "子ノードを追加", "Add child node"))) addNodePopup_ = true;
    if (ImGui::MenuItem(T(ja, "名前を変える", "Rename"))) {
      renaming_ = n.id();
      std::snprintf(renameBuf_, sizeof(renameBuf_), "%s", n.name().c_str());
    }
    const bool isRoot = n.parent() == nullptr;
    if (ImGui::MenuItem(T(ja, "複製", "Duplicate"), "Ctrl+D", false, !isRoot)) toDuplicate = n.id();
    if (ImGui::MenuItem(T(ja, "コピー", "Copy"), nullptr, false, !isRoot)) nodeClipboard_ = tree_.branchToJson(n.id());
    if (ImGui::MenuItem(T(ja, "貼り付け（子として）", "Paste as child"), nullptr, false, !nodeClipboard_.empty())) {
      if (nodes::Node* p = tree_.pasteBranch(nodeClipboard_, &n)) {
        // pasted objects keep their place; a second player becomes a paper person
        for (nodes::Node* d : tree_.all())
          if ((d == p || p->isAncestorOf(*d)) && scene::isPlayerNode(*d)) tree_.changeType(d->id(), "Sprite3D");
        selectNode(p->id());
        changed = true;
      }
    }
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "上へ", "Move up"), nullptr, false, !isRoot && n.indexInParent() > 0)) {
      tree_.moveTo(n.id(), n.indexInParent() - 1);
      changed = true;
    }
    if (ImGui::MenuItem(T(ja, "下へ", "Move down"), nullptr, false,
                        !isRoot && n.indexInParent() + 1 < static_cast<int>(n.parent()->childCount()))) {
      tree_.moveTo(n.id(), n.indexInParent() + 1);
      changed = true;
    }
    if (ImGui::MenuItem(T(ja, "親の外へ出す", "Move out of parent"), nullptr, false, !isRoot && n.parent()->parent())) {
      nodes::Node* gp = n.parent()->parent();
      changed |= keepPlaceReparent(n, gp->id(), n.parent()->indexInParent() + 1);
    }
    const nodes::PropertyInfo* vis = nodes::ClassDB::instance().property(n.type(), "visible");
    if (vis && ImGui::MenuItem(n.getBool("visible") ? T(ja, "隠す", "Hide") : T(ja, "表示する", "Show"))) {
      n.set("visible", !n.getBool("visible"));
      changed = true;
    }
    if (isRoot && ImGui::BeginMenu(T(ja, "根の種類を変える", "Change root type"))) {
      for (const char* t : {"Node3D", "Node2D", "Control", "Node"}) {
        if (!nodes::ClassDB::instance().exists(t)) continue;
        if (ImGui::MenuItem(classLabel(ja, t).c_str(), t, n.type() == t)) {
          tree_.changeType(n.id(), t);
          changed = true;
        }
      }
      ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "削除", "Delete"), "Del", false, !isRoot)) toDelete = n.id();
    ImGui::EndPopup();
  };

  // The round mark at the right end of a row: filled = shown, a ring = hidden. A click shows / hides
  // the node (and with it its children), like the eye in Unreal's Outliner.
  auto visibilityMark = [&](nodes::Node& n) {
    if (renaming_ == n.id() || !nodes::ClassDB::instance().property(n.type(), "visible")) return;
    const float size = ImGui::GetFrameHeight();
    const float scrollbar = ImGui::GetScrollMaxY() > 0.0f ? ImGui::GetStyle().ScrollbarSize : 0.0f;
    ImGui::SameLine(ImGui::GetWindowWidth() - scrollbar - size - 2.0f);
    const bool shown = n.getBool("visible");
    if (ImGui::InvisibleButton("##visible", ImVec2{size, size})) {
      n.set("visible", !shown);
      changed = true;
    }
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetTooltip("%s", shown ? T(ja, "表示中（クリックで隠す）", "Shown (click to hide)") : T(ja, "隠している（クリックで表示）", "Hidden (click to show)"));
    const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
    const ImVec2 middle{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f};
    const ImVec4& tone = hovered ? ui::palette().accentWhite : ui::palette().foregroundDim;
    const ImU32 color = ImGui::ColorConvertFloat4ToU32(tone);
    if (shown && nodes::isVisibleInTree(n)) ImGui::GetWindowDrawList()->AddCircleFilled(middle, size * 0.17f, color);
    else ImGui::GetWindowDrawList()->AddCircle(middle, size * 0.17f, color, 0, shown ? 1.0f : 1.6f);  // (a thin ring: hidden by a parent)
  };

  auto rowLabel = [&](nodes::Node& n) {
    ImGui::SameLine(0.0f, 0.0f);
    ui::colorChip(chipColor(n));
    if (renaming_ == n.id()) {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
      if (ImGui::InputText("##rename", renameBuf_, sizeof(renameBuf_),
                           ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
        const std::string before = n.path();
        if (renameBuf_[0] && tree_.rename(n.id(), renameBuf_)) {
          nodePathChanged(before, n);
          changed = true;
        }
        renaming_ = nodes::kNoNode;
      } else if (ImGui::IsItemDeactivated()) {
        renaming_ = nodes::kNoNode;
      }
      return;
    }
    const bool shown = nodes::isVisibleInTree(n);
    // (the words stop before the show / hide mark at the right end of the row)
    const float mark = ImGui::GetFrameHeight();
    const float scrollbar = ImGui::GetScrollMaxY() > 0.0f ? ImGui::GetStyle().ScrollbarSize : 0.0f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::PushClipRect(ImVec2{at.x - 2.0f, at.y - 2.0f},
                        ImVec2{ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - scrollbar - mark - 6.0f, at.y + mark + 2.0f}, true);
    ImGui::AlignTextToFramePadding();
    if (shown) ImGui::TextUnformatted(n.name().c_str());
    else ImGui::TextDisabled("%s", n.name().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%s%s", classLabel(ja, n.type()).c_str(), shown ? "" : T(ja, "  （隠れている）", "  (hidden)"));
    ImGui::PopClipRect();
  };

  auto clickAndDrag = [&](nodes::Node& n) {
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
      selectNode(n.id());
      tool_ = Tool::Select;
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) focusSelection();
    }
    if (n.parent() && ImGui::BeginDragDropSource()) {
      const nodes::NodeId id = n.id();
      ImGui::SetDragDropPayload(kDragPayload, &id, sizeof(id));
      ImGui::Text("%s", n.name().c_str());
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
      if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(kDragPayload)) {
        nodes::NodeId moved = 0;
        std::memcpy(&moved, pl->Data, sizeof(moved));
        if (nodes::Node* m = tree_.find(moved)) {
          if (keepPlaceReparent(*m, n.id(), -1)) {
            setStatus(m->name() + " を " + n.name() + " の子にしました");
            changed = true;
          }
        }
      }
      ImGui::EndDragDropTarget();
    }
  };

  int listed = 0;
  ImGui::BeginChild("##tree", ImVec2{0, -ImGui::GetFrameHeightWithSpacing()});
  if (!filter.empty()) {
    // flat list of the matches, with where they are (the name, the kind or its Japanese name; any case)
    for (nodes::Node* n : tree_.all()) {
      if (!containsNoCase(n->name(), filter) && !containsNoCase(n->type(), filter) && !containsNoCase(classLabel(true, n->type()), filter)) continue;
      ++listed;
      ImGui::PushID(static_cast<int>(n->id()));
      ui::colorChip(chipColor(*n));
      ImGui::Selectable(n->path().c_str(), n->id() == selNode_);
      clickAndDrag(*n);
      contextMenu(*n);
      ImGui::PopID();
    }
    if (listed == 0) ImGui::TextDisabled("%s", T(ja, "（その名前のノードはありません）", "(no node with that name)"));
  } else {
    std::function<void(nodes::Node&)> row = [&](nodes::Node& n) {
      ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                                 ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
      if (n.childCount() == 0) flags |= ImGuiTreeNodeFlags_Leaf;
      if (n.id() == selNode_) flags |= ImGuiTreeNodeFlags_Selected;
      ImGui::PushID(static_cast<int>(n.id()));
      if (scrollToNode_ == n.id()) {
        ImGui::SetScrollHereY(0.4f);
        scrollToNode_ = nodes::kNoNode;
      }
      // open the way down to the selected node
      if (selNode_ && n.childCount() > 0) {
        if (const nodes::Node* s = tree_.find(selNode_); s && n.isAncestorOf(*s)) ImGui::SetNextItemOpen(true);
      }
      ImGui::SetNextItemAllowOverlap();  // (the show / hide mark at the right end takes its own clicks)
      const bool open = ImGui::TreeNodeEx("##node", flags | ImGuiTreeNodeFlags_FramePadding, "%s", "");
      clickAndDrag(n);
      contextMenu(n);
      rowLabel(n);
      visibilityMark(n);
      if (open) {
        // children may be added or removed by the menu: copy the list first
        std::vector<nodes::Node*> kids;
        for (const auto& c : n.children()) kids.push_back(c.get());
        for (nodes::Node* c : kids) row(*c);
        ImGui::TreePop();
      }
      ImGui::PopID();
    };
    row(tree_.root());
  }
  // click on the empty space below: nothing selected
  if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
    selectNode(nodes::kNoNode);
  ImGui::EndChild();
  // how many there are, like the line under Unreal's Outliner
  {
    const int total = static_cast<int>(tree_.size());
    char line[160];
    if (!filter.empty()) std::snprintf(line, sizeof(line), ja ? "ノード %d 個のうち %d 個を表示" : "%d nodes, %d shown", total, listed);
    else std::snprintf(line, sizeof(line), ja ? "ノード %d 個%s" : "%d nodes%s", total, tree_.find(selNode_) ? T(ja, "（1 個を選択中）", " (1 selected)") : "");
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", line);
  }

  const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput;
  if (focused && selNode_ && ImGui::IsKeyPressed(ImGuiKey_Delete)) toDelete = selNode_;
  if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A) && !ImGui::GetIO().WantTextInput) addNodePopup_ = true;
  ImGui::End();

  if (toDelete) deleteNode(toDelete);
  if (toDuplicate) duplicateNode(toDuplicate);
  if (changed) {
    world_.push(reg_, assets_, tree_);
    commitEdit();
  }
}

// ---------------------------------------------------------------- "add node" window

void Editor::drawAddNodePopup(bool ja) {
  constexpr const char* kTitle = "###addnode";
  if (addNodePopup_) {
    ImGui::OpenPopup(kTitle);
    addNodePopup_ = false;
    addNodeFilter_[0] = 0;
  }
  ImGui::SetNextWindowSize(ImVec2{460, 520}, ImGuiCond_Appearing);
  if (!ImGui::BeginPopupModal(T(ja, "ノードを追加###addnode", "Create new node###addnode"), nullptr)) return;
  nodes::ClassDB& db = nodes::ClassDB::instance();
  nodes::Node* parent = tree_.find(selNode_);
  if (!parent) parent = &tree_.root();
  ImGui::TextDisabled("%s %s", T(ja, "親:", "Parent:"), parent->path().c_str());
  ImGui::SetNextItemWidth(-1);
  if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
  ImGui::InputTextWithHint("##search", T(ja, "探す（名前・説明）", "Search"), addNodeFilter_, sizeof(addNodeFilter_));
  const std::string filter = addNodeFilter_;
  bool create = false;

  ImGui::BeginChild("##classes", ImVec2{0, -110}, ImGuiChildFlags_Borders);
  auto matches = [&](const nodes::ClassInfo& c) {
    if (filter.empty()) return true;
    auto has = [&](const std::string& s) {
      std::string a = s, b = filter;
      std::transform(a.begin(), a.end(), a.begin(), ::tolower);
      std::transform(b.begin(), b.end(), b.begin(), ::tolower);
      return a.find(b) != std::string::npos;
    };
    return has(c.name) || has(c.labelJa) || has(c.descriptionJa);
  };
  auto pick = [&](const nodes::ClassInfo& c) {
    ImGui::BeginDisabled(!c.canCreate);
    const std::string text = c.name + "  " + c.labelJa;
    if (ImGui::Selectable(text.c_str(), addNodeChoice_ == c.name, ImGuiSelectableFlags_AllowDoubleClick)) {
      addNodeChoice_ = c.name;
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) create = true;
    }
    ImGui::EndDisabled();
  };
  if (!filter.empty()) {
    for (const nodes::ClassInfo* c : db.classes())
      if (c->canCreate && matches(*c)) pick(*c);
  } else {
    std::function<void(const nodes::ClassInfo&)> branch = [&](const nodes::ClassInfo& c) {
      const auto kids = db.children(c.name);
      ImGui::PushID(c.name.c_str());
      if (kids.empty()) {
        ImGui::TreeNodeEx("##leaf", ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                        ImGuiTreeNodeFlags_SpanAvailWidth);
        ImGui::SameLine();
        pick(c);
      } else {
        const bool open = ImGui::TreeNodeEx("##branch", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
        ImGui::SameLine();
        pick(c);
        if (open) {
          for (const nodes::ClassInfo* k : kids) branch(*k);
          ImGui::TreePop();
        }
      }
      ImGui::PopID();
    };
    if (const nodes::ClassInfo* root = db.find("Node")) branch(*root);
  }
  ImGui::EndChild();
  if (const nodes::ClassInfo* c = db.find(addNodeChoice_)) {
    ImGui::TextWrapped("%s", c->descriptionJa.empty() ? c->labelJa.c_str() : c->descriptionJa.c_str());
    ImGui::TextDisabled("%s %s", T(ja, "モジュール:", "Module:"), c->module.c_str());
  }
  const nodes::ClassInfo* chosen = db.find(addNodeChoice_);
  ImGui::BeginDisabled(!chosen || !chosen->canCreate);
  if (ImGui::Button(T(ja, "作る", "Create"), ImVec2{120, 0}) || (create && chosen && chosen->canCreate) ||
      (ImGui::IsKeyPressed(ImGuiKey_Enter) && chosen && chosen->canCreate)) {
    if (nodes::Node* n = tree_.create(addNodeChoice_, parent)) {
      initNewNode(*n);
      world_.push(reg_, assets_, tree_);
      selectNode(n->id());
      tool_ = Tool::Select;
      commitEdit();
      setStatus(n->name() + " を足しました");
    }
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "やめる", "Cancel"), ImVec2{120, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
    ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

}  // namespace devibe::app
