#pragma once
// The one place where the editor touches optional modules (2d, ui ...). Everything else in the
// editor works with any node class through ClassDB / CanvasItems, so turning a module off with
// -DDEVIBE_MODULE_<NAME>=OFF only changes this file's #if branches (docs/modules.md).

#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace sandbox_modules {

// Registers the node classes of every built module (call once, before loading scenes).
void registerAll();
// Names of the built modules, for the console and the About text.
std::vector<std::string> enabledNames();
// The 2D camera in play (2d module), identity without it.
glm::mat3 camera2D(const devibe::nodes::SceneTree& tree, glm::vec2 viewport);

// Mouse on the game UI in play (ui module). Returns the names of clicked buttons / checkboxes.
struct Pointer {
  glm::vec2 position{0.0f};  // canvas units
  bool down = false, pressed = false, released = false;
};
std::vector<std::string> uiPointer(devibe::nodes::SceneTree& tree, const Pointer& p);
bool pointerOverUi(const devibe::nodes::SceneTree& tree, glm::vec2 position);
void resetUi();

// Timers and tweens in play (animation module). animStep returns texts like "Tick: timeout" and
// sets `changed` when node values moved (the editor then pushes them to the 3D world).
void animStart(devibe::nodes::SceneTree& tree);
std::vector<std::string> animStep(devibe::nodes::SceneTree& tree, float dt, bool& changed);
void animStop();

// Sound in play (audio module). silent: hidden runs never reach the speakers.
void audioInit(bool silent, const std::string& projectDir);
void audioStart(devibe::nodes::SceneTree& tree);
void audioUpdate(const devibe::nodes::SceneTree& tree, glm::vec3 listenerPos, glm::vec3 listenerForward);
void audioStop();
bool audioPlay(devibe::nodes::SceneTree& tree, devibe::nodes::NodeId id);
bool audioPlaying(devibe::nodes::NodeId id);
std::string audioError();

// The tag game in play (chase module). moveAxis: x right, y down. chaseStep returns texts like
// "caught 1 (3.2 s)" and sets `changed` when it moved nodes.
void chaseStart(devibe::nodes::SceneTree& tree, const std::string& projectDir);
std::vector<std::string> chaseStep(devibe::nodes::SceneTree& tree, float dt, glm::vec2 moveAxis, bool& changed);
void chaseStop();

// State trees in play (statetree module): StateTree nodes with autostart run by themselves; a chase
// enemy with the "ステートツリー" brain drives its own. stateTreeStep returns log lines.
void stateTreeStart(devibe::nodes::SceneTree& tree);
std::vector<std::string> stateTreeStep(devibe::nodes::SceneTree& tree, float dt);
void stateTreeStop();
bool stateTreeAvailable();  // the module is built

// What the state tree panel shows about one tree, without knowing the module's types.
struct StateTreeView {
  bool playing = false;          // a runner exists (play mode)
  std::string status;            // 動いている / 成功 / 失敗
  std::string activeText;        // "Hunt/Learned"
  std::vector<devibe::nodes::NodeId> active;           // State nodes, top first
  std::map<devibe::nodes::NodeId, float> stateTime;    // seconds in each active state
  std::map<devibe::nodes::NodeId, std::string> taskText;  // task node -> "動いている 1.2 秒" / "成功"
  std::vector<std::pair<std::string, float>> params;
  std::vector<std::string> problems;  // what is wrong in the tree (also while editing)
  int transitions = 0;
  float totalTime = 0.0f;
};
bool stateTreeView(const devibe::nodes::SceneTree& tree, devibe::nodes::NodeId treeNode, StateTreeView& out);
// Sends an event to a tree in play. False when it is not running.
bool stateTreeSend(devibe::nodes::NodeId treeNode, const std::string& event);

}  // namespace sandbox_modules
