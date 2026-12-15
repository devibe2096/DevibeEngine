#include "modules.h"

#if DEVIBE_MODULE_2D
#include "devibe/d2/nodes_2d.h"
#endif
#if DEVIBE_MODULE_UI
#include "devibe/ui_nodes/controls.h"
#endif
#if DEVIBE_MODULE_ANIMATION
#include "devibe/anim/animation.h"
#endif

namespace sandbox_modules {

void registerAll() {
#if DEVIBE_MODULE_2D
  devibe::d2::registerModule();
#endif
#if DEVIBE_MODULE_UI
  devibe::ui_nodes::registerModule();
#endif
#if DEVIBE_MODULE_ANIMATION
  devibe::anim::registerModule();
#endif
}

std::vector<std::string> enabledNames() {
  std::vector<std::string> out;
#if DEVIBE_MODULE_2D
  out.emplace_back("2d");
#endif
#if DEVIBE_MODULE_UI
  out.emplace_back("ui");
#endif
#if DEVIBE_MODULE_ANIMATION
  out.emplace_back("animation");
#endif
  return out;
}

glm::mat3 camera2D([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec2 viewport) {
#if DEVIBE_MODULE_2D
  return devibe::d2::cameraTransform(tree, viewport);
#else
  return glm::mat3{1.0f};
#endif
}

std::vector<std::string> uiPointer([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const Pointer& p) {
#if DEVIBE_MODULE_UI
  devibe::ui_nodes::PointerState s;
  s.position = p.position;
  s.down = p.down;
  s.pressed = p.pressed;
  s.released = p.released;
  return devibe::ui_nodes::processPointer(tree, s);
#else
  return {};
#endif
}

bool pointerOverUi([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec2 position) {
#if DEVIBE_MODULE_UI
  return devibe::ui_nodes::pointerOverUi(tree, position);
#else
  return false;
#endif
}

void resetUi() {
#if DEVIBE_MODULE_UI
  devibe::ui_nodes::resetInteraction();
#endif
}

#if DEVIBE_MODULE_ANIMATION
namespace {
devibe::anim::Animator& animator() {
  static devibe::anim::Animator a;
  return a;
}
}  // namespace
#endif

void animStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_ANIMATION
  animator().start(tree);
#endif
}

std::vector<std::string> animStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt, bool& changed) {
  changed = false;
  std::vector<std::string> out;
#if DEVIBE_MODULE_ANIMATION
  for (const auto& e : animator().step(tree, dt)) out.push_back(e.name + ": " + e.what);
  changed = !animator().changed().empty();
#endif
  return out;
}

void animStop() {
#if DEVIBE_MODULE_ANIMATION
  animator().stop();
#endif
}

}  // namespace sandbox_modules
