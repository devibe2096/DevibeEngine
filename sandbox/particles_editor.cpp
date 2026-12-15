// Editor screens of the particles module: under a particle system's (or emitter's) properties,
// "play again from the start" and how many particles each emitter has alive.

#include "module_editors.h"

#if DEVIBE_MODULE_PARTICLES

#include <string>
#include <unordered_map>

#include <imgui.h>

#include "devibe/particles/particles.h"
#include "devibe/ui/theme.h"
#include "modules.h"

namespace sandbox_modules::detail {

using namespace devibe;
namespace pt = devibe::particles;

namespace {
const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

// Counting reads the particles back from the graphics card, which is slow: twice a second is enough.
struct Counts {
  float age = 1e9f;
  std::unordered_map<nodes::NodeId, ParticleStats> stats;
};
Counts& counts() {
  static Counts c;
  return c;
}
}  // namespace

bool particlesInspector(nodes::Node& node, const nodes::SceneTree& tree, bool ja) {
  const bool system = pt::isSystem(node);
  if (!system && !pt::isEmitter(node)) return false;
  const nodes::Node* owner = system ? &node : node.parent();
  if (!owner || !pt::isSystem(*owner)) {
    ImGui::TextColored(ui::palette().warning, "%s",
                       T(ja, "エミッターは、パーティクルシステムの子に置くと粒を出します", "An emitter works as a child of a particle system"));
    return false;
  }
  if (!ui::collapsingHeader(T(ja, "パーティクル", "Particles"), ImGuiTreeNodeFlags_DefaultOpen)) return false;
  if (ImGui::Button(T(ja, "はじめから出し直す", "Play again from the start"))) particlesRestart(tree, owner->id());
  ImGui::SameLine();
  ImGui::TextDisabled("%s", system ? T(ja, "子のエミッターを選ぶと、出す量・動き・見た目を変えられます", "Select a child emitter to change it")
                                   : T(ja, "テンプレートを選ぶと、値がまとめて入ります", "A template fills in all the values"));

  Counts& c = counts();
  c.age += ImGui::GetIO().DeltaTime;
  if (c.age > 0.5f) {
    c.age = 0.0f;
    c.stats.clear();
    for (const auto& child : owner->children())
      if (pt::isEmitter(*child)) c.stats[child->id()] = particlesStats(child->id());
  }
  if (ImGui::BeginTable("##emitters", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn(T(ja, "エミッター", "Emitter"), ImGuiTableColumnFlags_WidthStretch, 1.6f);
    ImGui::TableSetupColumn(T(ja, "生きている粒", "Alive"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn(T(ja, "入る数", "Room"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableHeadersRow();
    for (const auto& child : owner->children()) {
      if (!pt::isEmitter(*child)) continue;
      const auto it = c.stats.find(child->id());
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextUnformatted(child->name().c_str());
      ImGui::TableSetColumnIndex(1);
      if (it != c.stats.end() && it->second.known) ImGui::Text("%d", it->second.alive);
      else ImGui::TextDisabled("-");
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%u", pt::capacityOf(*child));
    }
    ImGui::EndTable();
  }
  return false;
}

}  // namespace sandbox_modules::detail

#endif  // DEVIBE_MODULE_PARTICLES
