#pragma once
// The scene editor: place / pick / move objects with the mouse, edit their numbers,
// save and load scenes, and switch to Play to walk around.

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "code_viewer.h"
#include "console.h"
#include "fast_scene_panel.h"
#include "filesystem_panel.h"
#include "input_panel.h"
#include "devibe/canvas/canvas.h"
#include "devibe/canvas/font.h"
#include "devibe/core/ecs.h"
#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/node.h"
#include "devibe/project/project.h"
#include "devibe/scene/camera.h"
#include "devibe/scene/node_world.h"
#include "devibe/scene/scene_data.h"
#include "devibe/scene/scene_world.h"
#include "gizmo.h"
#include "packaging/package_panel.h"

namespace devibe::platform {
class Window;
}
namespace sandbox_modules {
struct StateTreeView;
}
namespace devibe::render {
class Renderer;
}
namespace devibe::ui {
class ImGuiLayer;
}
namespace sandbox_modules {
struct DebugLine;
struct EditorHost;
struct ViewPose;
}  // namespace sandbox_modules

namespace devibe::app {

enum class Mode { Edit, Play };
enum class Tool { Select, Place };
// How the panels are arranged at start: like Godot (scene tree left, inspector right) or like
// Unreal (outliner and details on the right, the place panel on the left). Window > Layout.
enum class Layout { Godot, Unreal };

class Editor {
  friend class Console;  // commands typed in the console work on the scene like the panels do

 public:
  Editor(platform::Window& window, render::Renderer& renderer, ui::ImGuiLayer& imgui,
         std::filesystem::path engineRoot, project::Project project);
  ~Editor();

  const project::Project& project() const { return project_; }
  // True after "switch project" was pressed: the program goes back to the project list.
  bool wantsProjectSwitch() const { return switchProject_; }

  void newScene();  // the starter layout
  void newScene2D();  // an empty 2D scene (root Node2D, no 3D player): play shows only the canvas
  // True when the scene's root is a 2D or UI node: the game is 2D (no 3D world in play).
  bool is2DScene() const;
  const std::filesystem::path& currentFile() const { return currentFile_; }
  bool isDirty() const { return dirty_; }
  // Opens a scene from a panel; asks first when the open scene has unsaved changes.
  // play: start Play mode right after (Fast Scene's Run Scene).
  void requestOpenScene(const std::filesystem::path& path, bool play);
  void saveAsThenAddToFastScene();  // "Add Current Scene" on a scene that was never saved
  void requestThumbnail() { thumbnailWanted_ = true; }  // picture of the 3D view for Fast Scene, next frame
  FastScenePanel& fastScenes() { return *fast_; }
  Console& console() { return *console_; }
  FileSystemPanel& fileSystem() { return *files_; }
  // Brings a panel's tab to the front next frame (FastScenePanel::kWindowId / FileSystemPanel::kWindowId).
  void focusPanel(const char* windowId) { focusPanel_ = windowId; }
  bool openScene(const std::filesystem::path& path);
  bool saveScene(const std::filesystem::path& path);

  // Hand data to other engines (docs/interchange.md). Writes scene.gltf, objects.csv,
  // parameters.json, parts/*.gltf (and selected.gltf) into dir. Returns files written, -1 on failure.
  int exportForOtherEngines(const std::filesystem::path& dir);
  // Reads back a .gltf / .csv (objects, undoable) or parameters .json (numbers).
  bool importFromFile(const std::filesystem::path& path);
  std::filesystem::path exportDir() const;

  // The game's UI layer (drawn over the game in Play mode). Test hooks too.
  canvas::CanvasLayer& hud() { return hud_; }
  GameInput& gameInput() { return *gameInput_; }
  void showInputSettings(bool show) { showInput_ = show; }
  bool reloadHud();

  void update(float dt);  // input and simulation
  void render();          // the 3D view
  void drawUi();          // the panels

  // --- for scripted demos / tests ---
  void setMode(Mode mode);
  void setTool(Tool tool) { tool_ = tool; }
  void setPlaceKind(scene::PrefabKind kind) { placeKind_ = kind; tool_ = Tool::Place; }
  void showCodeViewer(bool show, int tab = 0);
  void select(ecs::Entity e) { selected_ = e; }
  ecs::Entity selected() const { return selected_; }
  Mode mode() const { return mode_; }
  ecs::Registry& registry() { return reg_; }
  nodes::SceneTree& tree() { return tree_; }
  nodes::NodeId selectedNode() const { return selNode_; }
  void selectNode(nodes::NodeId id);
  scene::NodeWorld& nodeWorld() { return world_; }
  void commitForTest() { commitEdit(); }
  void setView2D(bool on);
  bool view2D() const { return view2D_; }
  glm::vec2 screenToCanvas(glm::vec2 windowPixels) const;
  int uiClicks() const { return uiClicks_; }
  scene::OrbitCamera& camera() { return camera_; }
  const scene::SceneSettings& settings() const { return settings_; }
  std::vector<scene::ObjectData> objects() { return scene::collectObjects(reg_); }
  std::optional<glm::vec3> groundPointUnderPixel(glm::vec2 pixel) const;
  CodeViewer& codeViewer() { return code_; }

 private:
  void updateEdit(float dt);
  void updatePlay(float dt);
  void updateCameraControls(float dt, bool allowKeys, bool allowMouse);
  void commitEdit();
  void applyUndoState(const std::string& state);
  void deleteSelected();
  void duplicateSelected();
  void rotateSelected(float degrees);
  void settingsFromCamera();
  void cameraFromSettings();
  void setStatus(const std::string& text);

  void drawToolPanel(bool ja);
  void drawStatusBar(bool ja);
  void drawFilePopups(bool ja);

  // ---- the frame around the panels, after Unreal's level editor (editor_shell.cpp)
  void drawMenuBar(bool ja);
  void drawMainToolbar(bool ja);
  void drawBottomBar(bool ja);        // status bar: content drawer, console, command line, messages
  void drawViewportToolbar(bool ja);  // inside the view: projection, show flags, handles, snapping, 2D / 3D
  void drawPlacePanel(bool ja);       // "Place Actors": everything that can be put into the scene
  void quickAddMenu(bool ja);         // the same list as a menu (the toolbar's "+ Add")
  nodes::Node* addNodeOfClass(const std::string& type);  // like the add-node window: child of the selection
  nodes::Node* addEffect(const std::string& id);         // a ready-made particle effect ("Fire", "Rain" ...)
  void loadPrefs();
  void savePrefs() const;
  Layout layout_ = Layout::Godot;
  bool showTools_ = true, showOutliner_ = true, showDetails_ = true;
  bool showCollisionSettings_ = false;  // Project settings > Collision
  void drawCollisionDebug();            // collision shapes as lines over the view (Show > Collision, or the selected shape)
  void drawDebugLines(const std::vector<sandbox_modules::DebugLine>& lines, bool in2D);  // lines of the scene over the view
  ImVec2 canvasToWindow(glm::vec2 canvas) const;  // a point of the 2D canvas in window pixels (2D view, or play)
  // ---- materials made of nodes (material module): the material editor window
  bool showMaterial_ = false;
  int materialFocus_ = 0;  // frames until the window is brought to the front
  // ---- cutscenes (sequencer module): the timeline tab, cameras of the scene taking over the view
  bool showSequencer_ = true;
  void drawSequencerOverlays(bool ja);  // the fade, camera outlines, and the note that a moment is shown
  // What module screens (the timeline, inspector extras) may ask of the editor.
  sandbox_modules::EditorHost moduleHost(bool ja);
  // While a camera of the scene shows the picture (a sequence's camera cut, a Camera3D with
  // "current", "look through this camera"), camera_ is that camera and the editor's / game's own
  // one waits here. Everything that draws or picks uses camera_; what steers the own camera
  // (following the player, saving the view) uses ownCamera().
  std::optional<scene::OrbitCamera> ownCamera_;
  scene::OrbitCamera& ownCamera() { return ownCamera_ ? *ownCamera_ : camera_; }
  void applySceneCamera();    // every frame, after the scene moved
  void releaseSceneCamera();  // camera_ is the own camera again
  // A node was renamed or moved in the tree: what names it by its path follows (sequence tracks).
  void nodePathChanged(const std::string& before, const nodes::Node& node);
  char cmdLine_[256] = {};
  char placeFilter_[64] = {};
  int placeCategory_ = 0;
  // what the 3D view shows while editing (the view toolbar's "Show")
  struct ShowFlags {
    bool markers = true;   // diamonds of group nodes
    bool lights = true;    // light markers
    bool volumes = true;   // post process volumes
    bool axes = true;      // the corner axes
    bool collision = false;  // collision shapes as wire frames (also in play)
  } show_;
 public:
  void setLayout(Layout layout);
  Layout layout() const { return layout_; }
  ShowFlags& showFlags() { return show_; }
 private:

  platform::Window& window_;
  render::Renderer& renderer_;
  ui::ImGuiLayer& imgui_;
  std::filesystem::path root_;  // the engine folder (code viewer, logs)
  project::Project project_;      // the game being made (scenes, ui, input, exports)
  bool switchProject_ = false;
  std::filesystem::path sceneDir_;

  ecs::Registry reg_;
  scene::SceneAssets assets_;
  scene::OrbitCamera camera_;
  scene::SceneSettings settings_;
  nodes::TreeHistory history_;
  // The scene as a node tree (Godot-like). The ECS world above is made from it (scene::NodeWorld).
  nodes::SceneTree tree_;
  scene::NodeWorld world_;
  nodes::NodeId selNode_ = nodes::kNoNode;  // the selected node (selected_ is its entity, if it has one)
  nodes::NodeId lastSelNode_ = nodes::kNoNode;
  ecs::Entity lastSelEntity_ = ecs::kNullEntity;
  std::string nodeClipboard_;
  void syncSelection();
  void syncWorld();  // both ways, every frame while editing
  nodes::Node* placeParent();  // where placed objects go: the selected group, else the root
  // scene dock and inspector (scene_dock.cpp, inspector.cpp)
  void drawSceneDock(bool ja);
  void drawNodeInspector(bool ja);
  // state tree panel (state_tree_panel.cpp): a tab while editing, floating over the game in play
  void drawStateTreePanel(bool ja);
  void drawStateTreeBody(bool ja, nodes::NodeId treeId, const sandbox_modules::StateTreeView& v, bool live);
  nodes::NodeId currentStateTree();
  nodes::NodeId stTree_ = nodes::kNoNode;
  nodes::NodeId stScrolledTo_ = nodes::kNoNode;  // the selected row the panel last scrolled to
  bool showStateTree_ = true, showStateTreeOverlay_ = true;
  void drawAddNodePopup(bool ja);
  void drawSceneSettings(bool ja);
  bool inspectProperty(bool ja, nodes::Node& n, const nodes::PropertyInfo& p);  // true when an edit finished
  bool addNodePopup_ = false;
  char addNodeFilter_[64] = {};
  std::string addNodeChoice_ = "Node3D";
  nodes::NodeId renaming_ = nodes::kNoNode;
  char renameBuf_[128] = {};
  char inspectorFilter_[64] = {};  // "search" at the top of the inspector: only properties with these letters show
  char inspectorName_[128] = {};
  nodes::NodeId inspectorNameFor_ = nodes::kNoNode;
  nodes::NodeId scrollToNode_ = nodes::kNoNode;
  void initNewNode(nodes::Node& n);  // a fresh node from "add node": sensible place and look
 public:
  // Modules (2D, UI) set this to place their fresh nodes (e.g. in the middle of the game screen).
  std::function<void(nodes::Node&)> initNodeHook_;
 private:
  void deleteNode(nodes::NodeId id);
  void duplicateNode(nodes::NodeId id);
  // non-object nodes (groups, markers ...) in the 3D view: drawn as small diamonds, picked by distance
  void drawNodeMarkers();
  nodes::NodeId pickNodeMarker(glm::vec2 mouse) const;
  glm::vec2 projectToScreen(glm::vec3 world, bool* inFront = nullptr) const;

  Mode mode_ = Mode::Edit;
  Tool tool_ = Tool::Select;
  scene::PrefabKind placeKind_ = scene::PrefabKind::Cube;
  float placeYawDeg_ = 0.0f;
  ecs::Entity selected_ = ecs::kNullEntity;
  std::optional<scene::ObjectData> ghost_;
  std::string playSnapshot_;

  // dragging
  bool dragging_ = false;
  bool dragMoved_ = false;
  float dragPlaneY_ = 0.0f;
  glm::vec2 dragOffset_{0.0f};
  bool panning_ = false;
  // Unreal-style view controls and handles
  bool flying_ = false;    // right mouse held: look around, WASD flies, Q/E down/up
  bool orbiting_ = false;  // Alt + left drag: turn around the focus point
  glm::vec2 lastMouse_{0.0f};
  float flySpeed_ = 6.0f;  // meters per second (mouse wheel while flying changes it)
  GizmoMode gizmo_ = GizmoMode::Move;
  bool gizmoHot_ = false;   // last frame the mouse was on a handle or dragging one
  bool gizmoWasUsing_ = false;
  void lookAround(glm::vec2 deltaDeg);
  void updateGodotNavigation(float dt, bool keys, bool mouseFree);  // view_nav.cpp
  void focusSelection();
  enum class Drag3D { None, Orbit, Pan, Zoom } navDrag_ = Drag3D::None;
  // 2D view (view_2d.cpp), like Godot's 2D workspace: 2D nodes and UI controls
  bool view2D_ = false;
  bool view2DTouched_ = false;  // moved or zoomed by hand (else it follows the view size)
  ImVec4 lastFitRect_{0, 0, 0, 0};
  glm::vec2 pan2D_{0.0f};  // window pixels of the canvas origin
  float zoom2D_ = 0.5f;
  enum class Drag2D { None, Pan, Move } drag2D_ = Drag2D::None;
  glm::vec2 drag2DStart_{0.0f}, drag2DLast_{0.0f}, drag2DOrigPos_{0.0f};
  glm::vec4 drag2DOrigOffsets_{0.0f};
  bool drag2DMoved_ = false;
  canvas::DrawList canvasList_;
  int uiClicks_ = 0;
  static bool isCanvasNode(const nodes::Node& n);
  void updateView2D(bool keys, bool mouseFree);
  glm::mat3 view2DMatrix() const;  // canvas units -> window pixels
  void frame2D(const nodes::CanvasRect& r);
  void focus2D();
  void renderCanvas(int fbw, int fbh);
  void updateGameUi();
  void drawSelectedGizmo();  // turn the view, the eye stays where it is
 public:
  GizmoMode gizmoMode() const { return gizmo_; }
  bool flying() const { return flying_; }
 private:
  glm::vec3 panAnchor_{0.0f};
  bool uniformScale_ = true;

  // file
  std::filesystem::path currentFile_;
  bool dirty_ = false;
  bool openPopup_ = false, saveAsPopup_ = false;
  char saveAsName_[128] = "main";
  std::vector<std::filesystem::path> sceneFiles_;
  bool importPopup_ = false;
  std::vector<std::filesystem::path> importFiles_;

  // ui
  bool showPanels_ = true;
  // Unreal-like layout: outliner and details on the right, content browser at the bottom
  bool showContent_ = true;
  int contentFolder_ = -1;  // index into project::standardFolders(), -1 = everything
  char contentFilter_[64] = {};  // "search" in the content browser: only files with these letters in the name show
  std::vector<project::Asset> assets_list_;
  float assetsAge_ = 1e9f;  // seconds since the list was read
  std::filesystem::path pendingOpen_;  // a scene waiting for "unsaved changes?" to be answered
  bool pendingPlay_ = false;
  bool unsavedPopup_ = false;
  bool addAfterSave_ = false;
  bool thumbnailWanted_ = false;
  void captureThumbnail();
  // The scene's picture as it is now, drawn again without the panels (RGBA, rows top to bottom).
  // For checks from the console ("shade", "expect brighter").
  std::vector<std::uint8_t> grabScene(int& width, int& height);
  void openNow(const std::filesystem::path& path, bool play);
  // Fast Scene and FileSystem panels, docked as tabs with the outliner and the content browser
  std::unique_ptr<FastScenePanel> fast_;
  std::unique_ptr<FileSystemPanel> files_;
  std::unique_ptr<Console> console_;
  bool showConsole_ = true;
  void drawNewCodeNotice(bool ja);
  bool showFast_ = true, showFiles_ = true;
  bool dockBuilt_ = false;
  static constexpr const char* kDockSpaceName = "DevibeEditorDock";
  ImVec4 gameViewRect() const;  // the part of the window not covered by docked panels (x, y, w, h)
  bool showHints_ = false;  // key hints in the bar at the bottom (off for now; true brings them back)
  const char* focusPanel_ = nullptr;
  int focusDelay_ = 0;
  void buildDefaultDocking();
  char outlinerFilter_[64] = {};
  void drawContentBrowser(bool ja);
 public:
  void showContentBrowser(bool show) { showContent_ = show; }
 private:
  bool showCode_ = false;
  std::string status_;
  float statusTime_ = 0.0f;
  float time_ = 0.0f;
  CodeViewer code_;

  // game UI layer
  canvas::ComponentCatalog uiCatalog_;
  canvas::FontAtlas uiFont_;
  canvas::CanvasLayer hud_;
  std::unique_ptr<canvas::CanvasRenderer> uiRenderer_;
  float playSpeed_ = 5.0f;
  std::unique_ptr<GameInput> gameInput_;
  bool showInput_ = false;
  // corner axes: turning smoothly to the chosen view
  struct ViewTurn {
    float fromYaw = 0, fromPitch = 0, toYaw = 0, toPitch = 0, t = 1.0f;
  } viewTurn_;
  // the view before the first axis click, for a middle click on the axes to go back to
  struct SavedView {
    float yawDeg = 0.0f, pitchDeg = 0.0f, orthoHeight = 0.0f;
    bool orthographic = false;
  };
  std::optional<SavedView> beforeAxes_;
  void restoreViewBeforeAxes();
 public:
  bool hasViewBeforeAxes() const { return beforeAxes_.has_value(); }
  void lookFromAxisForTest(int axis, bool positive) { lookFromAxis(axis, positive); }
  void restoreViewForTest() { restoreViewBeforeAxes(); }
  void tickViewForTest(float dt) { updateViewTurn(dt); }
  void clearSelectionForShot() { selected_ = ecs::kNullEntity; }
 private:
  bool orthoFromAxes_ = false;  // went orthographic because of an axis click: back to perspective on orbit
  void updateViewTurn(float dt);
 public:
  void lookFromAxis(int axis, bool positive);
 private:
  // play mode: carrying blocks and putting them on the grid
  bool postPreview_ = true;  // show post process volumes while editing too
public:
  ecs::Entity addHd2dVolume();
 private:
  void drawLightInspector(bool ja, scene::Light& l, bool& done);
  void drawVolumeInspector(bool ja, scene::PostVolume& v, bool& done);
  ecs::Entity carried_ = ecs::kNullEntity;
  glm::vec3 facing_{0.0f, 0.0f, -1.0f};  // the way the player last walked
  std::optional<scene::ObjectData> carryGhost_;
  void updateCarry(bool grabPressed);
 public:
  ecs::Entity carriedBlock() const { return carried_; }
  ecs::Entity spawnForTest(const scene::ObjectData& o);
 private:
  float jumpTime_ = -1.0f;  // seconds since the jump started (-1 = on the ground)
  bool alwaysRun_ = false;
  void updateHud();

  // Packaging (sandbox/packaging): the export window, and "this is a packaged game" (no editor
  // panels or editor keys, play never goes back to editing).
  std::unique_ptr<PackagePanel> package_;
  bool gameMode_ = false;
 public:
  PackagePanel& packaging() { return *package_; }
  void setGameMode(bool on) { gameMode_ = on; }
  bool gameMode() const { return gameMode_; }
};

}  // namespace devibe::app
