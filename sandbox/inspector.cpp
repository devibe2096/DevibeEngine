// The inspector (Godot's "Inspector" panel): the properties of the selected node, edited in place.
//
// It knows nothing about node types: it reads the property list from ClassDB, so a new node class
// from any module shows up here with no editor code. Sections go from the node's own class down to
// "Node" (like Godot). A property that differs from its default has a brighter name; right click the
// name to put the default back. Each finished edit is one undo step.

#include <algorithm>
#include <cfloat>
#include <cstring>

#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include "devibe/nodes/transform.h"
#include "devibe/scene/components.h"
#include "devibe/scene/post_volume.h"
#include "devibe/ui/theme.h"
#include "editor.h"
#include "modules.h"

namespace devibe::app {

namespace {
const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

// "pos" finds "Position": letters are compared without their case (other writing systems as they are).
bool containsNoCase(const std::string& text, const std::string& part) {
  auto lower = [](std::string s) {
    for (char& c : s)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
  };
  return lower(text).find(lower(part)) != std::string::npos;
}
}  // namespace

bool Editor::inspectProperty(bool ja, nodes::Node& n, const nodes::PropertyInfo& p) {
  using nodes::Hint;
  using nodes::ValueType;
  if (p.hint == Hint::Hidden) return false;
  bool done = false;
  const std::string label = ja && !p.labelJa.empty() ? p.labelJa : p.name;
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::AlignTextToFramePadding();
  const bool isSet = n.isSet(p.name);
  if (isSet) ImGui::TextUnformatted(label.c_str());
  else ImGui::TextDisabled("%s", label.c_str());
  if (ImGui::IsItemHovered()) {
    // the whole label (it may be cut off in a narrow panel), the property's name, and what it does
    ImGui::SetTooltip("%s\n%s%s%s%s", label.c_str(), p.name.c_str(), p.noteJa.empty() ? "" : "\n", p.noteJa.c_str(),
                      isSet ? T(ja, "\n右クリックで既定に戻す", "\nRight click: reset") : "");
  }
  ImGui::PushID(p.name.c_str());
  if (isSet && ImGui::BeginPopupContextItem("##reset")) {
    if (ImGui::MenuItem(T(ja, "既定に戻す", "Reset to default"))) {
      n.reset(p.name);
      done = true;
    }
    ImGui::EndPopup();
  }
  ImGui::TableSetColumnIndex(1);
  ImGui::SetNextItemWidth(-FLT_MIN);
  const float speed = p.step > 0.0f ? p.step : 0.01f;
  const bool ranged = p.hint == Hint::Range && p.max > p.min;
  // a property that does not apply right now (e.g. hand-set collision answers under a preset) is grayed out
  const bool grayed = p.enabledIf && !p.enabledIf(n);
  ImGui::BeginDisabled(grayed);
  if (p.hint == Hint::Choice && p.type == ValueType::String) {
    // a string picked from a list of names (the list may change: presets of the project ...)
    const std::string current = n.getString(p.name);
    const std::vector<std::string> options = p.choices ? p.choices() : p.enumNames;
    if (ImGui::BeginCombo("##v", current.c_str())) {
      for (const std::string& option : options) {
        if (ImGui::Selectable(option.c_str(), option == current)) {
          n.set(p.name, option);
          done = true;
        }
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
    return done;
  }
  switch (p.type) {
    case ValueType::Bool: {
      bool v = n.getBool(p.name);
      if (ImGui::Checkbox("##v", &v)) {
        n.set(p.name, v);
        done = true;
      }
      break;
    }
    case ValueType::Int: {
      int v = n.getInt(p.name);
      if (p.hint == Hint::Enum) {
        const char* preview = v >= 0 && v < static_cast<int>(p.enumNames.size()) ? p.enumNames[static_cast<std::size_t>(v)].c_str() : "?";
        if (ImGui::BeginCombo("##v", preview)) {
          for (int i = 0; i < static_cast<int>(p.enumNames.size()); ++i) {
            if (ImGui::Selectable(p.enumNames[static_cast<std::size_t>(i)].c_str(), i == v)) {
              n.set(p.name, i);
              done = true;
            }
          }
          ImGui::EndCombo();
        }
      } else {
        if (ImGui::DragInt("##v", &v, 0.2f, ranged ? static_cast<int>(p.min) : 0, ranged ? static_cast<int>(p.max) : 0))
          n.set(p.name, v);
        done |= ImGui::IsItemDeactivatedAfterEdit();
      }
      break;
    }
    case ValueType::Float: {
      float v = n.getFloat(p.name);
      if (ImGui::DragFloat("##v", &v, speed, ranged ? p.min : 0.0f, ranged ? p.max : 0.0f, "%.3g")) n.set(p.name, v);
      done |= ImGui::IsItemDeactivatedAfterEdit();
      break;
    }
    case ValueType::String: {
      char buf[1024];
      std::snprintf(buf, sizeof(buf), "%s", n.getString(p.name).c_str());
      const bool edited = p.hint == Hint::Multiline
                              ? ImGui::InputTextMultiline("##v", buf, sizeof(buf), ImVec2{-FLT_MIN, 60})
                              : ImGui::InputText("##v", buf, sizeof(buf));
      if (edited) n.set(p.name, std::string(buf));
      done |= ImGui::IsItemDeactivatedAfterEdit();
      if (p.hint == Hint::File && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s %s", T(ja, "プロジェクトの中の場所。種類:", "Path in the project. Types:"), p.filter.c_str());
      break;
    }
    case ValueType::Vec2: {
      glm::vec2 v = n.getVec2(p.name);
      if (ImGui::DragFloat2("##v", glm::value_ptr(v), p.step > 0.0f ? p.step : 1.0f)) n.set(p.name, v);
      done |= ImGui::IsItemDeactivatedAfterEdit();
      break;
    }
    case ValueType::Vec3: {
      glm::vec3 v = n.getVec3(p.name);
      const glm::vec3 old = v;
      const bool isScale = p.name == "scale";
      if (ImGui::DragFloat3("##v", glm::value_ptr(v), p.name == "rotation_degrees" ? 0.5f : 0.02f, 0.0f, 0.0f, "%.2f")) {
        if (isScale && uniformScale_) {
          // the axis that changed decides the ratio for all three
          int changed = 0;
          for (int i = 0; i < 3; ++i)
            if (v[i] != old[i]) changed = i;
          const float ratio = old[changed] != 0.0f ? v[changed] / old[changed] : 1.0f;
          v = old * ratio;
        }
        n.set(p.name, v);
      }
      done |= ImGui::IsItemDeactivatedAfterEdit();
      if (isScale) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(1);
        ImGui::Checkbox(T(ja, "縦横の比率を保つ", "Keep proportions"), &uniformScale_);
      }
      break;
    }
    case ValueType::Color: {
      glm::vec4 v = n.getColor(p.name);
      if (ImGui::ColorEdit4("##v", glm::value_ptr(v), ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayHex)) n.set(p.name, v);
      done |= ImGui::IsItemDeactivatedAfterEdit();
      break;
    }
  }
  ImGui::EndDisabled();
  ImGui::PopID();
  return done;
}

void Editor::drawNodeInspector(bool ja) {
  if (!ImGui::Begin(T(ja, "インスペクター###details", "Inspector###details"), nullptr, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  nodes::Node* n = tree_.find(selNode_);
  if (!n) {
    ImGui::TextWrapped("%s", T(ja, "シーンツリーかビューポートでノードを選ぶと、ここにプロパティが出て、その場で変えられます。",
                               "Select a node in the scene tree or the viewport to edit its properties here."));
    drawSceneSettings(ja);
    ImGui::End();
    return;
  }
  nodes::ClassDB& db = nodes::ClassDB::instance();
  const nodes::ClassInfo* cls = db.find(n->type());
  bool done = false;

  // name and class
  if (inspectorNameFor_ != n->id() || !ImGui::IsAnyItemActive()) {
    std::snprintf(inspectorName_, sizeof(inspectorName_), "%s", n->name().c_str());
    inspectorNameFor_ = n->id();
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputText("##name", inspectorName_, sizeof(inspectorName_));
  if (ImGui::IsItemDeactivatedAfterEdit() && inspectorName_[0]) {
    const std::string before = n->path();
    if (tree_.rename(n->id(), inspectorName_)) {
      nodePathChanged(before, *n);
      done = true;
    }
  }
  ImGui::TextDisabled("%s  (%s)", cls ? (ja ? cls->labelJa.c_str() : cls->name.c_str()) : n->type().c_str(), n->type().c_str());
  if (cls && !cls->descriptionJa.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", cls->descriptionJa.c_str());

  // search, like the box at the top of Unreal's Details panel: only the properties whose name
  // (as shown, or the real one) has these letters
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##propsearch", T(ja, "プロパティを探す（例: 位置、shadow）", "Search properties"), inspectorFilter_, sizeof(inspectorFilter_));
  const std::string search = inspectorFilter_;
  auto wanted = [&](const nodes::PropertyInfo& p) {
    return search.empty() || containsNoCase(p.name, search) || containsNoCase(p.labelJa, search) || containsNoCase(p.group, search);
  };
  int found = 0;

  // sections: the node's own class first, "Node" last (like Godot)
  std::vector<const nodes::ClassInfo*> chain;
  for (const nodes::ClassInfo* c = cls; c && chain.size() < 64; c = c->parent.empty() ? nullptr : db.find(c->parent))
    chain.push_back(c);
  if (!cls) chain.push_back(db.find("Node"));
  for (const nodes::ClassInfo* c : chain) {
    // properties redefined by a subclass are shown there, not here again
    std::vector<const nodes::PropertyInfo*> own;
    for (const nodes::PropertyInfo& p : c->properties)
      if (db.property(n->type(), p.name) == &p && p.hint != nodes::Hint::Hidden && wanted(p)) own.push_back(&p);
    const bool volume = c->name == "PostProcessVolume3D" && search.empty();  // (its sliders are not properties: shown when not searching)
    if (own.empty() && !volume) continue;
    found += static_cast<int>(own.size());
    ImGui::PushID(c->name.c_str());
    if (ui::collapsingHeader((ja && !c->labelJa.empty() ? c->labelJa : c->name).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
      // One table per group of properties, with the group's name across the whole width above it.
      // The tables share one id, so dragging the line between names and values moves it in all of them.
      std::string group;
      bool tableOpen = false;
      for (const nodes::PropertyInfo* p : own) {
        if (p->group != group && !p->group.empty()) {
          if (tableOpen) ImGui::EndTable();
          tableOpen = false;
          group = p->group;
          ImGui::PushStyleColor(ImGuiCol_Text, ui::palette().foregroundDim);
          ImGui::SeparatorText(group.c_str());
          ImGui::PopStyleColor();
        }
        if (!tableOpen) {
          tableOpen = ImGui::BeginTable("##props", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable | ImGuiTableFlags_NoBordersInBody);
          if (tableOpen) {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.46f);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.54f);
          }
        }
        if (tableOpen) done |= inspectProperty(ja, *n, *p);
      }
      if (tableOpen) ImGui::EndTable();
      if (volume && reg_.valid(selected_)) {
        if (auto* v = reg_.tryGet<scene::PostVolume>(selected_)) {
          ImGui::PushItemWidth(-110);
          drawVolumeInspector(ja, *v, done);
          ImGui::PopItemWidth();
        }
      }
    }
    ImGui::PopID();
  }

  if (!search.empty() && found == 0) {
    ImGui::Spacing();
    ImGui::TextDisabled("%s", T(ja, "（その名前のプロパティはありません）", "(no property with that name)"));
  }

  // what a module adds for this node (e.g. the collision answers per channel); not while searching
  if (search.empty()) {
    sandbox_modules::EditorHost host = moduleHost(ja);
    done |= sandbox_modules::inspectorExtras(*n, host);
  }

  // values the classes do not know (a module that is switched off): kept, shown read-only
  std::vector<std::string> unknown;
  for (const auto& [k, v] : n->values())
    if (!db.property(n->type(), k)) unknown.push_back(k);
  if (search.empty() && !unknown.empty() && ui::collapsingHeader(T(ja, "知らないプロパティ（消さずに残します）", "Unknown properties (kept)"))) {
    for (const std::string& k : unknown) ImGui::BulletText("%s", k.c_str());
  }

  ImGui::Spacing();
  ImGui::BeginDisabled(n->parent() == nullptr);
  if (ImGui::Button(T(ja, "複製 (Ctrl+D)", "Duplicate"))) duplicateNode(n->id());
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "削除 (Del)", "Delete"))) {
    deleteNode(n->id());
    ImGui::EndDisabled();
    ImGui::End();
    return;
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "見る (F)", "Focus (F)"))) focusSelection();

  if (!n->parent()) drawSceneSettings(ja);
  ImGui::End();
  if (done) {
    world_.push(reg_, assets_, tree_);
    commitEdit();
  }
}

void Editor::drawSceneSettings(bool ja) {
  if (!ui::collapsingHeader(T(ja, "シーンの設定（カメラと速さ）", "Scene settings (camera & speed)"))) return;
  ImGui::PushItemWidth(-110);
  ImGui::SliderFloat(T(ja, "カメラの向き", "Yaw"), &camera_.yawDeg, -180.0f, 180.0f, "%.0f deg");
  ImGui::SliderFloat(T(ja, "見下ろす角度", "Pitch"), &camera_.pitchDeg, 15.0f, 89.0f, "%.0f deg");
  ImGui::SliderFloat(T(ja, "カメラの距離", "Distance"), &camera_.distance, 4.0f, 60.0f, "%.1f m");
  ImGui::Checkbox(T(ja, "平行投影（遠近なし）", "Orthographic"), &camera_.orthographic);
  if (camera_.orthographic) ImGui::SliderFloat(T(ja, "映す高さ", "Ortho height"), &camera_.orthoHeight, 4.0f, 60.0f, "%.1f m");
  else ImGui::SliderFloat(T(ja, "画角", "FOV"), &camera_.fovDeg, 15.0f, 90.0f, "%.0f deg");
  ImGui::SliderFloat(T(ja, "追いかける速さ", "Follow"), &settings_.followSharpness, 1.0f, 30.0f, "%.1f");
  ImGui::SliderFloat(T(ja, "歩く速さ", "Walk speed"), &settings_.playerSpeed, 1.0f, 15.0f, "%.1f m/s");
  ImGui::SliderFloat(T(ja, "走る倍率", "Run x"), &settings_.playerRunMultiplier, 1.0f, 3.0f, "%.1f");
  ImGui::PopItemWidth();
  ImGui::TextDisabled("%s", T(ja, "これらの数値もシーンと一緒に保存されます。", "Saved with the scene."));
}

}  // namespace devibe::app
