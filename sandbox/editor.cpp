#include "editor.h"
#include "modules.h"

#include "devibe/nodes/transform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_internal.h>  // DockBuilder: the first layout of the docked tabs

#include "devibe/interchange/interchange.h"
#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "devibe/scene/components.h"
#include "devibe/scene/picking.h"
#include "devibe/scene/systems.h"
#include "devibe/ui/imgui_layer.h"
#include "devibe/ui/theme.h"
#include "os_open.h"
#include "view_axes.h"
#include "devibe/scene/carry.h"
#include "devibe/scene/lights.h"
#include "devibe/scene/post_volume.h"
#include "devibe/version.h"
#include "devibe/core/image_io.h"
#include "devibe/project/editor_panels.h"

namespace devibe::app {
namespace {
constexpr float kRightColumn = 380.0f;    // inspector width (right)
constexpr float kLeftColumn = 300.0f;     // scene tree and files width (left)
constexpr float kContentHeight = 220.0f;   // content browser | FileSystem tabs at the bottom
}  // namespace

namespace {

namespace fs = std::filesystem;
using platform::Key;
using platform::MouseButton;
using scene::PrefabKind;

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::vector<PrefabKind> paletteKinds() {
  std::vector<PrefabKind> out;
  for (const scene::PrefabInfo& p : scene::allPrefabs())
    if (p.inPalette) out.push_back(p.kind);
  return out;
}

float wrapDegrees(float d) {
  while (d > 180.0f) d -= 360.0f;
  while (d < -180.0f) d += 360.0f;
  return d;
}

// Makes the dock area a tab sits in at least this tall, taking the room from the area above or
// below it (the timeline needs more rows than the content browser it shares the bottom with).
void growDockAreaOf(const char* windowId, float wantedHeight) {
  ImGuiWindow* w = ImGui::FindWindowByID(ImHashStr(windowId));
  ImGuiDockNode* node = w ? w->DockNode : nullptr;
  ImGuiDockNode* parent = node ? node->ParentNode : nullptr;
  if (!parent || parent->SplitAxis != ImGuiAxis_Y || !parent->ChildNodes[0] || !parent->ChildNodes[1]) return;
  ImGuiDockNode* other = parent->ChildNodes[0] == node ? parent->ChildNodes[1] : parent->ChildNodes[0];
  const float total = node->Size.y + other->Size.y;
  const float height = std::min(wantedHeight, total * 0.55f);
  if (node->Size.y >= height) return;
  node->SizeRef.y = height;
  other->SizeRef.y = total - height;
}

// The orbit camera as a place and a direction, and back (cameras of the scene are given like that).
sandbox_modules::ViewPose viewPoseOf(const scene::OrbitCamera& c) {
  sandbox_modules::ViewPose v;
  v.position = c.position();
  const glm::vec3 d = c.target - v.position;
  const float len = glm::length(d);
  if (len > 1e-6f) v.forward = d / len;
  v.fovDeg = c.fovDeg;
  v.focusDistance = std::max(0.1f, c.distance);
  return v;
}

scene::OrbitCamera cameraFromPose(const sandbox_modules::ViewPose& v, const scene::OrbitCamera& base) {
  scene::OrbitCamera c = base;  // keeps the near and far planes
  c.orthographic = false;
  c.fovDeg = std::clamp(v.fovDeg, 5.0f, 120.0f);
  c.distance = std::max(0.1f, v.focusDistance);
  // the orbit camera sits at target - forward * distance, so yaw / pitch are those of -forward
  c.yawDeg = std::abs(v.forward.x) < 1e-6f && std::abs(v.forward.z) < 1e-6f ? base.yawDeg : glm::degrees(std::atan2(-v.forward.x, -v.forward.z));
  c.pitchDeg = glm::degrees(std::asin(std::clamp(-v.forward.y, -1.0f, 1.0f)));
  c.target = v.position + v.forward * c.distance;
  return c;
}

}  // namespace

Editor::Editor(platform::Window& window, render::Renderer& renderer, ui::ImGuiLayer& imgui,
               fs::path engineRoot, project::Project project)
    : window_(window), renderer_(renderer), imgui_(imgui), root_(std::move(engineRoot)), project_(std::move(project)) {
  sandbox_modules::registerAll();  // 2D / UI node classes (optional modules)
  sandbox_modules::collisionLoadSettings(toUtf8(project_.dir));  // the project's own collision channels and presets
  sandbox_modules::particlesInit(renderer_, toUtf8(project_.dir));
  sceneDir_ = project_.scenesDir();
  assets_ = scene::createSceneAssets(renderer_);
  // materials made of nodes: 3D shapes with a "material" property are drawn by them from now on
  sandbox_modules::materialsInit(renderer_, toUtf8(project_.dir), {assets_.sphere, assets_.cube, assets_.meshes.groundQuad, assets_.grid});
  scene::createGround(reg_, assets_);
  code_.setRoot(root_);
  // game UI: parts from Canvas Conductor's format (+ game/ui/components/*.json if present)
  std::error_code ec;
  if (fs::exists(project_.uiDir() / "components", ec)) uiCatalog_.loadDirectory(toUtf8(project_.uiDir() / "components"));
  if (!uiFont_.loadSystemFont()) std::fprintf(stderr, "[UI] no system font found; UI text will be empty\n");
  uiRenderer_ = std::make_unique<canvas::CanvasRenderer>(renderer_, toUtf8(project_.dir));
  sandbox_modules::materialsAttach(*uiRenderer_);  // ... and 2D / UI nodes too
  gameInput_ = std::make_unique<GameInput>(project_.inputFile());
  reloadHud();
  fast_ = std::make_unique<FastScenePanel>(*this, renderer_);
  files_ = std::make_unique<FileSystemPanel>(*this, *fast_);
  console_ = std::make_unique<Console>(*this, root_);
  package_ = std::make_unique<PackagePanel>(*this, renderer_);
  fast_->load();
  files_->load();
  loadPrefs();
}

Editor::~Editor() {
  sandbox_modules::particlesShutdown();  // its GPU buffers go while the renderer is still there
  sandbox_modules::materialsShutdown();
}

void Editor::requestOpenScene(const fs::path& path, bool play) {
  if (dirty_) {  // ask first: save / don't save / cancel
    pendingOpen_ = path;
    pendingPlay_ = play;
    unsavedPopup_ = true;
    return;
  }
  openNow(path, play);
}

void Editor::openNow(const fs::path& path, bool play) {
  if (openScene(path) && play) setMode(Mode::Play);
}

void Editor::saveAsThenAddToFastScene() {
  addAfterSave_ = true;
  saveAsPopup_ = true;
}

void Editor::captureThumbnail() {
  thumbnailWanted_ = false;
  const std::string rel = project::projectRelative(project_, currentFile_);
  const int w = window_.framebufferWidth(), h = window_.framebufferHeight();
  if (rel.empty() || w <= 0 || h <= 0) return;
  auto pixels = renderer_.readPixels(w, h);
  // only the part the panels leave free (what the user sees of the scene)
  ImVec4 view = gameViewRect();
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  if (display.x <= 0 || display.y <= 0 || view.z < 16 || view.w < 16) view = ImVec4{0, 0, display.x, display.y};  // before the first UI frame
  if (display.x <= 0 || display.y <= 0) view = ImVec4{0, 0, static_cast<float>(w), static_cast<float>(h)};
  const float sx = display.x > 0 ? static_cast<float>(w) / display.x : 1.0f;
  const float sy = display.y > 0 ? static_cast<float>(h) / display.y : 1.0f;
  const int x0 = std::clamp(static_cast<int>(view.x * sx), 0, w - 1), y0 = std::clamp(static_cast<int>(view.y * sy), 0, h - 1);
  const int cw = std::clamp(static_cast<int>(view.z * sx), 1, w - x0), ch = std::clamp(static_cast<int>(view.w * sy), 1, h - y0);
  std::vector<std::uint8_t> crop(static_cast<std::size_t>(cw) * ch * 4);
  for (int y = 0; y < ch; ++y)
    std::copy_n(&pixels[(static_cast<std::size_t>(y0 + y) * w + x0) * 4], static_cast<std::size_t>(cw) * 4, &crop[static_cast<std::size_t>(y) * cw * 4]);
  const auto small = project::makeThumbnail(crop, cw, ch, FastScenePanel::kThumbW, FastScenePanel::kThumbH);
  const fs::path file = project::thumbnailFile(project_, rel);
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  if (writePng(toUtf8(file), FastScenePanel::kThumbW, FastScenePanel::kThumbH, small)) fast_->thumbnailChanged(rel);
}

std::vector<std::uint8_t> Editor::grabScene(int& width, int& height) {
  width = window_.framebufferWidth();
  height = window_.framebufferHeight();
  if (width <= 0 || height <= 0) return {};
  const bool thumbnail = thumbnailWanted_;
  thumbnailWanted_ = false;  // (this is not the moment for the Fast Scene picture)
  render();
  thumbnailWanted_ = thumbnail;
  return renderer_.readPixels(width, height);
}

bool Editor::reloadHud() {
  std::string error;
  if (!hud_.loadFile(toUtf8(project_.uiDir() / "hud.ui.json"), &error)) {
    std::fprintf(stderr, "[UI] %s\n", error.c_str());
    return false;
  }
  return true;
}

void Editor::updateHud() {
  platform::Input& in = window_.input();
  const glm::vec2 fb{static_cast<float>(window_.framebufferWidth()), static_cast<float>(window_.framebufferHeight())};
  const glm::vec2 win{std::max(1.0f, in.windowWidth()), std::max(1.0f, in.windowHeight())};
  const glm::vec2 ratio = fb / win;  // window points -> framebuffer pixels (differs on HiDPI screens)
  hud_.layout(fb, uiCatalog_, &uiFont_);
  canvas::UiInput ui;
  const ImGuiIO& io = ImGui::GetIO();
  if (!io.WantCaptureMouse) {
    ui.mouse = glm::vec2{in.mouseX(), in.mouseY()} * ratio;
    ui.mouseDown = in.mouseDown(MouseButton::Left);
    ui.mousePressed = in.mousePressed(MouseButton::Left);
    ui.mouseReleased = in.mouseReleased(MouseButton::Left);
    ui.wheel = in.scrollY();
  } else {
    ui.mouseReleased = in.mouseReleased(MouseButton::Left);
  }
  ui.typed = in.typedText();
  ui.backspace = in.pressed(Key::Backspace);
  ui.enter = in.pressed(Key::Enter);
  ui.escape = in.pressed(Key::Escape);
  for (const canvas::UiEvent& e : hud_.update(ui, uiCatalog_)) {
    if (e.name == "SpeedSlider") {
      playSpeed_ = static_cast<float>(hud_.number("SpeedSlider").value_or(playSpeed_));
      hud_.set("SpeedLabel", "text", "歩く速さ " + std::to_string(static_cast<int>(std::lround(playSpeed_))) + " m/秒");
    } else if (e.name == "AlwaysRun") {
      alwaysRun_ = hud_.flag("AlwaysRun").value_or(false);
    } else if (e.name == "ResetButton") {
      const ecs::Entity player = scene::findPlayer(reg_);
      nodes::SceneTree before;
      if (reg_.valid(player) && before.fromJson(playSnapshot_)) {
        for (const auto& o : scene::objectsOfTree(before))
          if (o.kind == PrefabKind::Player) reg_.get<scene::Transform>(player).position = o.position;
      }
      setStatus("はじめの場所に戻りました");
    } else if (e.name == "HideButton") {
      hud_.visible = false;
      setStatus("ゲームの UI を隠しました（F3 で出す）");
    } else if (e.name == "NameInput" && e.kind == canvas::UiEvent::Kind::Pressed) {
      const std::string name = hud_.text("NameInput").value_or("");
      hud_.set("Greeting", "text", name.empty() ? std::string() : "ようこそ、" + name + " さん");
    }
  }
}

// ---------------------------------------------------------------- scenes

void Editor::newScene() {
  using scene::makeDefaultObject;
  std::vector<scene::ObjectData> objs;
  objs.push_back(makeDefaultObject(PrefabKind::Player));

  // trees around the edge (same layout every time)
  std::uint32_t seed = 12345;
  auto rnd = [&seed]() {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24);
  };
  for (int placed = 0; placed < 24;) {
    const glm::vec3 p{(rnd() * 2.0f - 1.0f) * 18.0f, 0.0f, (rnd() * 2.0f - 1.0f) * 18.0f};
    if (std::max(std::abs(p.x), std::abs(p.z)) < 9.0f) continue;
    auto t = makeDefaultObject(PrefabKind::Tree, p);
    t.scale = glm::vec3{0.8f + rnd() * 0.6f};
    objs.push_back(t);
    ++placed;
  }
  // a small prototype playground
  auto add = [&](PrefabKind k, glm::vec3 pos, glm::vec3 scale, float yaw = 0.0f) {
    auto o = makeDefaultObject(k, pos);
    o.scale = scale;
    o.yawDeg = yaw;
    objs.push_back(o);
  };
  add(PrefabKind::Plate, {4.0f, 0.0f, -2.5f}, {3.0f, 0.3f, 3.0f});
  add(PrefabKind::Ramp, {4.0f, 0.0f, 0.0f}, {2.0f, 0.3f, 2.0f});
  add(PrefabKind::Sphere, {4.5f, 0.3f, -3.0f}, {0.8f, 0.8f, 0.8f});
  add(PrefabKind::Cube, {-4.0f, 0.0f, -3.0f}, {1, 1, 1});
  add(PrefabKind::Cube, {-4.0f, 1.0f, -3.0f}, {1, 1, 1});
  add(PrefabKind::Cube, {-3.0f, 0.0f, -3.0f}, {1, 1, 1});
  add(PrefabKind::Cylinder, {-5.0f, 0.0f, 1.5f}, {1.0f, 2.0f, 1.0f});
  add(PrefabKind::Cone, {-2.5f, 0.0f, 3.5f}, {1, 1, 1});
  add(PrefabKind::Character, {2.0f, 0.0f, 3.0f}, {1, 1, 1});
  // a little hill of soil and grass blocks (the shader draws their look)
  for (int x = -7; x <= -5; ++x)
    for (int z = -2; z <= -1; ++z) add(PrefabKind::GrassBlock, {float(x), 0.0f, float(z)}, {1, 1, 1});
  add(PrefabKind::DirtBlock, {-7.0f, 1.0f, -2.0f}, {1, 1, 1});
  add(PrefabKind::GrassBlock, {-7.0f, 2.0f, -2.0f}, {1, 1, 1});
  add(PrefabKind::GrassBlock, {-6.0f, 1.0f, -2.0f}, {1, 1, 1});
  add(PrefabKind::DirtBlock, {-2.0f, 0.0f, -1.0f}, {1, 1, 1});

  sandbox_modules::sequencerEndPreview(tree_, true);  // the timeline lets go of the scene that goes away
  releaseSceneCamera();
  scene::treeFromObjects(tree_, objs);
  world_.rebuild(reg_, assets_, tree_);
  settings_ = scene::SceneSettings{};
  cameraFromSettings();
  camera_.target = glm::vec3{0.0f};
  history_.reset(tree_.toJson());
  selectNode(nodes::kNoNode);
  currentFile_.clear();
  dirty_ = false;
}

void Editor::newScene2D() {
  if (mode_ == Mode::Play) setMode(Mode::Edit);
  sandbox_modules::sequencerEndPreview(tree_, true);
  releaseSceneCamera();
  tree_.clear("Node2D", "Scene");
  world_.rebuild(reg_, assets_, tree_);  // a 2D scene has no 3D player
  settings_ = scene::SceneSettings{};
  cameraFromSettings();
  camera_.target = glm::vec3{0.0f};
  history_.reset(tree_.toJson());
  selectNode(nodes::kNoNode);
  currentFile_.clear();
  dirty_ = false;
  view2DTouched_ = false;
  setView2D(true);
  setStatus("新しい 2D シーンにしました（「+ 追加」→ 2D・UI からノードを足せます）");
}

bool Editor::is2DScene() const {
  const nodes::Family f = tree_.root().family();
  return f == nodes::Family::Canvas2D || f == nodes::Family::Control;
}

bool Editor::openScene(const fs::path& path) {
  scene::SceneData data;
  std::string error;
  int skipped = 0;
  if (!scene::loadSceneFile(toUtf8(path), data, &error, &skipped)) {
    setStatus("読み込めませんでした: " + error);
    return false;
  }
  if (mode_ == Mode::Play) setMode(Mode::Edit);
  sandbox_modules::sequencerEndPreview(tree_, true);  // the timeline lets go of the scene that goes away
  releaseSceneCamera();
  // files from before the node tree have only the flat list of objects
  if (data.nodes.empty() || !tree_.fromJson(data.nodes, &error)) scene::treeFromObjects(tree_, data.objects);
  world_.rebuild(reg_, assets_, tree_);
  settings_ = data.settings;
  cameraFromSettings();
  const ecs::Entity player = scene::findPlayer(reg_);
  camera_.target = reg_.valid(player) ? reg_.get<scene::Transform>(player).position : glm::vec3{0.0f};
  history_.reset(tree_.toJson());
  selectNode(nodes::kNoNode);
  currentFile_ = path;
  dirty_ = false;
  // a 2D or UI scene opens in the 2D view (it has no 3D world to look at), a 3D scene in the 3D view
  view2DTouched_ = false;
  setView2D(is2DScene());
  if (fast_ && !fast_->hasThumbnail(project::projectRelative(project_, path))) requestThumbnail();
  setStatus("読み込みました: " + toUtf8(path.filename()) +
            (skipped ? "（知らない種類 " + std::to_string(skipped) + " 個は飛ばしました）" : ""));
  return true;
}

bool Editor::saveScene(const fs::path& path) {
  if (mode_ == Mode::Play) setMode(Mode::Edit);  // save the edited layout, not where play left things
  settingsFromCamera();
  syncWorld();
  // What is saved is the scene as it was placed, not a moment of a sequence the timeline shows.
  sandbox_modules::sequencerSuspend(tree_);
  scene::SceneData data;
  data.settings = settings_;
  data.objects = scene::objectsOfTree(tree_);
  data.nodes = tree_.toJson();
  sandbox_modules::sequencerResume(tree_);
  std::string error;
  if (!scene::saveSceneFile(toUtf8(path), data, &error)) {
    setStatus("保存できませんでした: " + error);
    return false;
  }
  currentFile_ = path;
  dirty_ = false;
  setStatus("保存しました: " + toUtf8(path.filename()));
  requestThumbnail();  // Fast Scene shows the scene as it was saved
  if (addAfterSave_) {
    addAfterSave_ = false;
    fast_->addCurrentScene();
  }
  return true;
}

fs::path Editor::exportDir() const {
  std::string name = currentFile_.empty() ? std::string("untitled") : toUtf8(currentFile_.filename());
  for (const char* ext : {".json", ".scene"}) {
    const std::string e = ext;
    if (name.size() > e.size() && name.compare(name.size() - e.size(), e.size(), e) == 0) name.resize(name.size() - e.size());
  }
  return project_.exportsDir() / fromUtf8(name);
}

int Editor::exportForOtherEngines(const fs::path& dir) {
  namespace ix = interchange;
  if (mode_ == Mode::Play) setMode(Mode::Edit);
  settingsFromCamera();
  scene::SceneData data;
  data.settings = settings_;
  data.objects = scene::collectObjects(reg_);
  ix::GltfOptions options;
  options.sceneName = toUtf8(dir.filename());
  std::string error;
  int written = 0;
  auto write = [&](const fs::path& p, const std::string& text) {
    if (!error.empty()) return;
    if (ix::writeTextFile(toUtf8(p), text, &error)) ++written;
  };
  write(dir / "scene.gltf", ix::sceneToGltf(data, options));
  write(dir / "objects.csv", ix::objectsToCsv(data.objects));
  write(dir / "parameters.json", ix::settingsToJson(data.settings));
  for (const scene::PrefabInfo& info : scene::allPrefabs()) {
    write(dir / "parts" / (std::string(info.id) + ".gltf"), ix::objectToGltf(scene::makeDefaultObject(info.kind)));
  }
  std::error_code ec;
  if (reg_.valid(selected_) && reg_.has<scene::SceneObject>(selected_)) {
    scene::SceneData one;
    one.objects.push_back(scene::objectDataOf(reg_, selected_));
    ix::GltfOptions o2;
    o2.includeGround = false;
    o2.includeSettings = false;
    o2.sceneName = "Selected";
    write(dir / "selected.gltf", ix::sceneToGltf(one, o2));
  } else {
    fs::remove(dir / "selected.gltf", ec);
  }
  if (!error.empty()) {
    setStatus("書き出せませんでした: " + error);
    return -1;
  }
  setStatus("書き出しました（" + std::to_string(written) + " ファイル）: exports/" + toUtf8(dir.filename()));
  return written;
}

bool Editor::importFromFile(const fs::path& path) {
  namespace ix = interchange;
  std::string text, error;
  if (!ix::readTextFile(toUtf8(path), text, &error)) {
    setStatus(error);
    return false;
  }
  if (mode_ == Mode::Play) setMode(Mode::Edit);
  const std::string ext = toUtf8(path.extension());
  int skipped = 0;
  if (ext == ".json") {
    if (!ix::settingsFromJson(text, settings_, &error)) {
      setStatus("読み込めませんでした: " + error);
      return false;
    }
    cameraFromSettings();
    dirty_ = true;
    setStatus("数値を読み込みました: " + toUtf8(path.filename()));
    return true;
  }
  std::vector<scene::ObjectData> objects;
  bool ok = false;
  if (ext == ".gltf") {
    scene::SceneData data;
    data.settings = settings_;
    ok = ix::sceneFromGltf(text, data, &error, &skipped);
    if (ok) {
      objects = std::move(data.objects);
      settings_ = data.settings;
      cameraFromSettings();
    }
  } else if (ext == ".csv") {
    ok = ix::objectsFromCsv(text, objects, &error, &skipped);
  } else {
    error = ".gltf / .csv / .json だけ読み込めます";
  }
  if (!ok) {
    setStatus("読み込めませんでした: " + error);
    return false;
  }
  scene::loadObjects(reg_, assets_, objects);
  selected_ = ecs::kNullEntity;
  commitEdit();  // undoable with Ctrl+Z
  setStatus("読み込みました: " + toUtf8(path.filename()) + " / " + std::to_string(objects.size()) + " 個" +
            (skipped ? "（使えない物 " + std::to_string(skipped) + " 個は飛ばしました）" : ""));
  return true;
}

void Editor::settingsFromCamera() {
  const scene::OrbitCamera& own = ownCamera();  // not a camera of the scene that shows the picture right now
  settings_.cameraYawDeg = own.yawDeg;
  settings_.cameraPitchDeg = own.pitchDeg;
  settings_.cameraDistance = own.distance;
  settings_.cameraFovDeg = own.fovDeg;
  settings_.cameraOrthographic = own.orthographic;
  settings_.cameraOrthoHeight = own.orthoHeight;
}

void Editor::cameraFromSettings() {
  camera_.yawDeg = settings_.cameraYawDeg;
  camera_.pitchDeg = settings_.cameraPitchDeg;
  camera_.distance = settings_.cameraDistance;
  camera_.fovDeg = settings_.cameraFovDeg;
  camera_.orthographic = settings_.cameraOrthographic;
  camera_.orthoHeight = settings_.cameraOrthoHeight;
}

void Editor::setStatus(const std::string& text) {
  status_ = text;
  statusTime_ = 5.0f;
  std::printf("[Editor] %s\n", text.c_str());
}

// ---------------------------------------------------------------- editing helpers

void Editor::commitEdit() {
  world_.pull(reg_, tree_, placeParent());
  // While the timeline shows a moment of a sequence: with "auto key", a tracked value that was
  // just changed becomes a key at that time.
  const std::string keyed = sandbox_modules::sequencerBeforeCommit(tree_);
  if (!keyed.empty()) setStatus(keyed);
  world_.push(reg_, assets_, tree_);
  syncSelection();
  // The undo step holds the scene as it was placed (like the saved file), not the shown moment.
  sandbox_modules::sequencerSuspend(tree_);
  history_.commit(tree_.toJson());
  dirty_ = true;
  if (sandbox_modules::sequencerResume(tree_)) world_.push(reg_, assets_, tree_);
}

void Editor::applyUndoState(const std::string& state) {
  // the same node stays selected (ids are kept in the saved tree)
  if (!tree_.fromJson(state)) return;
  sandbox_modules::sequencerTreeReplaced();  // the tree holds the scene as placed; a shown moment comes back on top
  sandbox_modules::sequencerResume(tree_);
  world_.rebuild(reg_, assets_, tree_);
  if (!tree_.find(selNode_)) selNode_ = nodes::kNoNode;
  selected_ = world_.entityOf(selNode_);
  lastSelEntity_ = selected_;
  lastSelNode_ = selNode_;
  dirty_ = true;
}

void Editor::selectNode(nodes::NodeId id) {
  selNode_ = tree_.find(id) ? id : nodes::kNoNode;
  if (const nodes::Node* n = tree_.find(selNode_); n && mode_ == Mode::Edit) {
    if (isCanvasNode(*n)) setView2D(true);
    else if (n->family() == nodes::Family::Spatial3D) setView2D(false);
  }
  selected_ = world_.entityOf(selNode_);
  lastSelNode_ = selNode_;
  lastSelEntity_ = selected_;
  if (selNode_) scrollToNode_ = selNode_;
}

// Who changed the selection last wins: the 3D view / console (selected_ entity) or the scene dock (selNode_).
void Editor::syncSelection() {
  if (selected_ != lastSelEntity_) {
    selNode_ = reg_.valid(selected_) ? world_.nodeOf(selected_) : nodes::kNoNode;
    if (selNode_) scrollToNode_ = selNode_;
  }
  if (selNode_ && !tree_.find(selNode_)) selNode_ = nodes::kNoNode;
  selected_ = world_.entityOf(selNode_);
  lastSelEntity_ = selected_;
  lastSelNode_ = selNode_;
}

void Editor::syncWorld() {
  if (mode_ != Mode::Edit) return;
  world_.pull(reg_, tree_, placeParent());
  world_.push(reg_, assets_, tree_);
  syncSelection();
}

nodes::Node* Editor::placeParent() {
  // like Godot: new things go under the selected node when it is a plain 3D group, else under the root
  nodes::Node* n = tree_.find(selNode_);
  if (n && n->type() == "Node3D") return n;
  return &tree_.root();
}

void Editor::deleteSelected() { deleteNode(selNode_); }

void Editor::deleteNode(nodes::NodeId id) {
  nodes::Node* n = tree_.find(id);
  if (!n) return;
  if (!n->parent()) {
    setStatus("いちばん上のノード（シーンの根）は消せません");
    return;
  }
  bool hasPlayer = scene::isPlayerNode(*n);
  for (nodes::Node* d : tree_.all())
    if (n->isAncestorOf(*d) && scene::isPlayerNode(*d)) hasPlayer = true;
  if (hasPlayer && tree_.root().family() == nodes::Family::Spatial3D) {
    setStatus("プレイヤーは消せません（1人必要です）");
    return;
  }
  tree_.remove(id);
  if (id == selNode_) selectNode(nodes::kNoNode);
  world_.push(reg_, assets_, tree_);
  commitEdit();
}

void Editor::duplicateSelected() { duplicateNode(selNode_); }

void Editor::duplicateNode(nodes::NodeId id) {
  nodes::Node* src = tree_.find(id);
  if (!src || !src->parent()) return;
  nodes::Node* copy = tree_.duplicate(id);
  if (!copy) return;
  // a copy of the player becomes a paper person (one player per scene)
  for (nodes::Node* d : tree_.all()) {
    if ((d == copy || copy->isAncestorOf(*d)) && scene::isPlayerNode(*d)) {
      tree_.changeType(d->id(), "Sprite3D");
      if (d == copy) tree_.rename(d->id(), "Character");
    }
  }
  if (copy->family() == nodes::Family::Spatial3D) {
    // next to the original, to the right on screen
    const glm::vec3 right = scene::groundRight(camera_.yawDeg);
    const float step = std::max(1.0f, settings_.gridSize * 2.0f);
    glm::vec3 offset{std::round(right.x) * step, 0.0f, std::round(right.z) * step};
    if (offset == glm::vec3{0.0f}) offset.x = step;
    nodes::setGlobalPosition3D(*copy, nodes::globalPosition3D(*copy) + offset);
  } else if (copy->isA("Node2D")) {
    copy->set("position", copy->getVec2("position") + glm::vec2{32.0f, 32.0f});
  }
  world_.push(reg_, assets_, tree_);
  selectNode(copy->id());
  commitEdit();
}

void Editor::rotateSelected(float degrees) {
  if (!reg_.valid(selected_)) return;
  auto& so = reg_.get<scene::SceneObject>(selected_);
  so.yawDeg = wrapDegrees(so.yawDeg + degrees);
  commitEdit();
}

void Editor::setMode(Mode mode) {
  if (mode == mode_) return;
  releaseSceneCamera();  // each mode starts from its own camera; a camera of the scene takes over again right after
  if (mode == Mode::Play) {
    sandbox_modules::sequencerEndPreview(tree_);  // a moment the timeline shows: back to the scene as placed first
    syncWorld();
    playSnapshot_ = tree_.toJson();
    ghost_.reset();
    carried_ = ecs::kNullEntity;
    carryGhost_.reset();
    dragging_ = false;
    playSpeed_ = settings_.playerSpeed;
    hud_.visible = !is2DScene();  // the sample HUD belongs to the 3D walk-around; a 2D scene brings its own UI nodes
    sandbox_modules::resetUi();
    sandbox_modules::animStart(tree_);  // timers and tweens with autostart / autoplay
    sandbox_modules::audioStart(tree_);  // sounds with autoplay
    sandbox_modules::collisionReset();  // overlaps start fresh: what already touches "begins" on the first frame
    sandbox_modules::collisionSync(tree_);
    sandbox_modules::particlesStart();  // effects with autoplay begin from nothing
    sandbox_modules::sequencerStart(tree_);  // cutscenes with autoplay
    sandbox_modules::stateTreeStart(tree_);  // state trees with autostart (before chase: it may take one over)
    sandbox_modules::chaseStart(tree_, toUtf8(project_.dir));  // a tag game (ChaseArena2D), if the scene has one
    hud_.set("SpeedSlider", "value", static_cast<double>(playSpeed_));
    hud_.set("SpeedLabel", "text", "歩く速さ " + std::to_string(static_cast<int>(std::lround(playSpeed_))) + " m/秒");
  } else {
    // back to editing: everything returns to where it was placed
    sandbox_modules::animStop();
    sandbox_modules::audioStop();
    sandbox_modules::sequencerStop();
    sandbox_modules::collisionReset();
    sandbox_modules::chaseStop();
    sandbox_modules::stateTreeStop();
    const bool wasDirty = dirty_;
    applyUndoState(playSnapshot_);
    dirty_ = wasDirty;
    carried_ = ecs::kNullEntity;
    carryGhost_.reset();
    const ecs::Entity player = scene::findPlayer(reg_);
    if (reg_.valid(player)) camera_.target = reg_.get<scene::Transform>(player).position;
  }
  mode_ = mode;
}

void Editor::showCodeViewer(bool show, int tab) {
  showCode_ = show;
  if (show) {
    code_.refresh();
    code_.showTab(tab);
  }
}

std::optional<glm::vec3> Editor::groundPointUnderPixel(glm::vec2 pixel) const {
  const platform::Input& in = window_.input();
  const glm::vec2 size{in.windowWidth(), in.windowHeight()};
  const float aspect = size.y > 0.0f ? size.x / size.y : 1.0f;
  const scene::Ray ray = scene::rayFromScreen(camera_, aspect, scene::pixelToNdc(pixel, size));
  return scene::intersectGround(ray, 0.0f);
}

// ---------------------------------------------------------------- update

void Editor::update(float dt) {
  time_ += dt;
  console_->tick(dt);
  if (statusTime_ > 0.0f) statusTime_ -= dt;
  platform::Input& in = window_.input();
  const ImGuiIO& io = ImGui::GetIO();
  // (a module's own editor - the material graph - may have the keyboard: then the keys are its)
  const bool typing = io.WantTextInput || (mode_ == Mode::Edit && sandbox_modules::keyboardTaken());
  const bool ctrl = in.down(Key::LeftCtrl);
  renderer_.setTime(time_);  // materials that move
  sandbox_modules::materialsUpdate(dt);

  if (!typing && !gameMode_) {  // a packaged game has no editor keys
    if (in.pressed(Key::Tab) && !hud_.wantsKeyboard()) setMode(mode_ == Mode::Edit ? Mode::Play : Mode::Edit);
    if (in.pressed(Key::F1)) showPanels_ = !showPanels_;
    if (in.down(Key::LeftCtrl) && in.pressed(Key::Space)) showContent_ = !showContent_;
    if (in.pressed(Key::F2)) showCodeViewer(!showCode_);
    if (ctrl && in.pressed(Key::S)) {
      if (currentFile_.empty()) saveAsPopup_ = true;
      else saveScene(currentFile_);
    }
  }

  // the player's speed comes from the scene settings
  const ecs::Entity player = scene::findPlayer(reg_);
  if (auto* pc = reg_.tryGet<scene::PlayerControl>(player)) {
    pc->speed = mode_ == Mode::Play ? playSpeed_ : settings_.playerSpeed;
    pc->runMultiplier = settings_.playerRunMultiplier;
  }

  gameInput_->update(in);
  if (in.pressed(Key::F3) && mode_ == Mode::Play && !gameMode_) hud_.visible = !hud_.visible;
  syncWorld();  // inspector / gizmo edits of last frame -> world, world moves -> nodes
  if (mode_ == Mode::Play) {
    updateHud();
    updateGameUi();
    bool animated = false, sequenced = false;
    for (const std::string& e : sandbox_modules::animStep(tree_, dt, animated)) std::printf("[Anim] %s\n", e.c_str());
    // cutscenes: they move nodes, and set off sounds, effects, tweens and each other
    for (const std::string& e : sandbox_modules::sequencerStep(tree_, dt, sequenced)) std::printf("[Sequence] %s\n", e.c_str());
    if (animated || sequenced) world_.push(reg_, assets_, tree_);  // tweens and tracks on 3D nodes move them in the world
    sandbox_modules::audioUpdate(tree_, camera_.position(), camera_.target - camera_.position());  // the camera hears
    {
      // the tag game: move_* moves the player (2D: y goes down, the actions' "up" is +y); not during a cutscene
      const bool steer = !typing && !sandbox_modules::sequencerBlocksInput(tree_);
      const glm::vec2 axis = steer ? gameInput_->state().vector("move_left", "move_right", "move_down", "move_up") : glm::vec2{0.0f};
      bool chased = false;
      for (const std::string& e : sandbox_modules::chaseStep(tree_, dt, {axis.x, -axis.y}, chased))
        std::printf("[Chase] %s\n", e.c_str());
    }
    for (const std::string& e : sandbox_modules::stateTreeStep(tree_, dt)) std::printf("[StateTree] %s\n", e.c_str());
    updatePlay(dt);
    if (mode_ == Mode::Play) {  // (Esc in updatePlay goes back to editing)
      // The nodes follow what moved in the world this frame (the player, a carried block), so
      // whatever hangs under them (collision shapes, sounds ...) follows too. Leaving play puts
      // the scene back, so this never reaches the saved scene.
      world_.pull(reg_, tree_);
      sandbox_modules::collisionSync(tree_);
      for (const std::string& e : sandbox_modules::collisionStep()) {
        std::printf("[Collision] %s\n", e.c_str());
        setStatus(e);
      }
    }
  } else {
    updateEdit(dt);
    // the timeline's moment in the scene (and its play button): what it moves goes to the 3D world
    if (mode_ == Mode::Edit && sandbox_modules::sequencerEditUpdate(tree_, dt)) world_.push(reg_, assets_, tree_);
  }
  applySceneCamera();  // a camera of the scene may take over the view (a sequence's camera cut ...)
  // particle effects: the game's in play, a running preview while editing
  sandbox_modules::particlesUpdate(tree_, dt, mode_ == Mode::Edit);

  scene::syncSceneObjects(reg_, mode_ == Mode::Edit ? selected_ : ecs::kNullEntity, time_);
}

void Editor::lookFromAxis(int axis, bool positive) {
  const AxisView v = axisView(axis, positive);
  // remember where we were, only the first time (clicking X then Y still goes back to the start)
  if (!beforeAxes_) beforeAxes_ = SavedView{camera_.yawDeg, camera_.pitchDeg, camera_.orthoHeight, camera_.orthographic};
  viewTurn_.fromYaw = camera_.yawDeg;
  viewTurn_.fromPitch = camera_.pitchDeg;
  viewTurn_.toYaw = camera_.yawDeg + wrapDegrees(v.yawDeg - camera_.yawDeg);  // the short way round
  viewTurn_.toPitch = v.pitchDeg;
  viewTurn_.t = 0.0f;
  if (!camera_.orthographic) {
    camera_.orthoHeight = camera_.distance * 2.0f * std::tan(glm::radians(camera_.fovDeg) * 0.5f);
    camera_.orthographic = true;  // straight views are easier to read without perspective (like Blender/Unreal)
    orthoFromAxes_ = true;
  }
  setStatus(std::string(v.nameJa) + " から見ています（軸を中クリックで元の視点に戻ります）");
}

void Editor::lookAround(glm::vec2 deltaDeg) {
  if (deltaDeg == glm::vec2{0.0f}) return;
  const glm::vec3 eye = camera_.position();
  camera_.yawDeg = wrapDegrees(camera_.yawDeg - deltaDeg.x);
  camera_.pitchDeg = std::clamp(camera_.pitchDeg + deltaDeg.y, -89.0f, 89.0f);
  // keep the eye still: move the focus point so it sits in front of the eye again
  camera_.target = eye - (camera_.position() - camera_.target);
  viewTurn_.t = 1.0f;
  beforeAxes_.reset();
  if (orthoFromAxes_) {
    camera_.orthographic = false;
    orthoFromAxes_ = false;
  }
}

void Editor::restoreViewBeforeAxes() {
  if (!beforeAxes_) return;
  const SavedView b = *beforeAxes_;
  beforeAxes_.reset();
  viewTurn_.fromYaw = camera_.yawDeg;
  viewTurn_.fromPitch = camera_.pitchDeg;
  viewTurn_.toYaw = camera_.yawDeg + wrapDegrees(b.yawDeg - camera_.yawDeg);
  viewTurn_.toPitch = b.pitchDeg;
  viewTurn_.t = 0.0f;
  camera_.orthographic = b.orthographic;  // perspective or parallel, as it was
  camera_.orthoHeight = b.orthoHeight;
  orthoFromAxes_ = false;
  setStatus(b.orthographic ? "元の視点に戻しました（平行投影）" : "元の視点に戻しました（透視投影）");
}

void Editor::updateViewTurn(float dt) {
  if (viewTurn_.t >= 1.0f) return;
  viewTurn_.t = std::min(1.0f, viewTurn_.t + dt / 0.25f);
  const float e = 1.0f - (1.0f - viewTurn_.t) * (1.0f - viewTurn_.t);  // ease out
  camera_.yawDeg = viewTurn_.fromYaw + (viewTurn_.toYaw - viewTurn_.fromYaw) * e;
  camera_.pitchDeg = viewTurn_.fromPitch + (viewTurn_.toPitch - viewTurn_.fromPitch) * e;
  if (viewTurn_.t >= 1.0f) camera_.yawDeg = wrapDegrees(camera_.yawDeg);
}

void Editor::updateCameraControls(float dt, bool allowKeys, bool allowMouse) {
  platform::Input& in = window_.input();
  updateViewTurn(dt);
  if (allowKeys && (in.down(Key::Q) || in.down(Key::E))) {
    if (in.down(Key::Q)) camera_.yawDeg -= 90.0f * dt;
    if (in.down(Key::E)) camera_.yawDeg += 90.0f * dt;
    camera_.yawDeg = wrapDegrees(camera_.yawDeg);
    viewTurn_.t = 1.0f;
    beforeAxes_.reset();  // turned by hand: this is the new view
    if (orthoFromAxes_) {
      camera_.orthographic = false;
      orthoFromAxes_ = false;
      if (std::abs(camera_.pitchDeg) < 15.0f || std::abs(camera_.pitchDeg) > 89.0f) camera_.pitchDeg = settings_.cameraPitchDeg;
    }
  }
  if (allowMouse && in.scrollY() != 0.0f) {
    const float zoom = std::pow(0.9f, in.scrollY());
    camera_.distance = std::clamp(camera_.distance * zoom, 4.0f, 60.0f);
    camera_.orthoHeight = std::clamp(camera_.orthoHeight * zoom, 4.0f, 60.0f);
  }
}

void Editor::updatePlay(float dt) {
  platform::Input& in = window_.input();
  const ImGuiIO& io = ImGui::GetIO();
  const bool typingInHud = hud_.wantsKeyboard() || in.pressed(Key::Enter);
  const bool typing = io.WantTextInput || typingInHud;
  if (!typing && in.pressed(Key::Escape) && !gameMode_) {  // (a packaged game has no editor to go back to)
    setMode(Mode::Edit);
    return;
  }
  // a cutscene is on: the player and the camera are not steered (Esc above still goes back to editing)
  const bool keys = !typing && !sandbox_modules::sequencerBlocksInput(tree_);
  const input::ActionState& act = gameInput_->state();
  // camera: mouse wheel zooms; look_* actions (Q/E keys, right stick) turn and tilt.
  // While a camera of the scene shows the picture, the game's own camera (game) keeps following
  // the player unseen; walking directions go by the camera that is on screen (camera_).
  scene::OrbitCamera& game = ownCamera();
  if (!ownCamera_) updateCameraControls(dt, false, !io.WantCaptureMouse && !hud_.wantsMouse());
  if (keys) {
    game.yawDeg = wrapDegrees(game.yawDeg + (act.value("look_right") - act.value("look_left")) * 90.0f * dt);
    game.pitchDeg = std::clamp(game.pitchDeg + (act.value("look_down") - act.value("look_up")) * 45.0f * dt, 20.0f, 85.0f);
    if (act.pressed("menu") && !in.pressed(Key::Escape)) hud_.visible = !hud_.visible;
  }

  scene::MoveInput move;
  if (keys) {
    move.axis = act.vector("move_left", "move_right", "move_down", "move_up");
    move.run = act.down("run") != alwaysRun_;
  }
  scene::playerControlSystem(reg_, move, camera_.yawDeg);
  if (glm::dot(move.axis, move.axis) > 0.01f) facing_ = scene::moveDirectionFromInput(move.axis, camera_.yawDeg);
  const ecs::Entity player = scene::findPlayer(reg_);
  const glm::vec3 before = reg_.valid(player) ? reg_.get<scene::Transform>(player).position : glm::vec3{0.0f};
  scene::walkOnTerrainSystem(reg_, dt, scene::kWorldHalfExtent - 0.5f);
  if (!reg_.valid(player)) return;  // a 2D or UI scene: nobody to walk
  // a simple hop on "jump" (no physics yet: up and down on a curve, landing where the ground is)
  auto& t = reg_.get<scene::Transform>(player);
  if (keys && act.pressed("jump") && jumpTime_ < 0.0f) jumpTime_ = 0.0f;
  float hop = 0.0f;  // height above the ground this frame (while in the air you can step onto higher blocks)
  if (jumpTime_ >= 0.0f) {
    constexpr float kJumpDuration = 0.5f, kJumpHeight = 1.0f;
    jumpTime_ += dt;
    const float u = std::min(jumpTime_ / kJumpDuration, 1.0f);
    hop = 4.0f * kJumpHeight * u * (1.0f - u);
    t.position.y += hop;
    if (u >= 1.0f) jumpTime_ = -1.0f;
  }
  // Collision shapes that block the player (invisible walls, solid trees ...): slide along them.
  // Blocks themselves stay with the terrain rules above (steps and ramps can be walked up).
  sandbox_modules::collisionSync(tree_);
  t.position = sandbox_modules::collisionMovePlayer(tree_, before, t.position);
  updateCarry(keys && act.pressed("grab"));
  for (const char* name : {"jump", "confirm", "cancel", "menu", "run", "grab"}) {
    if (act.pressed(name)) {
      const input::ActionDef* def = gameInput_->map().find(name);
      hud_.set("LastAction", "text", "押された操作: " + (def ? def->labelJa : std::string(name)) +
                                         (act.lastDevice() == input::ActionState::Device::Pad
                                              ? "（" + std::string(input::padTypeName(act.lastPadType())) + "）"
                                              : "（キーボード）"));
    }
  }
  scene::billboardAnimationSystem(reg_, camera_.yawDeg, dt);
  game.target = scene::smoothFollow(game.target, t.position - glm::vec3{0.0f, hop, 0.0f}, settings_.followSharpness, dt);
}

ecs::Entity Editor::spawnForTest(const scene::ObjectData& o) { return scene::spawnObject(reg_, assets_, o); }

void Editor::updateCarry(bool grabPressed) {
  const ecs::Entity player = scene::findPlayer(reg_);
  const glm::vec3 feet = reg_.get<scene::Transform>(player).position;
  if (!reg_.valid(carried_)) carried_ = ecs::kNullEntity;
  const glm::vec2 cell = scene::cellInFront(feet, facing_);
  if (grabPressed) {
    if (carried_ == ecs::kNullEntity) {
      if (auto block = scene::findCarryable(reg_, feet, facing_)) {
        carried_ = *block;
        reg_.emplace<scene::Carried>(carried_);
      } else {
        hud_.set("LastAction", "text", "前に持ち上げられるブロックがありません");
      }
    } else if (auto spot = scene::placeOnCell(reg_, carried_, cell, feet)) {
      reg_.get<scene::Transform>(carried_).position = *spot;  // snaps to the cell and stays there
      reg_.remove<scene::Carried>(carried_);
      carried_ = ecs::kNullEntity;
    } else {
      hud_.set("LastAction", "text", "そこには置けません（立っている場所か、高すぎる）");
    }
  }
  carryGhost_.reset();
  if (carried_ == ecs::kNullEntity) return;
  // the block rides above the player's head; a see-through copy shows where it will go
  reg_.get<scene::Transform>(carried_).position = feet + glm::vec3{0.0f, 2.0f, 0.0f};
  if (auto spot = scene::placeOnCell(reg_, carried_, cell, feet)) {
    const scene::SceneObject& o = reg_.get<scene::SceneObject>(carried_);
    scene::ObjectData g = scene::makeDefaultObject(o.kind, *spot);
    g.yawDeg = o.yawDeg;
    g.scale = o.scale;
    g.color = o.color;
    carryGhost_ = g;
  }
}

void Editor::updateEdit(float dt) {
  platform::Input& in = window_.input();
  const ImGuiIO& io = ImGui::GetIO();
  const bool keys = !io.WantTextInput && !sandbox_modules::keyboardTaken();
  const bool mouseFree = !io.WantCaptureMouse;
  const bool ctrl = in.down(Key::LeftCtrl);
  const bool shift = in.down(Key::LeftShift);

  // camera, like Godot's 3D editor (view_nav.cpp):
  //   middle drag: turn around the focus point / Shift + middle drag: slide / Ctrl + middle drag or wheel: zoom
  //   right mouse held: look around, WASD flies, Q/E down/up, Shift faster, wheel sets the speed
  //   F: focus the selection / numpad-like keys are on the corner axes (click a ball)
  const glm::vec2 mouse{in.mouseX(), in.mouseY()};
  const bool alt = in.down(Key::LeftAlt);
  if (keys && ctrl && in.pressed(Key::F1)) setView2D(true);
  if (keys && ctrl && in.pressed(Key::F2)) setView2D(false);
  if (!view2D_) updateGodotNavigation(dt, keys, mouseFree);

  // shortcuts
  if (keys) {
    const auto palette = paletteKinds();
    const Key numberKeys[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4, Key::Num5,
                              Key::Num6, Key::Num7, Key::Num8, Key::Num9};
    for (std::size_t i = 0; i < palette.size() && i < 9; ++i)
      if (in.pressed(numberKeys[i])) setPlaceKind(palette[i]);
    if (in.pressed(Key::Escape)) {
      if (tool_ == Tool::Place) tool_ = Tool::Select;
      else selected_ = ecs::kNullEntity;
    }
    if (ctrl && in.pressed(Key::Z)) {
      if (shift) { if (history_.canRedo()) applyUndoState(history_.redo()); }
      else if (history_.canUndo()) applyUndoState(history_.undo());
    }
    if (ctrl && in.pressed(Key::Y) && history_.canRedo()) applyUndoState(history_.redo());
    if (ctrl && in.pressed(Key::D)) duplicateSelected();
    if (in.pressed(Key::Delete)) deleteSelected();
    if (!flying_ && !ctrl) {
      // Q W E R: handles (select only / move / rotate / scale), like Unreal. In the place tool R turns the piece.
      if (tool_ == Tool::Place) {
        if (in.pressed(Key::R)) placeYawDeg_ = wrapDegrees(placeYawDeg_ + (shift ? -45.0f : 45.0f));
      } else {
        if (in.pressed(Key::Q)) gizmo_ = GizmoMode::Select;
        if (in.pressed(Key::W)) gizmo_ = GizmoMode::Move;
        if (in.pressed(Key::E)) gizmo_ = GizmoMode::Rotate;
        if (in.pressed(Key::R)) gizmo_ = GizmoMode::Scale;
      }
    }
    if (in.pressed(Key::F) && !flying_ && !view2D_) focusSelection();
  }
  if (!reg_.valid(selected_)) selected_ = ecs::kNullEntity;
  if (view2D_) {
    ghost_.reset();
    updateView2D(keys, mouseFree);
    return;
  }

  const glm::vec2 size{in.windowWidth(), in.windowHeight()};
  const float aspect = size.y > 0.0f ? size.x / size.y : 1.0f;
  const scene::Ray ray = scene::rayFromScreen(camera_, aspect, scene::pixelToNdc(mouse, size));
  const float grid = settings_.gridSnap ? settings_.gridSize : 0.0f;

  if (tool_ == Tool::Place) {
    ghost_.reset();
    if (mouseFree) {
      if (auto hit = scene::intersectGround(ray, 0.0f)) {
        glm::vec3 p{scene::snapToGrid(hit->x, grid), 0.0f, scene::snapToGrid(hit->z, grid)};
        p.x = std::clamp(p.x, -scene::kWorldHalfExtent, scene::kWorldHalfExtent);
        p.z = std::clamp(p.z, -scene::kWorldHalfExtent, scene::kWorldHalfExtent);
        p.y = scene::surfaceHeightAt(reg_, {p.x, p.z});  // stack on top of blocks
        scene::ObjectData g = scene::makeDefaultObject(placeKind_, p);
        g.yawDeg = placeYawDeg_;
        ghost_ = g;
        if (in.mousePressed(MouseButton::Left)) {
          selected_ = scene::spawnObject(reg_, assets_, g);
          commitEdit();
        }
      }
    }
    return;
  }
  ghost_.reset();

  // select tool: click to pick, drag to move along the ground (not when the click is on a handle)
  if (mouseFree && !alt && !gizmoHot_ && in.mousePressed(MouseButton::Left)) {
    if (const nodes::NodeId marker = pickNodeMarker(mouse)) {  // a group / marker diamond: select, no drag
      selectNode(marker);
      return;
    }
    const auto pick = scene::pickObject(reg_, ray, camera_.yawDeg);
    selected_ = pick ? pick->entity : ecs::kNullEntity;
    syncSelection();
    if (pick) {
      const glm::vec3 pos = reg_.get<scene::Transform>(selected_).position;
      dragPlaneY_ = pos.y;
      if (auto hit = scene::intersectGround(ray, dragPlaneY_)) {
        dragging_ = true;
        dragMoved_ = false;
        dragOffset_ = glm::vec2{pos.x, pos.z} - glm::vec2{hit->x, hit->z};
      }
    }
  }
  if (dragging_ && in.mouseDown(MouseButton::Left) && reg_.valid(selected_)) {
    if (auto hit = scene::intersectGround(ray, dragPlaneY_)) {
      glm::vec2 xz = glm::vec2{hit->x, hit->z} + dragOffset_;
      xz = {scene::snapToGrid(xz.x, grid), scene::snapToGrid(xz.y, grid)};
      xz = glm::clamp(xz, glm::vec2{-scene::kWorldHalfExtent}, glm::vec2{scene::kWorldHalfExtent});
      glm::vec3& pos = reg_.get<scene::Transform>(selected_).position;
      if (xz != glm::vec2{pos.x, pos.z}) {
        // lights stay at their height; everything else stands on what is under it
        const bool keepHeight = scene::prefabInfo(reg_.get<scene::SceneObject>(selected_).kind).shape == scene::PrefabShape::Light;
        pos = {xz.x, keepHeight ? pos.y : scene::surfaceHeightAt(reg_, xz, selected_), xz.y};
        dragMoved_ = true;
      }
    }
  }
  if (dragging_ && !in.mouseDown(MouseButton::Left)) {
    if (dragMoved_) commitEdit();
    dragging_ = false;
  }
}

// ---------------------------------------------------------------- render

void Editor::render() {
  const int fbw = window_.framebufferWidth();
  const int fbh = window_.framebufferHeight();
  if (fbw <= 0 || fbh <= 0) return;
  const float aspect = static_cast<float>(fbw) / static_cast<float>(fbh);
  if (mode_ == Mode::Edit && view2D_) {  // the 2D view: no 3D picture, a dark canvas like Godot
    renderer_.beginFrame(fbw, fbh, glm::vec4{0.102f, 0.102f, 0.102f, 1.0f});
    renderCanvas(fbw, fbh);
    renderer_.endFrame();
    return;
  }
  if (mode_ == Mode::Play && is2DScene()) {  // a 2D game: only the canvas (2D nodes and UI), no 3D world behind it
    renderer_.beginFrame(fbw, fbh, glm::vec4{0.13f, 0.15f, 0.19f, 1.0f});
    renderCanvas(fbw, fbh);
    renderer_.endFrame();
    return;
  }
  renderer_.beginFrame(fbw, fbh, glm::vec4{0.66f, 0.80f, 0.92f, 1.0f});
  renderer_.setViewProjection(camera_.projection(aspect) * camera_.view());
  // post process volumes: what applies where the camera looks (the player, or the edit focus)
  const glm::vec3 eye = camera_.position();
  render::PostProcessSettings post = postPreview_ ? scene::evaluatePostVolumes(reg_, camera_.target) : render::PostProcessSettings{};
  if (post.autoFocus) post.focusDistance = glm::distance(eye, camera_.target);
  renderer_.setPostProcess(post, eye);
  renderer_.setLights(scene::collectLights(reg_, camera_.target));
  const ecs::Entity highlight = mode_ == Mode::Edit ? selected_ : ecs::kNullEntity;
  scene::renderSceneSystem(reg_, renderer_, camera_, assets_.meshes);
  scene::renderShapesSystem(reg_, renderer_, assets_, highlight, time_);
  if (mode_ == Mode::Edit) {
    scene::renderSelectionRing(reg_, renderer_, assets_, selected_);
    if (show_.volumes) scene::renderVolumes(reg_, renderer_, assets_, highlight, time_);
    if (show_.lights) scene::renderLightMarkers(reg_, renderer_, assets_, highlight, time_);
    if (ghost_) scene::renderGhost(renderer_, assets_, camera_.yawDeg, *ghost_);
  }
  if (mode_ == Mode::Play && carryGhost_) scene::renderGhost(renderer_, assets_, camera_.yawDeg, *carryGhost_);
  sandbox_modules::particlesDraw3D(tree_);
  if (mode_ == Mode::Play) {
    renderCanvas(fbw, fbh);  // 2D nodes and game UI of the scene tree
    hud_.layout(glm::vec2{static_cast<float>(fbw), static_cast<float>(fbh)}, uiCatalog_, &uiFont_);
    uiRenderer_->draw({&hud_}, uiCatalog_, uiFont_);
  }
  renderer_.endFrame();
  // the picture for Fast Scene: the 3D view only (the panels are drawn after this)
  if (thumbnailWanted_ && mode_ == Mode::Edit && !gameMode_) captureThumbnail();
}

// ---------------------------------------------------------------- UI

ImVec2 Editor::canvasToWindow(glm::vec2 canvas) const {
  if (mode_ == Mode::Edit) return ImVec2{pan2D_.x + canvas.x * zoom2D_, pan2D_.y + canvas.y * zoom2D_};
  // play: the canvas is fitted to the window and seen through the 2D camera (see renderCanvas)
  const glm::vec2 fb{static_cast<float>(window_.framebufferWidth()), static_cast<float>(window_.framebufferHeight())};
  const float dpi = fb.x / std::max(1.0f, static_cast<float>(window_.input().windowWidth()));
  glm::vec2 viewport;
  const glm::mat3 fit = nodes::CanvasItems::fitToWindow(fb, &viewport);
  const glm::vec2 px = nodes::apply2D(fit * sandbox_modules::camera2D(tree_, viewport), canvas) / dpi;
  return ImVec2{px.x, px.y};
}

void Editor::drawCollisionDebug() {
  const nodes::NodeId selected = mode_ == Mode::Edit ? selNode_ : nodes::kNoNode;
  if (!show_.collision && selected == nodes::kNoNode) return;
  const bool in2D = mode_ == Mode::Edit ? view2D_ : is2DScene();
  if (mode_ == Mode::Edit) sandbox_modules::collisionSync(tree_);  // in play the bodies are kept fresh every frame
  drawDebugLines(sandbox_modules::collisionLines(in2D, show_.collision, selected), in2D);
}

// ---------------------------------------------------------------- cameras of the scene and cutscenes

void Editor::releaseSceneCamera() {
  if (!ownCamera_) return;
  camera_ = *ownCamera_;
  ownCamera_.reset();
}

void Editor::applySceneCamera() {
  std::optional<sandbox_modules::ViewPose> pose;
  const bool play = mode_ == Mode::Play;
  // (the 2D view and 2D games have no 3D camera to take over; 2D camera cuts go through camera2D())
  if (play ? !is2DScene() : !view2D_) pose = sandbox_modules::sequencerCamera(tree_, viewPoseOf(ownCamera()), play);
  if (!pose) {
    releaseSceneCamera();
    return;
  }
  if (!ownCamera_) ownCamera_ = camera_;
  camera_ = cameraFromPose(*pose, *ownCamera_);
}

sandbox_modules::EditorHost Editor::moduleHost(bool ja) {
  sandbox_modules::EditorHost h;
  h.tree = &tree_;
  h.selected = selNode_;
  h.ja = ja;
  h.view2D = view2D_;
  h.view = viewPoseOf(ownCamera());
  h.select = [this](nodes::NodeId id) { selectNode(id); };
  h.commit = [this] {
    world_.push(reg_, assets_, tree_);
    commitEdit();
  };
  h.status = [this](const std::string& text) { setStatus(text); };
  h.setView = [this](const sandbox_modules::ViewPose& v) {
    releaseSceneCamera();
    setView2D(false);
    camera_ = cameraFromPose(v, camera_);
    viewTurn_.t = 1.0f;  // (not in the middle of turning to an axis view)
    beforeAxes_.reset();
    orthoFromAxes_ = false;
  };
  h.focusPanel = [this](const char* id) {
    if (std::strcmp(id, sandbox_modules::kSequencerWindowId) == 0) showSequencer_ = true;
    focusPanel(id);
  };
  return h;
}

void Editor::nodePathChanged(const std::string& before, const nodes::Node& node) {
  const std::string after = node.path();
  if (before != after && sandbox_modules::nodePathChanged(tree_, before, after))
    setStatus("シーケンスのトラックを、新しい名前（" + after + "）に付け替えました");
}

void Editor::drawSequencerOverlays(bool ja) {
  const ImVec4 view = gameViewRect();
  // the fade of a cutscene: black over the game (in play), or over the view for the moment the timeline shows
  const float fade = sandbox_modules::sequencerFade(tree_, mode_ == Mode::Play);
  if (fade > 0.002f)
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2{view.x, view.y}, ImVec2{view.x + view.z, view.y + view.w},
                                                  IM_COL32(0, 0, 0, static_cast<int>(std::clamp(fade, 0.0f, 1.0f) * 255.0f)));
  if (mode_ != Mode::Edit) return;
  // cameras as outlines of what they see (not while the view is one of them)
  if (!view2D_ && show_.markers && view.w > 1.0f) drawDebugLines(sandbox_modules::sequencerLines(tree_, selNode_, view.z / view.w), false);
  // a note while the view shows a moment of a sequence, or a camera's picture: this is not what is saved
  const std::string shown = sandbox_modules::sequencerShownText(tree_);
  if (shown.empty()) return;
  const ui::Palette& p = ui::palette();
  ImGui::SetNextWindowPos(ImVec2{view.x + view.z * 0.5f, view.y + 44.0f}, ImGuiCond_Always, ImVec2{0.5f, 0.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{8.0f, 4.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{8.0f, 2.0f});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::withAlpha(p.background, 0.9f));
  ImGui::PushStyleColor(ImGuiCol_Border, ui::withAlpha(p.accentRed, 0.8f));
  if (ImGui::Begin("###sequenceshown", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove)) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.accentRed, "%s", shown.c_str());
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "置いた状態に戻す", "Back to as placed"))) {
      if (sandbox_modules::sequencerEndPreview(tree_)) world_.push(reg_, assets_, tree_);
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "保存されるのは、いつも置いたときの状態です（いま見えている瞬間ではありません）", "What is saved is always the scene as placed"));
  }
  ImGui::End();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(2);
}

void Editor::drawDebugLines(const std::vector<sandbox_modules::DebugLine>& lines, bool in2D) {
  if (lines.empty()) return;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const ImVec4 view = gameViewRect();
  dl->PushClipRect(ImVec2{view.x, view.y}, ImVec2{view.x + view.z, view.y + view.w}, true);
  for (const sandbox_modules::DebugLine& l : lines) {
    ImVec2 a, b;
    if (in2D) {
      a = canvasToWindow(glm::vec2(l.a));
      b = canvasToWindow(glm::vec2(l.b));
    } else {
      bool frontA = false, frontB = false;
      const glm::vec2 pa = projectToScreen(l.a, &frontA), pb = projectToScreen(l.b, &frontB);
      if (!frontA || !frontB) continue;
      a = ImVec2{pa.x, pa.y};
      b = ImVec2{pb.x, pb.y};
    }
    dl->AddLine(a, b, ImGui::ColorConvertFloat4ToU32(ImVec4{l.color.r, l.color.g, l.color.b, l.color.a}), 1.5f);
  }
  dl->PopClipRect();
}

void Editor::drawUi() {
  if (gameMode_) return;  // a packaged game: only the game's own UI (drawn in render)
  const bool ja = imgui_.hasJapaneseFont();
  beginGizmoFrame();
  drawSequencerOverlays(ja);  // (the fade goes under the editor's own marks)
  drawCollisionDebug();
  if (mode_ == Mode::Edit && !view2D_ && show_.markers) drawNodeMarkers();
  if (!view2D_) drawSelectedGizmo();
  // The frame (menu bar, toolbar, status bar) and the docked panels show while editing. In play
  // the whole window is the game, with only the small bar at the bottom left.
  const bool docked = showPanels_ && mode_ == Mode::Edit;
  if (mode_ == Mode::Edit) drawMenuBar(ja);  // stays when the panels are hidden (F1), to get them back
  if (docked) {
    drawMainToolbar(ja);
    drawBottomBar(ja);
    if (!dockBuilt_) buildDefaultDocking();
    ImGui::DockSpaceOverViewport(ImHashStr(kDockSpaceName), ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
  }
  if (showPanels_) {
    if (focusDelay_ > 0) --focusDelay_;  // the tabs need a frame after the layout is made
    auto focus = [&](const char* id) {  // focusPanel(): bring that tab to the front
      if (focusPanel_ && focusDelay_ == 0 && std::strcmp(focusPanel_, id) == 0 && mode_ == Mode::Edit) {
        ImGui::SetNextWindowFocus();
        focusPanel_ = nullptr;
        // the timeline is asked for: give it room for a few tracks
        if (std::strcmp(id, sandbox_modules::kSequencerWindowId) == 0) growDockAreaOf(id, 12.0f * ImGui::GetFrameHeight());
      }
    };
    focus("###tools");
    drawToolPanel(ja);
    if (mode_ == Mode::Edit) {
      focus("###outliner");
      if (showOutliner_) drawSceneDock(ja);
      focus(FastScenePanel::kWindowId);
      if (showFast_) fast_->draw(ja, &showFast_);
      focus("###details");
      if (showDetails_) drawNodeInspector(ja);
      focus("###content");
      if (showContent_) drawContentBrowser(ja);
      focus(FileSystemPanel::kWindowId);
      if (showFiles_) files_->draw(ja, &showFiles_);
      focus(Console::kWindowId);
      if (showConsole_) console_->draw(ja, &showConsole_);
      if (sandbox_modules::hasSequencer()) {  // the timeline of cutscenes: a tab after the content browser and the console
        focus(sandbox_modules::kSequencerWindowId);
        if (showSequencer_) {
          sandbox_modules::EditorHost host = moduleHost(ja);
          sandbox_modules::sequencerPanel(host, &showSequencer_);
        }
      }
      focus("###statetree");
      if (showStateTree_) drawStateTreePanel(ja);
    }
  }
  if (mode_ == Mode::Play) drawStateTreePanel(ja);  // the running tree over the game
  if (!docked) drawStatusBar(ja);  // while editing with panels, messages are in the status bar at the bottom
  if (mode_ == Mode::Edit) drawNewCodeNotice(ja);
  drawFilePopups(ja);
  if (mode_ == Mode::Edit) drawAddNodePopup(ja);
  if (showCode_) code_.draw(&showCode_, ja, imgui_.codeFont());
  if (showInput_) gameInput_->drawSettings(&showInput_, ja);
  if (showCollisionSettings_ && mode_ == Mode::Edit) sandbox_modules::collisionSettingsWindow(&showCollisionSettings_, ja, toUtf8(project_.dir));
  // the material editor: a window of its own, brought up by a material file, the inspector, or the menu
  if (sandbox_modules::materialEditorWanted()) {
    showMaterial_ = true;
    materialFocus_ = 2;
  }
  if (showMaterial_ && mode_ == Mode::Edit && sandbox_modules::hasMaterials()) {
    if (materialFocus_ > 0 && --materialFocus_ == 0) ImGui::SetNextWindowFocus();
    sandbox_modules::EditorHost host = moduleHost(ja);
    sandbox_modules::materialEditor(host, &showMaterial_);
  }
  package_->draw(ja);  // the packaging window (File > Package ...)
  drawViewportToolbar(ja);
  if (mode_ == Mode::Edit && !view2D_ && show_.axes) {
    // corner axes, bottom right above the status bar
    // bottom right of the game view (left of the right-hand tabs, above the bottom tabs)
    const ImVec4 view = gameViewRect();
    const float r = 46.0f;
    const glm::vec2 center{view.x + view.z - r - 30.0f, view.y + view.w - r - 50.0f};
    bool middle = false;
    const auto v = drawViewAxes(camera_.view(), center, r, ja, &middle);
    if (middle) restoreViewBeforeAxes();
    if (v) {
      for (int a = 0; a < 3; ++a) {
        for (bool pos : {true, false}) {
          const AxisView c = axisView(a, pos);
          if (c.yawDeg == v->yawDeg && c.pitchDeg == v->pitchDeg) lookFromAxis(a, pos);
        }
      }
    }
  }
}

// The editor's layout, made again every time the editor opens (older saved layouts in imgui.ini
// are not used for these panels). The whole window is one dock area like Unreal's editor.
//   Godot-like (the default): left シーン | 配置 over FileSystem | Fast Scene, right インスペクター
//   Unreal-like             : left 配置, right シーン | Fast Scene over インスペクター
//   bottom (both)           : コンテンツ | コンソール | シーケンサー | ステートツリー (tabs)
//   the rest                : the game view (nothing covers it, no gaps between panels)
// Tabs can still be dragged elsewhere while the editor is open.
void Editor::buildDefaultDocking() {
  dockBuilt_ = true;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const ImGuiID root = ImHashStr(kDockSpaceName);
  // The area between the bars. On the very first frame the bars have not reported their size yet
  // (the work area is still the whole window), so their heights are taken off here.
  ImVec2 pos = vp->WorkPos, size = vp->WorkSize;
  if (size.y >= vp->Size.y - 1.0f) {
    const float frame = ImGui::GetFrameHeight();
    const float top = frame + (frame + 12.0f), bottom = frame + 8.0f;  // menu bar + main toolbar, status bar
    pos.y += top;
    size.y = std::max(100.0f, size.y - top - bottom);
  }
  ImGui::DockBuilderRemoveNode(root);
  ImGui::DockBuilderAddNode(root, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodePos(root, pos);
  ImGui::DockBuilderSetNodeSize(root, size);
  ImGuiID view = root;
  if (layout_ == Layout::Unreal) {
    // Unreal-like: the place panel on the left, outliner over details on the right, the content drawer at the bottom
    const ImGuiID right = ImGui::DockBuilderSplitNode(view, ImGuiDir_Right, std::clamp(kRightColumn / size.x, 0.15f, 0.45f), nullptr, &view);
    const ImGuiID left = ImGui::DockBuilderSplitNode(view, ImGuiDir_Left, std::clamp(240.0f / size.x, 0.10f, 0.35f), nullptr, &view);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(view, ImGuiDir_Down, std::clamp(kContentHeight / size.y, 0.15f, 0.5f), nullptr, &view);
    ImGuiID rightTop = right;
    const ImGuiID rightBottom = ImGui::DockBuilderSplitNode(rightTop, ImGuiDir_Down, 0.58f, nullptr, &rightTop);
    for (const char* w : {"###outliner", FastScenePanel::kWindowId}) ImGui::DockBuilderDockWindow(w, rightTop);
    ImGui::DockBuilderDockWindow("###details", rightBottom);
    ImGui::DockBuilderDockWindow("###tools", left);
    for (const char* w : {"###content", Console::kWindowId, FileSystemPanel::kWindowId, sandbox_modules::kSequencerWindowId, "###statetree"})
      ImGui::DockBuilderDockWindow(w, bottom);
    if (ImGuiDockNode* rt = ImGui::DockBuilderGetNode(rightTop)) rt->SelectedTabId = ImHashStr("###outliner");
  } else {
    // Godot-like: scene tree on the left (files below it), inspector on the right, the rest at the bottom
    const ImGuiID left = ImGui::DockBuilderSplitNode(view, ImGuiDir_Left, std::clamp(kLeftColumn / size.x, 0.12f, 0.4f), nullptr, &view);
    const ImGuiID right = ImGui::DockBuilderSplitNode(view, ImGuiDir_Right, std::clamp(kRightColumn / size.x, 0.15f, 0.45f), nullptr, &view);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(view, ImGuiDir_Down, std::clamp(kContentHeight / size.y, 0.15f, 0.5f), nullptr, &view);
    ImGuiID leftTop = left;
    const ImGuiID leftBottom = ImGui::DockBuilderSplitNode(leftTop, ImGuiDir_Down, 0.42f, nullptr, &leftTop);
    for (const char* w : {"###outliner", "###tools"}) ImGui::DockBuilderDockWindow(w, leftTop);
    for (const char* w : {FileSystemPanel::kWindowId, FastScenePanel::kWindowId}) ImGui::DockBuilderDockWindow(w, leftBottom);
    ImGui::DockBuilderDockWindow("###details", right);
    if (ImGuiDockNode* lt = ImGui::DockBuilderGetNode(leftTop)) lt->SelectedTabId = ImHashStr("###outliner");  // scene tree in front
    for (const char* w : {"###content", Console::kWindowId, sandbox_modules::kSequencerWindowId, "###statetree"})
      ImGui::DockBuilderDockWindow(w, bottom);
  }
  ImGui::DockBuilderFinish(root);
  if (!focusPanel_) focusPanel_ = "###outliner";  // the scene tree in front at start
  focusDelay_ = 3;
}

ImVec4 Editor::gameViewRect() const {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  if (showPanels_ && mode_ == Mode::Edit) {
    if (const ImGuiDockNode* c = ImGui::DockBuilderGetCentralNode(ImHashStr(kDockSpaceName)))
      return ImVec4{c->Pos.x, c->Pos.y, c->Size.x, c->Size.y};
  }
  return ImVec4{vp->WorkPos.x, vp->WorkPos.y, vp->WorkSize.x, vp->WorkSize.y};
}

// Handles on the selected node (any 3D node: objects, groups, markers). They work on the node's
// world transform; the object in the world follows through NodeWorld::push.
void Editor::drawSelectedGizmo() {
  gizmoHot_ = false;
  nodes::Node* n = tree_.find(selNode_);
  const bool show = mode_ == Mode::Edit && tool_ == Tool::Select && !flying_ && !dragging_ && n &&
                    n->family() == nodes::Family::Spatial3D && n->parent();
  if (!show) {
    gizmoWasUsing_ = false;
    return;
  }
  const int w = window_.framebufferWidth(), h = window_.framebufferHeight();
  if (w <= 0 || h <= 0) return;
  const nodes::Decomposed3D d = nodes::decompose3D(nodes::globalTransform3D(*n));
  glm::vec3 pos = d.position, scale = d.scale;
  float yaw = d.rotationDeg.y;
  const float grid = settings_.gridSnap ? settings_.gridSize : 0.0f;
  const GizmoResult r = drawGizmo(gizmo_, camera_.view(), camera_.projection(static_cast<float>(w) / static_cast<float>(h)),
                                  camera_.orthographic, pos, yaw, scale, grid);
  if (r.changed) {
    nodes::setGlobalTransform3D(*n, nodes::compose3D(pos, {d.rotationDeg.x, wrapDegrees(yaw), d.rotationDeg.z}, scale));
    world_.push(reg_, assets_, tree_);
  }
  gizmoHot_ = r.hovered || r.using_;
  if (gizmoWasUsing_ && !r.using_) commitEdit();  // one undo step per drag
  gizmoWasUsing_ = r.using_;
}

void Editor::drawToolPanel(bool ja) {
  if (mode_ == Mode::Play) {
    // While playing, the game's own UI owns the top of the screen: keep the editor small, bottom left.
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2{vp->WorkPos.x + 10, vp->WorkPos.y + vp->WorkSize.y - 40}, ImGuiCond_Always, ImVec2{0, 1});
    ImGui::Begin("##playbar", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::Button(T(ja, "編集に戻る (Tab)", "Back to edit (Tab)"))) setMode(Mode::Edit);
    ImGui::SameLine();
    if (ImGui::Button(hud_.visible ? T(ja, "ゲーム UI を隠す (F3)", "Hide game UI (F3)")
                                   : T(ja, "ゲーム UI を出す (F3)", "Show game UI (F3)")))
      hud_.visible = !hud_.visible;
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "操作の割り当て", "Input map"))) showInput_ = !showInput_;
    ImGui::SameLine();
    ImGui::TextDisabled("%s", gameInput_->status().c_str());
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "UI を読み直す", "Reload UI"))) {
      if (reloadHud()) setStatus("game/ui/hud.ui.json を読み直しました");
    }
    ImGui::End();
    return;
  }
  // While editing: the place panel (what used to be buttons here is now in the menu bar and the toolbars).
  if (showTools_) drawPlacePanel(ja);
}

ecs::Entity Editor::addHd2dVolume() {
  scene::ObjectData o = scene::makeDefaultObject(PrefabKind::PostVolume,
                                                 glm::vec3{std::round(camera_.target.x) + 2.0f, 0.0f, std::round(camera_.target.z) + 2.0f});
  o.volume.unbound = true;  // the whole scene; untick in the panel to limit it to the box
  o.volume.settings = render::hd2dPreset();
  selected_ = scene::spawnObject(reg_, assets_, o);
  commitEdit();
  setStatus("HD-2D 風の箱を置きました。右の「選んだ物」で数値を変えられます");
  return selected_;
}

void Editor::drawLightInspector(bool ja, scene::Light& l, bool& done) {
  using scene::LightType;
  ImGui::Spacing();
  ImGui::SeparatorText(T(ja, "ライト", "Light"));
  ImGui::ColorEdit3(T(ja, "光の色", "Light color"), glm::value_ptr(l.color));
  done |= ImGui::IsItemDeactivatedAfterEdit();
  ImGui::SliderFloat(T(ja, "強さ", "Intensity"), &l.intensity, 0.0f, 8.0f, "%.2f");
  done |= ImGui::IsItemDeactivatedAfterEdit();
  if (l.type == LightType::Point || l.type == LightType::Spot) {
    ImGui::SliderFloat(T(ja, "届く距離", "Range"), &l.range, 0.5f, 40.0f, "%.1f m");
    done |= ImGui::IsItemDeactivatedAfterEdit();
  }
  if (l.type == LightType::Directional || l.type == LightType::Spot) {
    ImGui::SliderFloat(T(ja, "下向きの角度", "Pitch"), &l.pitchDeg, -90.0f, 0.0f, "%.0f deg");
    done |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::TextDisabled("%s", T(ja, "横の向きは上の「向き」で変えます", "Turn it with Yaw above"));
  }
  if (l.type == LightType::Spot) {
    ImGui::SliderFloat(T(ja, "明るい芯の角度", "Inner angle"), &l.innerDeg, 1.0f, 80.0f, "%.0f deg");
    done |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SliderFloat(T(ja, "光の広がり", "Outer angle"), &l.outerDeg, 1.0f, 85.0f, "%.0f deg");
    done |= ImGui::IsItemDeactivatedAfterEdit();
  }
  if (l.type == LightType::Sky) {
    ImGui::ColorEdit3(T(ja, "地面からの照り返し", "Ground color"), glm::value_ptr(l.groundColor));
    done |= ImGui::IsItemDeactivatedAfterEdit();
  }
  const char* note = l.type == LightType::Directional ? T(ja, "置くと、いつもの太陽の代わりになります", "Replaces the built-in sun")
                   : l.type == LightType::Sky         ? T(ja, "置くと、いつもの空の明るさの代わりになります", "Replaces the built-in sky light")
                                                      : T(ja, "近くの 16 個までが効きます", "Up to 16 nearby lights are used");
  ImGui::TextDisabled("%s", note);
}

void Editor::drawVolumeInspector(bool ja, scene::PostVolume& v, bool& done) {
  render::PostProcessSettings& s = v.settings;
  ImGui::PushItemWidth(-190);
  auto slider = [&](const char* jaLabel, const char* en, float* value, float lo, float hi, const char* fmt = "%.2f") {
    ImGui::SliderFloat(T(ja, jaLabel, en), value, lo, hi, fmt);
    done |= ImGui::IsItemDeactivatedAfterEdit();
  };
  auto color = [&](const char* jaLabel, const char* en, glm::vec3* value) {
    ImGui::ColorEdit3(T(ja, jaLabel, en), glm::value_ptr(*value), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    done |= ImGui::IsItemDeactivatedAfterEdit();
  };
  ImGui::Spacing();
  ImGui::SeparatorText(T(ja, "見た目の箱（ポストプロセス）", "Post process volume"));
  if (ImGui::Button(T(ja, "HD-2D 風にする", "HD-2D look"))) {
    s = render::hd2dPreset();
    done = true;
  }
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "何もしない値に戻す", "Reset"))) {
    s = render::PostProcessSettings{};
    done = true;
  }
  if (ImGui::Checkbox(T(ja, "シーン全体に効かせる", "Infinite extent (unbound)"), &v.unbound)) done = true;
  ImGui::BeginDisabled(v.unbound);
  slider("境目のなじみ (m)", "Blend distance", &v.blendDistance, 0.0f, 10.0f, "%.1f m");
  ImGui::EndDisabled();
  ImGui::InputInt(T(ja, "優先度（大きいほど上）", "Priority"), &v.priority);
  done |= ImGui::IsItemDeactivatedAfterEdit();
  ImGui::TextDisabled("%s", T(ja, "カメラが見ている所（プレイヤー）が箱の中にあると効きます", "Applies where the camera looks (the player)"));

  if (ui::collapsingHeader(T(ja, "ライト", "Light"), ImGuiTreeNodeFlags_DefaultOpen)) {
    color("日の光の色", "Sun color", &s.sunColor);
    slider("日の光の強さ", "Sun intensity", &s.sunIntensity, 0.0f, 3.0f);
    color("まわりの光の色", "Ambient color", &s.ambientColor);
    slider("まわりの光の強さ", "Ambient intensity", &s.ambientIntensity, 0.0f, 3.0f);
  }
  if (ui::collapsingHeader(T(ja, "色味", "Color grading"), ImGuiTreeNodeFlags_DefaultOpen)) {
    slider("明るさ（段）", "Exposure", &s.exposure, -3.0f, 3.0f);
    slider("コントラスト", "Contrast", &s.contrast, 0.5f, 2.0f);
    slider("鮮やかさ", "Saturation", &s.saturation, 0.0f, 2.0f);
    slider("色温度（青←→橙）", "Temperature", &s.temperature, -1.0f, 1.0f);
    color("色フィルター", "Color filter", &s.colorFilter);
  }
  if (ui::collapsingHeader(T(ja, "ブルーム（光のにじみ）", "Bloom"), ImGuiTreeNodeFlags_DefaultOpen)) {
    slider("強さ", "Intensity", &s.bloomIntensity, 0.0f, 3.0f);
    slider("光り始める明るさ", "Threshold", &s.bloomThreshold, 0.0f, 1.0f);
    slider("広がり", "Radius", &s.bloomRadius, 0.1f, 4.0f);
  }
  if (ui::collapsingHeader(T(ja, "被写界深度（ぼかし）", "Depth of field"), ImGuiTreeNodeFlags_DefaultOpen)) {
    slider("ぼかしの強さ", "Amount", &s.dofAmount, 0.0f, 1.0f);
    if (ImGui::Checkbox(T(ja, "ピントをプレイヤーに合わせる", "Focus on the player"), &s.autoFocus)) done = true;
    ImGui::BeginDisabled(s.autoFocus);
    slider("ピントの距離", "Focus distance", &s.focusDistance, 0.5f, 60.0f, "%.1f m");
    ImGui::EndDisabled();
    slider("くっきり見える幅", "Focus range", &s.focusRange, 0.0f, 30.0f, "%.1f m");
    slider("上下のぼかし（ミニチュア風）", "Tilt shift", &s.tiltShift, 0.0f, 1.0f);
  }
  if (ui::collapsingHeader(T(ja, "周辺を暗く", "Vignette"), ImGuiTreeNodeFlags_DefaultOpen))
    slider("強さ", "Intensity", &s.vignette, 0.0f, 1.0f);
  if (ui::collapsingHeader(T(ja, "レンズ・フィルム", "Lens and film"), ImGuiTreeNodeFlags_DefaultOpen)) {
    const char* const curves[] = {T(ja, "なし", "None"), T(ja, "ACES（映画風）", "ACES (filmic)")};
    int curve = std::clamp(s.tonemapper, 0, 1);
    if (ImGui::Combo(T(ja, "トーンマッパー", "Tonemapper"), &curve, curves, 2)) {
      s.tonemapper = curve;
      done = true;
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "ACES: とても明るい所が白く飛ばずに、なだらかに収まります（光るマテリアルやブルームと相性がよい）",
                                "ACES: very bright parts roll off softly instead of being cut off"));
    slider("色収差（端の色ずれ）", "Chromatic aberration", &s.chromaticAberration, 0.0f, 1.0f);
    slider("フィルムグレイン（粒）", "Film grain", &s.filmGrain, 0.0f, 1.0f);
  }
  if (ui::collapsingHeader(T(ja, "すき間の陰（AO）", "Ambient occlusion"), ImGuiTreeNodeFlags_DefaultOpen)) {
    slider("陰の強さ", "AO intensity", &s.aoIntensity, 0.0f, 2.0f);
    slider("陰の広さ", "AO radius", &s.aoRadius, 0.1f, 2.0f, "%.2f m");
  }
  ImGui::PopItemWidth();
}

void Editor::drawContentBrowser(bool ja) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float left = 10.0f, right = kRightColumn + 20.0f;
  ImGui::SetNextWindowPos(ImVec2{vp->WorkPos.x + left, vp->WorkPos.y + vp->WorkSize.y - 34.0f}, ImGuiCond_FirstUseEver, ImVec2{0, 1});
  ImGui::SetNextWindowSize(ImVec2{std::max(300.0f, vp->WorkSize.x - left - right), kContentHeight}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(T(ja, "コンテンツ (Ctrl+Space)###content", "Content (Ctrl+Space)###content"), &showContent_,
                    ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  assetsAge_ += ImGui::GetIO().DeltaTime;
  if (assetsAge_ > 3.0f) {  // files may come and go outside the editor: read the folders again now and then
    assets_list_ = project::listAssets(project_);
    assetsAge_ = 0.0f;
  }
  const auto& folders = project::standardFolders();
  // folders on the left
  ImGui::BeginChild("##folders", ImVec2{150, 0}, ImGuiChildFlags_Borders);
  if (ImGui::Selectable(T(ja, "すべて", "All"), contentFolder_ < 0)) contentFolder_ = -1;
  for (std::size_t i = 0; i < folders.size(); ++i) {
    int count = 0;
    for (const auto& a : assets_list_) count += a.kind == folders[i].kind ? 1 : 0;
    const std::string text = std::string(ja ? folders[i].labelJa : folders[i].folder) + " (" + std::to_string(count) + ")";
    if (ImGui::Selectable(text.c_str(), contentFolder_ == static_cast<int>(i))) contentFolder_ = static_cast<int>(i);
  }
  ImGui::EndChild();
  ImGui::SameLine();
  // files on the right, as tiles
  ImGui::BeginChild("##files", ImVec2{0, 0});
  if (ImGui::SmallButton(T(ja, "フォルダを開く", "Open folder"))) {
    openWithSystem(contentFolder_ >= 0 ? project_.dir / folders[static_cast<std::size_t>(contentFolder_)].folder : project_.dir);
  }
  ImGui::SameLine();
  if (ImGui::SmallButton(T(ja, "読み直す", "Refresh"))) assetsAge_ = 1e9f;
  ImGui::SameLine();
  ImGui::SetNextItemWidth(180.0f);
  ImGui::InputTextWithHint("##contentsearch", T(ja, "名前で探す", "Search"), contentFilter_, sizeof(contentFilter_));
  ImGui::SameLine();
  ImGui::TextDisabled("%s", T(ja, "ダブルクリックで開く（シーンとマテリアルはこのエディターで、他はいつものアプリで）",
                              "Double-click: scenes and materials open here, other files in their usual app"));
  // what a file is, as Unreal's content browser shows it: a word and a colored line under the name
  struct KindLook {
    const char* ja;
    const char* en;
    ImVec4 color;
  };
  auto lookOf = [](project::AssetKind k) -> KindLook {
    using project::AssetKind;
    switch (k) {
      case AssetKind::Scene: return {"シーン", "Scene", ui::assetColor(ui::AssetColor::Scene)};
      case AssetKind::Material: return {"マテリアル", "Material", ui::assetColor(ui::AssetColor::Material)};
      case AssetKind::Image: return {"画像", "Texture", ui::assetColor(ui::AssetColor::Texture)};
      case AssetKind::Model: return {"モデル", "Mesh", ui::assetColor(ui::AssetColor::Mesh)};
      case AssetKind::Audio: return {"音", "Sound", ui::assetColor(ui::AssetColor::Audio)};
      case AssetKind::Ui: return {"UI", "UI", ui::assetColor(ui::AssetColor::Ui)};
      case AssetKind::Script: return {"スクリプト", "Script", ui::assetColor(ui::AssetColor::Script)};
      case AssetKind::Font: return {"フォント", "Font", ui::assetColor(ui::AssetColor::Font)};
      case AssetKind::Data: return {"データ", "Data", ui::assetColor(ui::AssetColor::Data)};
      case AssetKind::Other: break;
    }
    return {"ファイル", "File", ui::assetColor(ui::AssetColor::Other)};
  };
  auto lowered = [](std::string s) {
    for (char& c : s)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
  };
  const std::string search = lowered(contentFilter_);
  const float tileW = 150.0f, tileH = 58.0f;
  const int perRow = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / (tileW + 8.0f)));
  int shown = 0;
  for (const auto& a : assets_list_) {
    if (contentFolder_ >= 0 && a.kind != folders[static_cast<std::size_t>(contentFolder_)].kind) continue;
    const std::string name = toUtf8(a.relative.filename());
    if (name == ".gitkeep") continue;
    if (!search.empty() && lowered(name).find(search) == std::string::npos) continue;
    if (shown % perRow != 0) ImGui::SameLine();
    ++shown;
    ImGui::PushID(toUtf8(a.relative).c_str());
    const bool isScene = a.kind == project::AssetKind::Scene;
    const KindLook look = lookOf(a.kind);
    // the name without its endings ("gold.material.json" -> "gold"); the tooltip has the whole path
    const std::string title = name.substr(0, name.find('.') == 0 ? std::string::npos : name.find('.'));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Button("##tile", ImVec2{tileW, tileH});
    {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const float pad = 8.0f;
      dl->PushClipRect(ImVec2{at.x + pad, at.y}, ImVec2{at.x + tileW - pad, at.y + tileH}, true);
      dl->AddText(ImVec2{at.x + pad, at.y + 8.0f}, ImGui::GetColorU32(ImGuiCol_Text), title.c_str());
      dl->AddText(ImVec2{at.x + pad, at.y + 8.0f + ImGui::GetTextLineHeight() + 3.0f}, ImGui::ColorConvertFloat4ToU32(ui::palette().foregroundDim),
                  ja ? look.ja : look.en);
      dl->PopClipRect();
      dl->AddRectFilled(ImVec2{at.x + 1.0f, at.y + tileH - 4.0f}, ImVec2{at.x + tileW - 1.0f, at.y + tileH - 1.0f},
                        ImGui::ColorConvertFloat4ToU32(look.color), 2.0f);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s\n%s  %.1f KB", toUtf8(a.relative).c_str(), ja ? look.ja : look.en, static_cast<double>(a.bytes) / 1024.0);
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const fs::path full = project_.dir / a.relative;
        if (isScene) requestOpenScene(full, false);
        else if (a.kind == project::AssetKind::Material && sandbox_modules::hasMaterials()) {
          const std::u8string relative = a.relative.generic_u8string();  // "materials/gold.material.json"
          sandbox_modules::materialEditorOpen(std::string(relative.begin(), relative.end()));
        } else {
          openWithSystem(full);
        }
      }
    }
    ImGui::PopID();
  }
  if (shown == 0)
    ImGui::TextDisabled("%s", search.empty() ? T(ja, "（ここにはまだファイルがありません）", "(no files here yet)")
                                              : T(ja, "（その名前のファイルはありません）", "(no file with that name)"));
  ImGui::EndChild();
  ImGui::End();
}

void Editor::drawStatusBar(bool ja) {
  if (!showHints_ && (statusTime_ <= 0.0f || status_.empty())) return;  // nothing to say: no bar
  const ImVec4 view = gameViewRect();  // inside the game view, so it never covers a panel
  const float h = ImGui::GetFrameHeight() + 8.0f;
  ImGui::SetNextWindowPos(ImVec2{view.x, view.y + view.w - h});
  ImGui::SetNextWindowSize(ImVec2{view.z, h});
  ImGui::SetNextWindowBgAlpha(0.75f);
  ImGui::Begin("##status", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking);
  const char* hint = "";
  if (!showHints_) {
    // the key hints are off for now: only messages (saved, opened ...) show here
  } else if (mode_ == Mode::Play) {
    hint = T(ja, "プレイ中: WASD・左スティック 移動 / Shift 走る / Space ジャンプ / F ブロックを持つ・置く / Q,E・右スティック カメラ / Esc か Tab で編集に戻る（置いた物は元の位置に戻ります）",
             "Play: WASD move / Shift run / Q,E camera / Esc or Tab back to edit");
  } else if (tool_ == Tool::Place) {
    hint = T(ja, "置く: 左クリックで置く（積み重ねOK）/ R 向き / Esc 選ぶ道具へ / 右ボタン押しながら WASD・Q/E で飛ぶ / 中ドラッグ 移動 / Alt+左ドラッグ 回る / ホイール ズーム",
             "Place: left click / R rotate / Esc stop / hold right + WASD/QE fly / middle-drag pan / Alt+left orbit / wheel zoom");
  } else {
    hint = T(ja, "選ぶ: クリックで選ぶ / W 移動・E 回転・R 大きさ・Q 選ぶだけ / F 選んだ物へ / 右ボタン押しながら WASD・Q/E で飛ぶ / 中ドラッグ 移動 / Alt+左ドラッグ 回る / Del 消す / Ctrl+D 複製",
             "Select: click / W move, E rotate, R scale, Q select / F focus / hold right + WASD/QE fly / middle-drag pan / Alt+left orbit");
  }
  if (statusTime_ > 0.0f && !status_.empty()) {
    ImGui::TextColored(ui::palette().warning, "%s", status_.c_str());
    ImGui::SameLine(0.0f, 30.0f);
  }
  if (hint[0] != '\0') ImGui::TextDisabled("%s", hint);
  ImGui::End();
}

// A small note at the top right of the game view when the code is newer than this program
// (the AI changed it in the background). One click builds the latest and opens the editor again.
void Editor::drawNewCodeNotice(bool ja) {
  if (!console_->codeIsNewer()) return;
  const ImVec4 view = gameViewRect();
  // under the view toolbar, at the right
  ImGui::SetNextWindowPos(ImVec2{view.x + view.z - 8.0f, view.y + 48.0f}, ImGuiCond_Always, ImVec2{1.0f, 0.0f});
  ImGui::SetNextWindowBgAlpha(0.9f);
  ImGui::Begin("##newcode", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                   ImGuiWindowFlags_NoDocking);
  ImGui::TextColored(ui::palette().warning, "%s", T(ja, "新しいコードがあります", "Newer code available"));
  ImGui::SameLine();
  if (ui::primaryButton(T(ja, "最新にして開き直す", "Restart with latest"))) {
    showConsole_ = true;
    focusPanel(Console::kWindowId);
    console_->run("restart");
  }
  ImGui::End();
}

void Editor::drawFilePopups(bool ja) {
  if (openPopup_) {
    sceneFiles_.clear();
    std::error_code ec;
    if (fs::exists(sceneDir_, ec)) {
      for (const auto& e : fs::directory_iterator(sceneDir_, ec))
        if (e.is_regular_file() && e.path().extension() == ".json") sceneFiles_.push_back(e.path());
    }
    std::sort(sceneFiles_.begin(), sceneFiles_.end());
    ImGui::OpenPopup("open_scene");
    openPopup_ = false;
  }
  if (importPopup_) {
    importFiles_.clear();
    std::error_code ec;
    const fs::path dir = project_.exportsDir();
    if (fs::exists(dir, ec)) {
      for (auto it = fs::recursive_directory_iterator(dir, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const auto ext = it->path().extension();
        if (it->is_regular_file() && (ext == ".gltf" || ext == ".csv" || ext == ".json")) importFiles_.push_back(it->path());
      }
    }
    std::sort(importFiles_.begin(), importFiles_.end());
    ImGui::OpenPopup("import_file");
    importPopup_ = false;
  }
  if (ImGui::BeginPopupModal("import_file", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted(T(ja, "読み込むファイルを選んでください", "Choose a file"));
    ImGui::TextDisabled("%s", T(ja, ".gltf / .csv は置いた物を入れ替え（Ctrl+Z で戻せる）、.json は数値だけ",
                                ".gltf / .csv replace objects (undoable), .json numbers only"));
    ImGui::TextDisabled("%s", toUtf8(project_.exportsDir()).c_str());
    if (importFiles_.empty()) ImGui::TextUnformatted(T(ja, "（exports フォルダにファイルがありません）", "(no files)"));
    ImGui::BeginChild("files", ImVec2{460, std::min(360.0f, 24.0f * (importFiles_.size() + 1))});
    for (const fs::path& p : importFiles_) {
      const std::string label = toUtf8(fs::relative(p, project_.exportsDir()));
      if (ImGui::Selectable(label.c_str())) {
        importFromFile(p);
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::EndChild();
    if (ImGui::Button(T(ja, "やめる", "Cancel"))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  if (saveAsPopup_) {
    ImGui::OpenPopup("save_scene");
    saveAsPopup_ = false;
  }
  if (ImGui::BeginPopupModal("open_scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted(T(ja, "開くシーンを選んでください", "Choose a scene"));
    ImGui::TextDisabled("%s", toUtf8(sceneDir_).c_str());
    if (sceneFiles_.empty()) ImGui::TextUnformatted(T(ja, "（まだ保存されたシーンはありません）", "(no scenes yet)"));
    for (const fs::path& p : sceneFiles_) {
      if (ImGui::Selectable(toUtf8(p.filename()).c_str(), false, 0, ImVec2{360, 0})) {
        openScene(p);
        ImGui::CloseCurrentPopup();
      }
    }
    if (ImGui::Button(T(ja, "やめる", "Cancel"))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  if (unsavedPopup_) {
    ImGui::OpenPopup("unsaved_changes");
    unsavedPopup_ = false;
  }
  if (ImGui::BeginPopupModal("unsaved_changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted(T(ja, "いまのシーンに保存していない変更があります。", "The open scene has unsaved changes."));
    ImGui::TextDisabled("→ %s", toUtf8(pendingOpen_.filename()).c_str());
    const fs::path target = pendingOpen_;
    const bool play = pendingPlay_;
    if (ImGui::Button(T(ja, "保存して開く", "Save and open"))) {
      ImGui::CloseCurrentPopup();
      if (currentFile_.empty()) {
        saveAsPopup_ = true;  // never saved: the name first (then open it again from the panel)
      } else if (saveScene(currentFile_)) {
        openNow(target, play);
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "保存せずに開く", "Open without saving"))) {
      ImGui::CloseCurrentPopup();
      openNow(target, play);
    }
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "やめる", "Cancel"))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  if (ImGui::BeginPopupModal("save_scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted(T(ja, "シーンの名前（英数字がおすすめ）", "Scene name"));
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    const bool enter = ImGui::InputText("##name", saveAsName_, sizeof(saveAsName_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("→ scenes/%s.scene.json", saveAsName_);
    if ((ImGui::Button(T(ja, "保存", "Save")) || enter) && saveAsName_[0] != '\0') {
      std::string n = saveAsName_;
      for (char& c : n)
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
      saveScene(sceneDir_ / fromUtf8(n + ".scene.json"));
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "やめる", "Cancel"))) {
      addAfterSave_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

}  // namespace devibe::app
