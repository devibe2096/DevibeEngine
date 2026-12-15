#pragma once
// The one place where the editor touches optional modules (2d, ui ...). Everything else in the
// editor works with any node class through ClassDB / CanvasItems, so turning a module off with
// -DDEVIBE_MODULE_<NAME>=OFF only changes this file's #if branches (docs/modules.md).

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace devibe::render {
class Renderer;
}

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

// ---- collision (collision module): who touches what, like Unreal's channels and presets.
// Reads <project>/collision.json (the project's own channels and presets).
void collisionLoadSettings(const std::string& projectDir);
// Makes the bodies match the node tree. Every frame in play; before asking something while editing.
void collisionSync(const devibe::nodes::SceneTree& tree);
void collisionReset();  // forget all bodies and overlaps (when play starts or stops)
// Moves the 3D player's shape from `from` to `to` (feet positions), sliding along shapes that block
// it. Returns where the feet end up (= `to` when nothing is in the way or the module is off).
glm::vec3 collisionMovePlayer(const devibe::nodes::SceneTree& tree, glm::vec3 from, glm::vec3 to);
// Overlaps that began or ended, and hits, since the last call: texts like "BeginOverlap: Scene/Zone <- Scene/Player".
std::vector<std::string> collisionStep();
// Every event text of this play (tests look into it). Emptied by collisionReset().
const std::vector<std::string>& collisionEventLog();
// The shapes as lines for showing collision in the view (3D: meters, 2D: canvas units).
struct DebugLine {
  glm::vec3 a{0.0f}, b{0.0f};
  glm::vec4 color{1.0f};
};
std::vector<DebugLine> collisionLines(bool space2D, bool all, devibe::nodes::NodeId selected);
// A line trace, for the console.
struct TraceResult {
  bool hit = false;
  std::string name;  // the node's path
  glm::vec3 point{0.0f}, normal{0.0f};
  float distance = 0.0f;
  std::string error;  // e.g. an unknown channel name
};
TraceResult collisionTrace(glm::vec3 start, glm::vec3 end, const std::string& channel, bool space2D);
// 1 = the two nodes' shapes overlap now, 0 = they do not, -1 = one of them has no shape.
int collisionOverlapping(devibe::nodes::NodeId a, devibe::nodes::NodeId b);
int collisionBodyCount();

// ---- particles (particles module): effects on the GPU, like Niagara (docs/particles.md)
void particlesInit(devibe::render::Renderer& renderer, const std::string& projectDir);
void particlesShutdown();  // before the renderer goes away
void particlesStart();     // play begins: every system starts fresh
// One step of every emitter. preview: the editor (every system runs; one-shot effects repeat).
void particlesUpdate(const devibe::nodes::SceneTree& tree, float dt, bool preview);
void particlesDraw3D(const devibe::nodes::SceneTree& tree);
// The 2D ones. front: those drawn over the 2D nodes (call after the canvas) or under them (before).
void particlesDraw2D(const devibe::nodes::SceneTree& tree, const glm::mat3& canvasToFramebuffer, bool front);
bool particlesRestart(const devibe::nodes::SceneTree& tree, devibe::nodes::NodeId system);
struct ParticleStats {
  bool known = false;  // false: not an emitter that is running
  int alive = 0, capacity = 0;
  glm::vec3 center{0.0f}, lowest{0.0f}, highest{0.0f};  // of the living particles
};
ParticleStats particlesStats(devibe::nodes::NodeId emitter);  // reads the GPU back: slow
// Checks that the GPU moves particles like the CPU reference. Empty text: they match.
std::string particlesSelfCheck();
// Ready-made effects (templates): "Fountain", "Fire" ...
struct EffectTemplate {
  std::string id, labelJa;
};
std::vector<EffectTemplate> effectTemplates();
devibe::nodes::Node* createEffect(devibe::nodes::SceneTree& tree, devibe::nodes::Node* parent, const std::string& id, bool make2D);

// A fresh node from "add node": modules complete it (a particle system gets its first emitter).
void nodeCreated(devibe::nodes::SceneTree& tree, devibe::nodes::Node& node);

// ---- editor screens of the modules (each in sandbox/<module>_editor.cpp, empty when the module is off)
// More controls for the selected node, under its properties in the inspector (e.g. the collision
// answers per channel). True when an edit finished (one undo step).
bool inspectorExtras(devibe::nodes::Node& node, const devibe::nodes::SceneTree& tree, bool ja);
// Project settings > Collision: the channels and presets of the project.
void collisionSettingsWindow(bool* open, bool ja, const std::string& projectDir);

}  // namespace sandbox_modules
