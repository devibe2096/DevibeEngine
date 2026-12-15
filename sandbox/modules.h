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

// The breeding lab in play (breeding module): a BreedingLab2D node runs its screen. breedingStep
// returns texts like "generation 2 (best 71.3, avg 60.2)"; breedingCommand is the console's "lab ...".
void breedingStart(devibe::nodes::SceneTree& tree);
std::vector<std::string> breedingStep(devibe::nodes::SceneTree& tree, float dt);
void breedingPointer(devibe::nodes::SceneTree& tree, const Pointer& p);
bool breedingCommand(devibe::nodes::SceneTree& tree, const std::string& line, std::string& out);
void breedingStop();
// True while a lab runs: it fills the screen with its own UI, so the editor hides the sample game
// UI and keeps only "back to edit", at breedingFreeSpot (a free place of the lab's top bar, canvas units).
bool breedingActive();
glm::vec2 breedingFreeSpot();

}  // namespace sandbox_modules
