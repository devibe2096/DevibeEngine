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
#if DEVIBE_MODULE_AUDIO
#include <memory>

#include "devibe/audio/audio.h"
#endif
#if DEVIBE_MODULE_CHASE
#include "devibe/chase/chase_nodes.h"
#endif
#if DEVIBE_MODULE_COMPANION
#include "devibe/companion/companion_nodes.h"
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
#if DEVIBE_MODULE_AUDIO
  devibe::audio::registerModule();
#endif
#if DEVIBE_MODULE_CHASE
  devibe::chase::registerModule();
#endif
#if DEVIBE_MODULE_COMPANION
  devibe::companion::registerModule();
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
#if DEVIBE_MODULE_AUDIO
  out.emplace_back("audio");
#endif
#if DEVIBE_MODULE_CHASE
  out.emplace_back("chase");
#endif
#if DEVIBE_MODULE_COMPANION
  out.emplace_back("companion");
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

#if DEVIBE_MODULE_AUDIO
namespace {
std::unique_ptr<devibe::audio::AudioPlayer>& audioPlayer() {
  static std::unique_ptr<devibe::audio::AudioPlayer> p;
  return p;
}
}  // namespace
#endif

void audioInit([[maybe_unused]] bool silent, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_AUDIO
  auto& p = audioPlayer();
  if (!p) p = std::make_unique<devibe::audio::AudioPlayer>(silent);
  p->setRoot(projectDir);
#endif
}

void audioStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) p->start(tree);
#endif
}

void audioUpdate([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec3 listenerPos,
                 [[maybe_unused]] glm::vec3 listenerForward) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) p->update(tree, listenerPos, listenerForward);
#endif
}

void audioStop() {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) p->stopAll();
#endif
}

bool audioPlay([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId id) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) return p->play(tree, id);
#endif
  return false;
}

bool audioPlaying([[maybe_unused]] devibe::nodes::NodeId id) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) return p->playing(id);
#endif
  return false;
}

std::string audioError() {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) return p->lastError();
#endif
  return {};
}

#if DEVIBE_MODULE_CHASE
namespace {
devibe::chase::ChaseRunner& chaseRunner() {
  static devibe::chase::ChaseRunner r;
  return r;
}
}  // namespace
#endif

void chaseStart([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_CHASE
  chaseRunner().start(tree, projectDir);
#endif
}

std::vector<std::string> chaseStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt,
                                   [[maybe_unused]] glm::vec2 moveAxis, bool& changed) {
  changed = false;
#if DEVIBE_MODULE_CHASE
  changed = chaseRunner().active();
  return chaseRunner().step(tree, dt, moveAxis);
#else
  return {};
#endif
}

void chaseStop() {
#if DEVIBE_MODULE_CHASE
  chaseRunner().stop();
#endif
}

void companionStart([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_COMPANION
  devibe::companion::CompanionRunner::instance().start(tree, projectDir);
#endif
}

std::vector<std::string> companionStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt,
                                       [[maybe_unused]] const CompanionInput& input) {
#if DEVIBE_MODULE_COMPANION
  devibe::companion::StageInput in;
  in.pointer = input.pointer;
  in.down = input.down;
  in.pressed = input.pressed;
  in.released = input.released;
  in.typed = input.typed;
  in.enter = input.enter;
  in.backspace = input.backspace;
  in.backspaceDown = input.backspaceDown;
  in.bottomInset = input.bottomInset;
  return devibe::companion::CompanionRunner::instance().step(tree, dt, in);
#else
  return {};
#endif
}

void companionStop() {
#if DEVIBE_MODULE_COMPANION
  devibe::companion::CompanionRunner::instance().stop();
#endif
}

bool companionActive() {
#if DEVIBE_MODULE_COMPANION
  return devibe::companion::CompanionRunner::instance().active();
#else
  return false;
#endif
}

bool companionCommand([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::vector<std::string>& args,
                      std::string& out) {
#if DEVIBE_MODULE_COMPANION
  return devibe::companion::CompanionRunner::instance().command(tree, args, out);
#else
  out = "companion モジュールが入っていません（-DDEVIBE_MODULE_COMPANION=ON）";
  return false;
#endif
}

}  // namespace sandbox_modules
