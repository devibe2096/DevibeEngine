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
#if DEVIBE_MODULE_BREEDING
#include "devibe/breeding/breeding_lab.h"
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
#if DEVIBE_MODULE_BREEDING
  devibe::breeding::registerModule();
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
#if DEVIBE_MODULE_BREEDING
  out.emplace_back("breeding");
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

#if DEVIBE_MODULE_BREEDING
namespace {
devibe::breeding::BreedingRunner& breedingRunner() {
  static devibe::breeding::BreedingRunner r;
  return r;
}
}  // namespace
#endif

void breedingStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_BREEDING
  breedingRunner().start(tree);
#endif
}

std::vector<std::string> breedingStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt) {
#if DEVIBE_MODULE_BREEDING
  return breedingRunner().step(tree, dt);
#else
  return {};
#endif
}

void breedingPointer([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const Pointer& p) {
#if DEVIBE_MODULE_BREEDING
  breedingRunner().pointer(tree, p.position, p.down, p.pressed, p.released);
#endif
}

bool breedingCommand([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::string& line, std::string& out) {
#if DEVIBE_MODULE_BREEDING
  return breedingRunner().command(tree, line, out);
#else
  out = "breeding モジュールが入っていません";
  return false;
#endif
}

void breedingStop() {
#if DEVIBE_MODULE_BREEDING
  breedingRunner().stop();
#endif
}

bool breedingActive() {
#if DEVIBE_MODULE_BREEDING
  return breedingRunner().active();
#else
  return false;
#endif
}

glm::vec2 breedingFreeSpot() {
#if DEVIBE_MODULE_BREEDING
  return devibe::breeding::BreedingLab::kFreeSpot;
#else
  return glm::vec2{0.0f};
#endif
}

}  // namespace sandbox_modules
