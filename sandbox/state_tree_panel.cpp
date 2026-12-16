// The state tree panel (statetree module), like Unreal's StateTree editor: the states of one tree
// as an indented list, each row with its enter condition, its tasks and its transitions, and the
// transitions to states drawn as arrows on the right.
//
// - click a row (or a task / transition in it): select that node; the details panel edits it
// - buttons: add a state (next to the selected one) / a child state / a task / a transition,
//   move up / down, delete. Everything is a normal node edit (undo, save).
// - in play the active states are green with their time, tasks show how they are doing, and the
//   parameters show their live values. The same view floats over the game while it plays.
//
// The editor knows the module only through sandbox_modules (modules.h); here the tree is read as
// plain nodes by class name, so this file builds without the module too (the panel then hides).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

#include <imgui.h>

#include "editor.h"
#include "modules.h"
#include "text_util.h"

namespace devibe::app {

namespace {

std::string enumName(const nodes::Node& n, const std::string& prop) {
  const nodes::PropertyInfo* p = nodes::ClassDB::instance().property(n.type(), prop);
  const int v = n.getInt(prop);
  if (p && v >= 0 && static_cast<std::size_t>(v) < p->enumNames.size()) return p->enumNames[static_cast<std::size_t>(v)];
  return std::to_string(v);
}

std::string fmt(float v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(std::round(v * 100.0f) / 100.0f));
  return buf;
}

// One line about a task: built-in ones by what they do, others by their own properties.
std::string taskText(const nodes::Node& t) {
  const float dur = t.getFloat("duration");
  if (t.type() == "StateTask") return dur > 0.0f ? "待つ " + fmt(dur) + " 秒" : "待ち続ける";
  if (t.isA("StateTaskSetParam")) return t.getString("param") + " = " + t.getString("value");
  if (t.isA("StateTaskEvent")) return "イベント " + t.getString("event") + " を送る";
  if (t.isA("StateTaskLog")) return "ログ「" + t.getString("text") + "」";
  nodes::ClassDB& db = nodes::ClassDB::instance();
  const nodes::ClassInfo* c = db.find(t.type());
  std::string label = c && !c->labelJa.empty() ? c->labelJa : t.type();
  if (label.rfind("タスク: ", 0) == 0) label = label.substr(std::string("タスク: ").size());
  std::string extra;
  for (const nodes::PropertyInfo* p : db.properties(t.type())) {
    if (db.property("StateTask", p->name) || p->hint == nodes::Hint::Hidden) continue;  // only what the task class adds
    std::string v;
    if (p->hint == nodes::Hint::Enum) v = enumName(t, p->name);
    else if (p->type == nodes::ValueType::Float) {
      const bool scale = p->name.find("scale") != std::string::npos;
      if (!(scale && t.getFloat(p->name) == 1.0f)) v = (scale ? "×" : "") + fmt(t.getFloat(p->name));  // ×1 says nothing
    }
    else if (p->type == nodes::ValueType::String) v = t.getString(p->name);
    else if (p->type == nodes::ValueType::Int) v = std::to_string(t.getInt(p->name));
    else if (p->type == nodes::ValueType::Bool) v = t.getBool(p->name) ? p->name : "";
    if (!v.empty()) extra += (extra.empty() ? "" : " ") + v;
  }
  if (dur > 0.0f) extra += (extra.empty() ? "" : " ") + fmt(dur) + " 秒";
  return extra.empty() ? label : label + ": " + extra;
}

std::string transitionText(const nodes::Node& t) {
  std::string target;
  switch (t.getInt("target")) {
    case 0: target = t.getString("target_state").empty() ? "（行き先なし）" : t.getString("target_state"); break;
    case 1: target = "次の兄弟"; break;
    case 2: target = "親を選び直す"; break;
    case 3: target = "根から選び直す"; break;
    case 4: target = "ツリー成功"; break;
    default: target = "ツリー失敗"; break;
  }
  std::string why;
  switch (t.getInt("trigger")) {
    case 0: break;
    case 1: why = "終わったら"; break;
    case 2: why = "成功したら"; break;
    case 3: why = "失敗したら"; break;
    default: why = "イベント " + t.getString("event"); break;
  }
  const std::string when = t.getString("when");
  if (!when.empty()) why += (why.empty() ? "もし " : " かつ ") + when;
  if (why.empty()) why = "いつでも";
  const char* prio[] = {"", "  [優先]", "  [最優先]"};
  return "→ " + target + "（" + why + "）" + prio[std::clamp(t.getInt("priority"), 0, 2)];
}

// Colors (one place, dark and light themes both read them on the panel background).
constexpr ImU32 kActiveFill = IM_COL32(60, 150, 80, 110);
constexpr ImU32 kActiveText = IM_COL32(120, 230, 140, 255);
constexpr ImU32 kSelectedFill = IM_COL32(70, 110, 200, 90);
constexpr ImU32 kArrow = IM_COL32(230, 170, 70, 220);
constexpr ImU32 kArrowEvent = IM_COL32(200, 120, 230, 220);
constexpr ImU32 kDisabled = IM_COL32(140, 140, 140, 255);

}  // namespace

nodes::NodeId Editor::currentStateTree() {
  // the tree of the selected node, else the one shown last, else the first in the scene
  for (const nodes::Node* n = tree_.find(selNode_); n; n = n->parent())
    if (n->isA("StateTree")) return stTree_ = n->id();
  if (const nodes::Node* n = tree_.find(stTree_); n && n->isA("StateTree")) return stTree_;
  for (const nodes::Node* n : tree_.all())
    if (n->isA("StateTree")) return stTree_ = n->id();
  return stTree_ = nodes::kNoNode;
}

void Editor::drawStateTreePanel(bool ja) {
  if (!sandbox_modules::stateTreeAvailable()) return;
  const bool live = mode_ == Mode::Play;
  if (live) {
    // over the game: only when a tree is running, small and in the top right corner
    const nodes::NodeId id = currentStateTree();
    sandbox_modules::StateTreeView v;
    if (!showStateTreeOverlay_ || !id || !sandbox_modules::stateTreeView(tree_, id, v) || !v.playing) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - 12.0f, vp->WorkPos.y + 12.0f}, ImGuiCond_Always, {1.0f, 0.0f});
    ImGui::SetNextWindowSizeConstraints({430.0f, 0.0f}, {430.0f, vp->WorkSize.y * 0.8f});  // fixed width, height by content
    ImGui::SetNextWindowBgAlpha(0.82f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove;
    if (ImGui::Begin(T(ja, "ステートツリー（プレイ中）###statetree_live", "State tree (playing)###statetree_live"), &showStateTreeOverlay_, flags))
      drawStateTreeBody(ja, id, v, true);
    ImGui::End();
    return;
  }
  // (it does not take the front when the editor starts: the console stays in front, like the other bottom tabs)
  if (!ImGui::Begin(T(ja, "ステートツリー###statetree", "State Tree###statetree"), &showStateTree_,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing)) {
    ImGui::End();
    return;
  }
  const nodes::NodeId id = currentStateTree();
  // which tree (when the scene has several)
  std::vector<nodes::Node*> trees;
  for (nodes::Node* n : tree_.all())
    if (n->isA("StateTree")) trees.push_back(n);
  if (trees.empty()) {
    ImGui::TextWrapped("%s", T(ja, "このシーンにステートツリーはありません。", "No state tree in this scene."));
    if (ImGui::Button(T(ja, "ステートツリーを足す", "Add a state tree"))) {
      nodes::Node* parent = tree_.find(selNode_);
      if (!parent) parent = &tree_.root();
      if (nodes::Node* t = tree_.create("StateTree", parent, "StateTree")) {
        tree_.create("State", t, "Idle");
        selectNode(t->id());
        commitEdit();
        setStatus("ステートツリーを足しました");
      }
    }
    ImGui::TextDisabled("%s", T(ja, "（選んでいるノードの子に足します）", "(as a child of the selected node)"));
    ImGui::End();
    return;
  }
  if (trees.size() > 1) {
    nodes::Node* cur = tree_.find(id);
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::BeginCombo("##which", cur ? cur->path().c_str() : "")) {
      for (nodes::Node* t : trees)
        if (ImGui::Selectable(t->path().c_str(), t->id() == id)) {
          stTree_ = t->id();
          selectNode(t->id());
        }
      ImGui::EndCombo();
    }
  }
  sandbox_modules::StateTreeView v;
  sandbox_modules::stateTreeView(tree_, id, v);
  drawStateTreeBody(ja, id, v, false);
  ImGui::End();
}

void Editor::drawStateTreeBody(bool ja, nodes::NodeId treeId, const sandbox_modules::StateTreeView& v, bool live) {
  nodes::Node* treeNode = tree_.find(treeId);
  if (!treeNode) return;
  bool changed = false;

  // ---- header: which tree, how it is doing
  ImGui::TextUnformatted(treeNode->name().c_str());
  ImGui::SameLine();
  if (v.playing) {
    // the dots move while it runs, so a stuck tree is easy to tell from a quiet one
    static const char* kDots[] = {".  ", ".. ", "..."};
    const char* dots = v.status == "動いている" ? kDots[static_cast<int>(time_ * 3.0f) % 3] : "";
    ImGui::TextColored(ImColor(kActiveText), "%s%s  %.1f 秒  切り替え %d 回", v.status.c_str(), dots,
                       static_cast<double>(v.totalTime), v.transitions);
  } else {
    ImGui::TextDisabled("%s", T(ja, "編集中（プレイすると動いている状態が緑になります）", "Editing (play to see the active states)"));
  }
  for (const std::string& p : v.problems) ImGui::TextColored({1.0f, 0.45f, 0.4f, 1.0f}, "! %s", p.c_str());

  // the state that the buttons act on: the selected one, or the state owning the selected task / transition
  nodes::Node* sel = tree_.find(selNode_);
  nodes::Node* selState = nullptr;
  for (nodes::Node* n = sel; n && n != treeNode; n = n->parent())
    if (n->isA("State")) { selState = n; break; }
  if (selState && !treeNode->isAncestorOf(*selState)) selState = nullptr;

  // ---- toolbar (editing only)
  if (!live) {
    auto add = [&](const std::string& type, nodes::Node* parent, const std::string& name, int index = -1) {
      if (nodes::Node* n = tree_.create(type, parent, name, index)) {
        selectNode(n->id());
        changed = true;
        return n;
      }
      return static_cast<nodes::Node*>(nullptr);
    };
    if (ImGui::Button(T(ja, "+ 状態", "+ State"))) {
      if (selState) add("State", selState->parent(), "State", selState->indexInParent() + 1);
      else add("State", treeNode, "State");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "選んでいる状態の次に足します", "After the selected state"));
    ImGui::SameLine();
    ImGui::BeginDisabled(!selState);
    if (ImGui::Button(T(ja, "+ 子の状態", "+ Child"))) add("State", selState, "State");
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "+ タスク", "+ Task"))) ImGui::OpenPopup("##tasks");
    if (ImGui::BeginPopup("##tasks")) {
      // every task class (modules add their own, e.g. the chase enemy's move)
      std::function<void(const std::string&)> list = [&](const std::string& cls) {
        const nodes::ClassInfo* c = nodes::ClassDB::instance().find(cls);
        if (c && c->canCreate) {
          const std::string text = (ja && !c->labelJa.empty() ? c->labelJa : c->name) + "  (" + c->name + ")";
          if (ImGui::MenuItem(text.c_str())) {
            std::string name = c->name;
            if (name.rfind("StateTask", 0) == 0 && name.size() > 9) name = name.substr(9);
            if (name == "StateTask") name = "Wait";
            add(cls, selState, name);
          }
        }
        for (const nodes::ClassInfo* k : nodes::ClassDB::instance().children(cls)) list(k->name);
      };
      list("StateTask");
      ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "+ 遷移", "+ Transition"))) {
      if (nodes::Node* t = add("StateTransition", selState, "To")) {
        // a useful start: to the next state of the same parent, if there is one
        const nodes::Node* p = selState->parent();
        const int i = selState->indexInParent();
        for (std::size_t k = static_cast<std::size_t>(i) + 1; k < p->childCount(); ++k)
          if (p->child(k)->isA("State")) { t->set("target_state", p->child(k)->name()); break; }
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool canMove = sel && sel != treeNode && treeNode->isAncestorOf(*sel);
    ImGui::BeginDisabled(!canMove || sel->indexInParent() == 0);
    if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
      tree_.moveTo(sel->id(), sel->indexInParent() - 1);
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canMove || sel->indexInParent() + 1 >= static_cast<int>(sel->parent()->childCount()));
    if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
      tree_.moveTo(sel->id(), sel->indexInParent() + 1);
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canMove);
    if (ImGui::Button(T(ja, "削除", "Delete"))) {
      deleteNode(sel->id());
      sel = nullptr;
    }
    ImGui::EndDisabled();
  }
  ImGui::Separator();

  // ---- the states
  std::map<nodes::NodeId, float> rowY;  // the middle of each state's row (screen), for the arrows
  struct Arrow {
    float fromY;
    std::string target;
    bool event;
  };
  std::vector<Arrow> arrows;
  const float arrowGutter = 70.0f;
  if (!live) ImGui::BeginChild("##states", ImVec2{0.0f, -ImGui::GetTextLineHeightWithSpacing() * 2.6f});
  const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiStyle& style = ImGui::GetStyle();

  auto isActive = [&](nodes::NodeId id) { return std::find(v.active.begin(), v.active.end(), id) != v.active.end(); };
  auto clickable = [&](const nodes::Node& n, const std::string& text, ImU32 color, float indent) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    ImGui::PushID(static_cast<int>(n.id()));
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    const bool picked = ImGui::Selectable(text.c_str(), n.id() == selNode_, ImGuiSelectableFlags_None,
                                          {std::max(40.0f, right - arrowGutter - ImGui::GetCursorScreenPos().x), 0.0f});
    if (!live && n.id() == selNode_ && stScrolledTo_ != selNode_) {  // newly selected elsewhere: show it
      ImGui::SetScrollHereY(0.3f);
      stScrolledTo_ = selNode_;
    }
    ImGui::PopStyleColor();
    ImGui::PopID();
    if (picked && !live) selectNode(n.id());
  };

  std::function<void(nodes::Node&, int)> drawState = [&](nodes::Node& s, int depth) {
    const float indent = 18.0f * static_cast<float>(depth);
    const bool active = isActive(s.id());
    const bool enabled = s.getBool("enabled");
    const ImVec2 top = ImGui::GetCursorScreenPos();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    ImGui::BeginGroup();
    // the state's own line: name, enter condition, time when active
    std::string head = s.name();
    if (!enabled) head += T(ja, "（使わない）", " (off)");
    const std::string cond = s.getString("enter_if");
    if (!cond.empty()) head += "    もし " + cond;
    if (s.getInt("selection") == 1) head += T(ja, "    子に入れるときだけ", "    children only");
    if (s.getInt("selection") == 2) head += T(ja, "    遷移でだけ入る", "    by transition only");
    if (active) {
      const auto t = v.stateTime.find(s.id());
      if (t != v.stateTime.end()) head += "    " + fmt(t->second) + " 秒";
    }
    clickable(s, head, active ? kActiveText : enabled ? ImGui::GetColorU32(ImGuiCol_Text) : kDisabled, indent);
    rowY[s.id()] = top.y + ImGui::GetTextLineHeight() * 0.5f + style.FramePadding.y;
    // its tasks and transitions, a little further in
    for (const auto& c : s.children()) {
      if (c->isA("StateTask")) {
        std::string text = "・" + taskText(*c);
        const auto run = v.taskText.find(c->id());
        if (run != v.taskText.end()) text += "    [" + run->second + "]";
        clickable(*c, text, ImGui::GetColorU32(ImGuiCol_TextDisabled), indent + 16.0f);
      }
    }
    for (const auto& c : s.children()) {
      if (c->isA("StateTransition")) {
        const float y = ImGui::GetCursorScreenPos().y + ImGui::GetTextLineHeight() * 0.5f;
        clickable(*c, transitionText(*c), ImGui::GetColorU32(ImGuiCol_TextDisabled), indent + 16.0f);
        if (c->getInt("target") == 0 && !c->getString("target_state").empty())
          arrows.push_back({y, c->getString("target_state"), c->getInt("trigger") == 4});
      }
    }
    ImGui::EndGroup();
    // the box behind the state (drawn under its text)
    dl->ChannelsSetCurrent(0);
    const ImVec2 bmin{top.x + indent - 4.0f, top.y - 1.0f};
    const ImVec2 bmax{right - arrowGutter + 4.0f, ImGui::GetItemRectMax().y + 1.0f};
    if (active) dl->AddRectFilled(bmin, bmax, kActiveFill, 4.0f);
    else if (s.id() == selNode_) dl->AddRectFilled(bmin, bmax, kSelectedFill, 4.0f);
    dl->AddRect(bmin, bmax, active ? kActiveText : ImGui::GetColorU32(ImGuiCol_Border), 4.0f, 0, active ? 2.0f : 1.0f);
    dl->ChannelsMerge();
    ImGui::Dummy({0.0f, 2.0f});
    for (const auto& c : s.children())
      if (c->isA("State")) drawState(*c, depth + 1);
  };

  int stateCount = 0;
  for (const auto& c : treeNode->children()) {
    if (!c->isA("State")) continue;
    ++stateCount;
    drawState(*c, 0);
  }
  if (stateCount == 0) ImGui::TextDisabled("%s", T(ja, "状態がありません。「+ 状態」で足してください", "No states yet: press + State"));

  // transitions to states: arrows in the gutter on the right (each one a little further out)
  int lane = 0;
  for (const Arrow& a : arrows) {
    const nodes::Node* target = nullptr;
    for (const nodes::Node* n : tree_.all())
      if (n->isA("State") && n->name() == a.target && treeNode->isAncestorOf(*n)) { target = n; break; }
    if (!target || !rowY.count(target->id())) continue;
    const float x0 = right - arrowGutter + 6.0f;
    const float x1 = x0 + 12.0f + 9.0f * static_cast<float>(lane++ % 6);
    const float y1 = rowY[target->id()];
    const ImU32 col = a.event ? kArrowEvent : kArrow;
    dl->AddBezierCubic({x0, a.fromY}, {x1, a.fromY}, {x1, y1}, {x0 + 4.0f, y1}, col, 1.6f);
    dl->AddTriangleFilled({x0, y1}, {x0 + 7.0f, y1 - 4.0f}, {x0 + 7.0f, y1 + 4.0f}, col);
  }
  if (!live) ImGui::EndChild();

  // ---- parameters
  ImGui::Separator();
  std::string params;
  for (const auto& [name, value] : v.params) params += (params.empty() ? "" : "   ") + name + " = " + fmt(value);
  ImGui::TextDisabled("%s %s", v.playing ? T(ja, "パラメーター:", "Parameters:") : T(ja, "パラメーター（最初の値）:", "Parameters (start):"),
                      params.empty() ? T(ja, "（なし）", "(none)") : params.c_str());
  if (!live) ImGui::TextDisabled("%s", T(ja, "条件の書き方: distance < 260 && has_los / time > 2（time = その状態に入ってからの秒）",
                                       "Conditions: distance < 260 && has_los / time > 2"));

  if (changed) {
    world_.push(reg_, assets_, tree_);
    commitEdit();
  }
}

}  // namespace devibe::app
