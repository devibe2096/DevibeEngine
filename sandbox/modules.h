#pragma once
// The one place where the editor touches optional modules (2d, ui ...). Everything else in the
// editor works with any node class through ClassDB / CanvasItems, so turning a module off with
// -DDEVIBE_MODULE_<NAME>=OFF only changes this file's #if branches (docs/modules.md).

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"
#include "devibe/render/renderer.h"

namespace devibe::canvas {
class CanvasRenderer;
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
bool animPlay(devibe::nodes::SceneTree& tree, devibe::nodes::NodeId id);  // starts one timer / tween by hand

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

struct ViewPose;
// A fresh node from "add node": modules complete it (a particle system gets its first emitter, a
// camera is put where the 3D view looks from). view: the 3D view's camera, nullptr in the 2D view.
void nodeCreated(devibe::nodes::SceneTree& tree, devibe::nodes::Node& node, const ViewPose* view = nullptr);
// The tab that edits this kind of node (a Sequence: the timeline), nullptr when there is none.
const char* panelForNode(const devibe::nodes::Node& node);
// A node has another path now (renamed, or moved under another parent): what refers to it by path
// follows (the tracks of sequences). True when something was changed.
bool nodePathChanged(devibe::nodes::SceneTree& tree, const std::string& before, const std::string& after);

// ---- sequencer (sequencer module): cutscenes on a timeline, like Unreal's Sequencer (docs/sequencer.md)
// A camera's place and view (the editor turns it into its own camera and back).
struct ViewPose {
  glm::vec3 position{0.0f};
  glm::vec3 forward{0.0f, 0.0f, -1.0f};
  float fovDeg = 50.0f;
  float focusDistance = 10.0f;  // how far away the thing it looks at is
};
// -- in play
void sequencerStart(devibe::nodes::SceneTree& tree);  // play begins: sequences with autoplay start
// One step: moves what the playing sequences move and sets off their triggers (sounds, effects,
// tweens, timers, other sequences). Returns texts like "Intro: finished"; changed: node values moved.
std::vector<std::string> sequencerStep(devibe::nodes::SceneTree& tree, float dt, bool& changed);
void sequencerStop();  // play ends
bool sequencerPlay(devibe::nodes::SceneTree& tree, devibe::nodes::NodeId sequence, float fromTime = 0.0f);
bool sequencerStopOne(devibe::nodes::SceneTree& tree, devibe::nodes::NodeId sequence);
float sequencerTime(devibe::nodes::NodeId sequence);  // seconds into it, -1 when it is not playing
bool sequencerBlocksInput(const devibe::nodes::SceneTree& tree);  // a cutscene is on: the player cannot be moved
// How black the picture is (0 clear .. 1 black): of the playing sequences, or while editing of the moment looked at.
float sequencerFade(const devibe::nodes::SceneTree& tree, bool play);
// The camera the scene asks for. In play: a playing sequence's camera cut, else a Camera3D with
// "current". While editing: the cut of the moment looked at, when "look through the cameras" is on.
// own: the camera the game / the editor has itself (a glide starts or ends there). Empty: use `own`.
std::optional<ViewPose> sequencerCamera(const devibe::nodes::SceneTree& tree, const ViewPose& own, bool play);
// The same for a 2D scene in play: the canvas -> screen transform of the cut's Camera2D. `own`: the usual one.
glm::mat3 sequencerCamera2D(const devibe::nodes::SceneTree& tree, const glm::mat3& own, glm::vec2 viewport);
// -- while editing: the timeline can show a moment of a sequence in the scene
// Around everything that reads the tree for keeping (saving, an undo step, starting play):
// suspend puts the scene back as it was placed, resume shows the moment again. True: node values moved.
bool sequencerSuspend(devibe::nodes::SceneTree& tree);
bool sequencerResume(devibe::nodes::SceneTree& tree);
// Right before an undo step is taken. With "auto key" on, a tracked value the user just changed
// becomes a key. Returns a text for the status bar (empty: nothing to say).
std::string sequencerBeforeCommit(devibe::nodes::SceneTree& tree);
void sequencerTreeReplaced();  // undo / redo: the tree holds another state of the same scene now
// Stops showing a moment (play starts; "back to as placed"). otherScene: the scene itself is about
// to be replaced, so the timeline lets go of its sequence too. True: node values moved.
bool sequencerEndPreview(devibe::nodes::SceneTree& tree, bool otherScene = false);
// Every frame while editing: runs the preview on when its play button is down. True: node values moved.
bool sequencerEditUpdate(devibe::nodes::SceneTree& tree, float dt);
// What the editor says in the view while a moment is shown ("Intro 1.25 s"), empty when none is.
std::string sequencerShownText(const devibe::nodes::SceneTree& tree);
// Cameras as lines for the 3D view (their angle of view). aspect: width / height of the view.
std::vector<DebugLine> sequencerLines(const devibe::nodes::SceneTree& tree, devibe::nodes::NodeId selected, float aspect);
// The console's "seq ..." commands (and "expect seq ..."). a: the words after "seq". Returns the
// lines to print; ok: false when the command failed (the last line says why).
struct ConsoleResult {
  bool ok = true;
  bool edited = false;  // the scene was changed: one undo step
  bool moved = false;   // node values moved without an edit (a moment is shown): the 3D world follows
  std::vector<std::string> lines;
};
ConsoleResult sequencerConsole(devibe::nodes::SceneTree& tree, const std::vector<std::string>& a, bool play, const ViewPose& view);

// ---- materials (material module): node graphs that decide how things look (docs/materials.md)
// The shapes the material editor shows a material on.
struct PreviewMeshes {
  devibe::render::MeshHandle sphere, cube, plane;
  devibe::render::TextureHandle floor;  // what the ground under the shape is drawn with
};
void materialsInit(devibe::render::Renderer& renderer, const std::string& projectDir, const PreviewMeshes& meshes);
void materialsShutdown();  // before the renderer goes away
// 3D shapes and 2D things with a "material" property are drawn by that material from now on.
void materialsAttach(devibe::canvas::CanvasRenderer& canvas);
// Now and then: material files that changed on disk are loaded again.
void materialsUpdate(float dt);
// The material of a file inside the project (an invalid handle: none, or it is broken).
devibe::render::MaterialHandle materialHandle(const std::string& path);
// Ready-made materials: "Metal", "Water" ...
struct MaterialTemplate {
  std::string id, labelJa;
};
std::vector<MaterialTemplate> materialTemplates();
// Writes a new material file made from a template into the project's materials folder. Returns
// its path inside the project ("materials/Gold.material.json"); empty and *error when it fails.
std::string materialCreateFile(const std::string& templateId, const std::string& name, std::string* error = nullptr);
// Checks that the graphics card computes materials like the CPU does. Empty text: they match.
std::string materialSelfCheck();
// The console's "material ..." commands (and "expect material ...").
ConsoleResult materialConsole(devibe::nodes::SceneTree& tree, const std::vector<std::string>& a);
bool hasMaterials();  // false: the module is off

// True while a module's own editor (the material graph ...) has the keyboard: the scene's
// shortcuts (Delete, Ctrl+Z, Ctrl+D ...) are then for that editor, not for the scene.
bool keyboardTaken();
void takeKeyboard();  // called every frame by a panel while it is in front and has the mouse or the focus

// ---- editor screens of the modules (each in sandbox/<module>_editor.cpp, empty when the module is off)
// What such a screen may ask of the editor.
struct EditorHost {
  devibe::nodes::SceneTree* tree = nullptr;
  devibe::nodes::NodeId selected = devibe::nodes::kNoNode;
  bool ja = true;
  bool view2D = false;  // the 2D view is in front
  ViewPose view;        // the 3D view's own camera now
  std::function<void(devibe::nodes::NodeId)> select;
  std::function<void()> commit;                    // an edit finished: one undo step
  std::function<void(const std::string&)> status;  // a message in the status bar
  std::function<void(const ViewPose&)> setView;    // moves the 3D view's camera there
  std::function<void(const char*)> focusPanel;     // brings a tab to the front ("###sequencer")
};
// More controls for the selected node, under its properties in the inspector (e.g. the collision
// answers per channel). True when an edit finished (one undo step).
bool inspectorExtras(devibe::nodes::Node& node, EditorHost& host);
// Project settings > Collision: the channels and presets of the project.
void collisionSettingsWindow(bool* open, bool ja, const std::string& projectDir);
// The sequencer's timeline (a tab at the bottom).
inline constexpr const char* kSequencerWindowId = "###sequencer";
void sequencerPanel(EditorHost& host, bool* open);
bool hasSequencer();  // false: the module is off (no tab, no menu entry)
// The material editor (a window with the node graph). materialEditorOpen: shows a file in it
// (inside the project); an empty path: a new material that has no file yet.
inline constexpr const char* kMaterialWindowId = "###material";
void materialEditor(EditorHost& host, bool* open);
void materialEditorOpen(const std::string& path);
// True once after something asked for the material editor to be shown (the editor then opens and focuses it).
bool materialEditorWanted();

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
