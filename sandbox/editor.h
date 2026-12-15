#pragma once
// The scene editor: place / pick / move objects with the mouse, edit their numbers,
// save and load scenes, and switch to Play to walk around.

#include <filesystem>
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
#include "devibe/project/project.h"
#include "devibe/scene/camera.h"
#include "devibe/scene/scene_data.h"
#include "devibe/scene/scene_world.h"
#include "gizmo.h"

namespace devibe::platform {
class Window;
}
namespace devibe::render {
class Renderer;
}
namespace devibe::ui {
class ImGuiLayer;
}

namespace devibe::app {

enum class Mode { Edit, Play };
enum class Tool { Select, Place };

class Editor {
  friend class Console;  // commands typed in the console work on the scene like the panels do

 public:
  Editor(platform::Window& window, render::Renderer& renderer, ui::ImGuiLayer& imgui,
         std::filesystem::path engineRoot, project::Project project);

  const project::Project& project() const { return project_; }
  // True after "switch project" was pressed: the program goes back to the project list.
  bool wantsProjectSwitch() const { return switchProject_; }

  void newScene();  // the starter layout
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
  void applyUndoState(const std::vector<scene::ObjectData>& state);
  void deleteSelected();
  void duplicateSelected();
  void rotateSelected(float degrees);
  void settingsFromCamera();
  void cameraFromSettings();
  void setStatus(const std::string& text);

  void drawToolPanel(bool ja);
  void drawInspector(bool ja);
  void drawStatusBar(bool ja);
  void drawFilePopups(bool ja);
  void drawInterchange(bool ja, float full);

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
  scene::EditHistory history_;

  Mode mode_ = Mode::Edit;
  Tool tool_ = Tool::Select;
  scene::PrefabKind placeKind_ = scene::PrefabKind::Cube;
  float placeYawDeg_ = 0.0f;
  ecs::Entity selected_ = ecs::kNullEntity;
  std::optional<scene::ObjectData> ghost_;
  std::vector<scene::ObjectData> playSnapshot_;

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
  std::vector<project::Asset> assets_list_;
  float assetsAge_ = 1e9f;  // seconds since the list was read
  std::filesystem::path pendingOpen_;  // a scene waiting for "unsaved changes?" to be answered
  bool pendingPlay_ = false;
  bool unsavedPopup_ = false;
  bool addAfterSave_ = false;
  bool thumbnailWanted_ = false;
  void captureThumbnail();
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
  void drawOutliner(bool ja);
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
};

}  // namespace devibe::app
