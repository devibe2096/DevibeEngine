#pragma once
// The one place where the editor touches optional modules (2d, ui ...). Everything else in the
// editor works with any node class through ClassDB / CanvasItems, so turning a module off with
// -DDEVIBE_MODULE_<NAME>=OFF only changes this file's #if branches (docs/modules.md).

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

// The growing character in play (companion module): the mouse and keyboard go to its screen.
// companionStep returns texts like "action prank" for the log.
struct CompanionInput {
  glm::vec2 pointer{-100000.0f};  // canvas units
  bool down = false, pressed = false, released = false;
  std::u32string typed;           // letters typed this frame
  bool enter = false, backspace = false, backspaceDown = false;
  float bottomInset = 0.0f;       // canvas units at the bottom covered by the editor's bars
};
void companionStart(devibe::nodes::SceneTree& tree, const std::string& projectDir);
std::vector<std::string> companionStep(devibe::nodes::SceneTree& tree, float dt, const CompanionInput& input);
void companionStop();
// True while a CompanionStage2D runs (it fills the screen: the editor hides its own play HUD).
bool companionActive();
// The console command "companion ..." (docs/background-dev.md). False when it failed.
bool companionCommand(devibe::nodes::SceneTree& tree, const std::vector<std::string>& args, std::string& out);

}  // namespace sandbox_modules
