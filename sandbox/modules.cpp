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
#if DEVIBE_MODULE_STATETREE
#include <cstdio>

#include "devibe/statetree/state_tree.h"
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
#if DEVIBE_MODULE_STATETREE
  devibe::statetree::registerModule();
#endif
#if DEVIBE_MODULE_CHASE
  devibe::chase::registerModule();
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
#if DEVIBE_MODULE_STATETREE
  out.emplace_back("statetree");
#endif
#if DEVIBE_MODULE_CHASE
  out.emplace_back("chase");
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

void stateTreeStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_STATETREE
  devibe::statetree::playRuntime().start(tree);
#endif
}

std::vector<std::string> stateTreeStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt) {
#if DEVIBE_MODULE_STATETREE
  return devibe::statetree::playRuntime().step(tree, dt);
#else
  return {};
#endif
}

void stateTreeStop() {
#if DEVIBE_MODULE_STATETREE
  devibe::statetree::playRuntime().stop();
#endif
}

bool stateTreeAvailable() {
#if DEVIBE_MODULE_STATETREE
  return true;
#else
  return false;
#endif
}

bool stateTreeView([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId treeNode,
                   StateTreeView& out) {
  out = StateTreeView{};
#if DEVIBE_MODULE_STATETREE
  namespace st = devibe::statetree;
  const st::StateTreeRunner* r = st::playRuntime().runner(treeNode);
  st::StateTreeRunner check;  // while editing: read the tree only to find what is wrong
  if (!r) {
    if (!check.build(tree, treeNode)) return false;
    out.problems = check.problems();
    for (const auto& [k, v] : st::parseParameters(tree.find(treeNode)->getString("parameters"))) out.params.emplace_back(k, v);
    return true;
  }
  out.playing = true;
  out.problems = r->problems();
  out.status = st::statusNameJa(r->status());
  out.activeText = r->activePathText();
  for (int s : r->activePath()) {
    const auto& info = r->states()[static_cast<std::size_t>(s)];
    out.active.push_back(info.node);
    out.stateTime[info.node] = r->timeInState(s);
    for (int t : info.tasks) {
      const auto& run = r->taskRun(t);
      char buf[64];
      if (run.status == st::Status::Running) std::snprintf(buf, sizeof(buf), "%s %.1f 秒", st::statusNameJa(run.status), run.elapsed);
      else std::snprintf(buf, sizeof(buf), "%s", st::statusNameJa(run.status));
      out.taskText[r->tasks()[static_cast<std::size_t>(t)].node] = buf;
    }
  }
  for (const auto& [k, v] : r->params()) out.params.emplace_back(k, v);
  out.transitions = r->transitionCount();
  out.totalTime = r->totalTime();
  return true;
#else
  return false;
#endif
}

bool stateTreeSend([[maybe_unused]] devibe::nodes::NodeId treeNode, [[maybe_unused]] const std::string& event) {
#if DEVIBE_MODULE_STATETREE
  if (auto* r = devibe::statetree::playRuntime().ownRunner(treeNode); r && r->running()) {
    r->sendEvent(event);
    return true;
  }
#endif
  return false;
}

}  // namespace sandbox_modules
