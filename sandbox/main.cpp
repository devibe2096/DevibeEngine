// Devibe Sandbox: scene editor + play mode.
//
// Command line (used by tests and screenshots):
//   --frames N          quit after N frames (fixed 1/60 s steps)
//   --hidden            no visible window
//   --new               start from the starter scene (ignore scenes/main.scene.json)
//   --scene FILE        open this scene file
//   --root DIR          project folder (default: found automatically)
//   --demo              play mode, simulated W+D (diagonal walk) for 1 s
//   --edit-demo         simulated mouse: place a cube, pick it, undo/redo, drag it
//   --save FILE         (with --edit-demo) save, reload and compare
//   --splash-shot FILE  save the splash screen as PNG and quit
//   --project DIR       open this project (a folder with project.devibe.json) without the project list
//   --recent-file F     keep the recent projects list in F (tests)
//   --project-list-shot FILE  save the project list screen as PNG and quit
//   --no-splash         start without the splash screen
//   --look-at X Z D     point the camera at (X, Z) from D meters away (screenshots)
//   --play              start in play mode
//   --lights-demo       put an evening sun, sky, a lamp and a spot light in the scene
//   --hd2d              put an HD-2D post process volume in the scene (screenshots)
//   --axes-back-test    self test: axis click, then middle click goes back (view and projection)
//   --camera-demo       editor (Godot navigation): right-drag look, fly with WASD/E, middle-drag orbit,
//                       Shift+middle pan, W/E/R handles (self test)
//   --carry-demo        play mode: lift a block (F), walk, put it down on the grid
//   --pad-demo          Play mode with a pretend Switch Pro controller (walk, jump, confirm)
//   --look-from +y      look from an axis side, as if its ball in the corner axes was clicked
//   --ui-demo           Play mode with a scripted mouse on the game UI (slider, check box, typing, button)
//   --export DIR        write glTF / CSV / parameters for other engines into DIR
//                       (with --selftest: read scene.gltf and objects.csv back and compare)
//   --code-tab N        open the code viewer on tab N (0 files, 1 changes, 2 errors)
//   --code-file F       open the code viewer on file F (--code-line N, --code-search TEXT)
//   --panels-demo       Fast Scene and FileSystem panels in a fresh project in the temp folder:
//                       add scenes, pictures, duplicate, groups, reorder, check marks, edit / run,
//                       back / forward, filter, folder colors (self test)
//   --panel NAME        bring a tab to the front: tools, outliner, fastscene, details, content, filesystem,
//                       console, statetree (screenshots)
//   --console           no visible window: read console commands (help, status, list, place, save,
//                       screenshot ...) line by line from the keyboard or a pipe (docs/background-dev.md)
//   --run "a; b; c"     same, but run these commands and stop. Exit code 1 if one failed
//   --selftest          check the demo result, exit code 1 on failure
//   --screenshot FILE   save the last frame as PNG

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <vector>
#include <string>

#include <glm/glm.hpp>
#include <imgui.h>

#include "devibe/canvas/canvas.h"
#include "devibe/core/image_io.h"
#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "devibe/scene/components.h"
#include "devibe/version.h"
#include "devibe/scene/picking.h"
#include "devibe/scene/scene_world.h"
#include "devibe/ui/imgui_layer.h"
#include "editor.h"
#include "modules.h"
#include "os_open.h"
#include "splash.h"
#include "project_browser.h"
#include "packaging/player.h"
#include "devibe/project/project.h"
#include "devibe/project/editor_panels.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

using namespace devibe;
using devibe::app::sendOutputToLogFileIfNoConsole;
using platform::Key;
using platform::MouseButton;
namespace fs = std::filesystem;

namespace {

constexpr float kFixedDt = 1.0f / 60.0f;
constexpr int kDemoMoveFrames = 60;

struct Options {
  int frames = -1;
  bool hidden = false;
  bool newScene = false;
  bool demo = false;
  bool editDemo = false;
  bool selftest = false;
  int codeTab = -1;
  bool uiDemo = false;
  bool padDemo = false;
  bool carryDemo = false;
  bool cameraDemo = false;
  bool hd2d = false;
  bool play = false;
  bool lightsDemo = false;
  bool axesBackTest = false;
  bool panelsDemo = false;
  bool console = false;
  std::string run;  // --run: console commands
  std::string panel;
  bool lookAt = false;
  float lookAtX = 0, lookAtZ = 0, lookAtDistance = 11;
  bool noSplash = false;
  std::string freshProject;  // --fresh-project NAME: an empty project made new in the temp folder (tests that write files)
  std::string project, recentFile, projectBrowserShot;
  std::string splashShot;
  bool inputPanel = false;
  std::string lookFrom;  // "+x" "-x" "+y" "-y" "+z" "-z": like clicking the corner axes
  int codeLine = 0;
  int width = 0, height = 0;  // --size W H: the window's size (pictures of the editor at another size)
  std::string scene, root, save, screenshot, codeFile, codeSearch, exportDir;
};

Options parseOptions(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (!std::strcmp(a, "--frames")) o.frames = std::atoi(next().c_str());
    else if (!std::strcmp(a, "--hidden")) o.hidden = true;
    else if (!std::strcmp(a, "--new")) o.newScene = true;
    else if (!std::strcmp(a, "--demo")) o.demo = true;
    else if (!std::strcmp(a, "--edit-demo")) o.editDemo = true;
    else if (!std::strcmp(a, "--selftest")) o.selftest = true;
    else if (!std::strcmp(a, "--code-tab")) o.codeTab = std::atoi(next().c_str());
    else if (!std::strcmp(a, "--code-file")) o.codeFile = next();
    else if (!std::strcmp(a, "--code-line")) o.codeLine = std::atoi(next().c_str());
    else if (!std::strcmp(a, "--code-search")) o.codeSearch = next();
    else if (!std::strcmp(a, "--scene")) o.scene = next();
    else if (!std::strcmp(a, "--root")) o.root = next();
    else if (!std::strcmp(a, "--save")) o.save = next();
    else if (!std::strcmp(a, "--export")) o.exportDir = next();
    else if (!std::strcmp(a, "--ui-demo")) o.uiDemo = true;
    else if (!std::strcmp(a, "--pad-demo")) o.padDemo = true;
    else if (!std::strcmp(a, "--carry-demo")) o.carryDemo = true;
    else if (!std::strcmp(a, "--camera-demo")) o.cameraDemo = true;
    else if (!std::strcmp(a, "--hd2d")) o.hd2d = true;
    else if (!std::strcmp(a, "--play")) o.play = true;
    else if (!std::strcmp(a, "--lights-demo")) o.lightsDemo = true;
    else if (!std::strcmp(a, "--axes-back-test")) o.axesBackTest = true;
    else if (!std::strcmp(a, "--panels-demo")) o.panelsDemo = true;
    else if (!std::strcmp(a, "--panel")) o.panel = next();
    else if (!std::strcmp(a, "--console")) o.console = o.hidden = true;
    else if (!std::strcmp(a, "--run")) {
      o.run = next();
      o.console = o.hidden = true;
    }
    else if (!std::strcmp(a, "--look-at")) {  // --look-at X Z DISTANCE
      o.lookAt = true;
      o.lookAtX = static_cast<float>(std::atof(next().c_str()));
      o.lookAtZ = static_cast<float>(std::atof(next().c_str()));
      o.lookAtDistance = static_cast<float>(std::atof(next().c_str()));
    }
    else if (!std::strcmp(a, "--no-splash")) o.noSplash = true;
    else if (!std::strcmp(a, "--project")) o.project = next();
    else if (!std::strcmp(a, "--fresh-project")) o.freshProject = next();
    else if (!std::strcmp(a, "--recent-file")) o.recentFile = next();
    else if (!std::strcmp(a, "--project-list-shot")) o.projectBrowserShot = next();
    else if (!std::strcmp(a, "--splash-shot")) o.splashShot = next();
    else if (!std::strcmp(a, "--input-panel")) o.inputPanel = true;
    else if (!std::strcmp(a, "--look-from")) o.lookFrom = next();
    else if (!std::strcmp(a, "--screenshot")) o.screenshot = next();
    else if (!std::strcmp(a, "--size")) {  // --size W H
      o.width = std::atoi(next().c_str());
      o.height = std::atoi(next().c_str());
    }
  }
  return o;
}

std::string toUtf8String(const fs::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}

fs::path findProjectRoot(const Options& opt, const char* argv0) {
  if (!opt.root.empty()) return fs::absolute(opt.root);
  std::error_code ec;
  auto search = [&](fs::path p) -> fs::path {
    for (; !p.empty(); p = p.parent_path()) {
      if (fs::exists(p / "engine" / "include" / "devibe", ec)) return p;
      if (p == p.parent_path()) break;
    }
    return {};
  };
  if (auto r = search(fs::current_path(ec)); !r.empty()) return r;
  if (auto r = search(fs::absolute(argv0, ec).parent_path()); !r.empty()) return r;
  return fs::current_path(ec);
}

// --panels-demo: the Fast Scene and FileSystem panels, through the same functions their buttons call.
struct PanelsDemo {
  bool addCurrentOk = false, thumbOk = false, addOk = false, dupOk = false, groupOk = false, moveOk = false;
  bool checkOk = false, editOk = false, runOk = false, saveOk = false, navOk = false, filterOk = false, colorOk = false;
  std::size_t pictures = 0;

  void step(int frame, app::Editor& editor) {
    app::FastScenePanel& fast = editor.fastScenes();
    app::FileSystemPanel& files = editor.fileSystem();
    const project::Project& p = editor.project();
    auto& list = fast.list();
    switch (frame) {
      case 0:  // save the starter scene as main, then "Add Current Scene" (its picture is taken this frame)
        editor.saveScene(p.scenesDir() / "main.scene.json");
        addCurrentOk = fast.addCurrentScene() && list.scenes.size() == 1 && list.scenes[0].path == "scenes/main.scene.json";
        break;
      case 1: {  // a second scene seen from another side, added with "Add Scene"
        thumbOk = fast.hasThumbnail("scenes/main.scene.json");
        editor.camera().yawDeg += 120.0f;
        editor.camera().target = {4.0f, 0.0f, -1.0f};
        editor.camera().distance = 8.0f;
        editor.saveScene(p.scenesDir() / "town.scene.json");
        addOk = fast.addScene("scenes/town.scene.json") && !fast.addScene("scenes/town.scene.json") && list.scenes.size() == 2;
        break;  // town's picture is taken at the end of this frame
      }
      case 2: {  // Duplicate, a group, reorder (inside the group too), check marks
        dupOk = fast.duplicate(1) && list.scenes.size() == 3 && list.scenes[2].path == "scenes/town_copy.scene.json" &&
                fs::exists(p.scenesDir() / "town_copy.scene.json") && fast.hasThumbnail("scenes/town_copy.scene.json");
        list.addGroup("町");
        list.scenes[1].group = "町";
        list.scenes[2].group = "町";
        fast.setGroupFilter("町");
        groupOk = list.groups.size() == 1;
        fast.move(2, -1);  // town_copy above town (both in 町)
        fast.showAllGroups();
        const bool firstStays = !fast.move(0, -1);
        moveOk = firstStays && list.scenes[1].path == "scenes/town_copy.scene.json" && list.scenes[2].path == "scenes/town.scene.json";
        list.scenes[1].checked = true;
        checkOk = list.removeChecked() == 1 && list.scenes.size() == 2;
        fast.save();
        break;
      }
      case 3:  // Edit Scene
        fast.editScene(0);
        editOk = editor.mode() == app::Mode::Edit && editor.currentFile().filename() == "main.scene.json";
        break;
      case 4:  // Run Scene
        fast.runScene(1);
        runOk = editor.mode() == app::Mode::Play && editor.currentFile().filename() == "town.scene.json";
        break;
      case 5: {  // back to editing; the list was saved into the project
        editor.setMode(app::Mode::Edit);
        project::FastSceneList saved;
        saveOk = project::loadFastScenes(project::fastSceneFile(p), saved) && saved == list;
        // FileSystem: go into scenes, back, forward
        const bool in = files.navigate("scenes") && files.currentFolder() == "scenes";
        const bool noSuch = !files.navigate("no_such_folder") && files.currentFolder() == "scenes";
        const bool back = files.back() && files.currentFolder().empty();
        const bool fwd = files.forward() && files.currentFolder() == "scenes" && !files.forward();
        const bool typed = files.navigate("project://images/") && files.currentFolder() == "images" && files.back();
        navOk = in && noSuch && back && fwd && typed;
        files.setFilter("*.scene.json");
        const auto found = files.filteredFiles();
        files.setFilter("town");
        const auto town = files.filteredFiles();
        files.setFilter("");
        filterOk = found.size() == 3 && town.size() == 2;
        files.setFolderColor("scenes/levels", 0xE8574F);
        project::FolderColors back2;
        colorOk = files.colors().colorOf("scenes/levels/deep") == 0xE8574Fu && files.colors().colorOf("scenes") == 0xF5A63Cu &&
                  project::loadFolderColors(project::folderColorFile(p), back2) && back2 == files.colors();
        fs::create_directories(p.scenesDir() / "levels");
        // for the picture: both new tabs in front, the open scene chosen
        fast.select(0);
        break;
      }
      case 7:  // (panels are back after Play mode from here)
        editor.focusPanel(app::FastScenePanel::kWindowId);
        break;
      case 8:
        editor.focusPanel(app::FileSystemPanel::kWindowId);
        break;
      default:
        break;
    }
    pictures = 0;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(project::editorDataDir(p) / "cache" / "thumbnails", ec)) pictures += e.is_regular_file() ? 1 : 0;
  }
};

// Scripted mouse/keyboard for --edit-demo. Everything is checked at the end.
struct EditDemo {
  glm::vec2 pixel{0.0f};
  glm::vec3 expectedCube{0.0f};
  std::size_t objectsBefore = 0;
  bool placedOk = false, pickedOk = false, undoOk = false, redoOk = false, dragOk = false;
  float xBeforeDrag = 0.0f;

  static std::size_t countCubes(app::Editor& ed) {
    std::size_t n = 0;
    for (const auto& o : ed.objects()) n += o.kind == scene::PrefabKind::Cube ? 1 : 0;
    return n;
  }

  void step(int frame, app::Editor& ed, platform::Input& in) {
    const glm::vec2 size{in.windowWidth(), in.windowHeight()};
    if (frame == 0) {
      pixel = {size.x * 0.62f, size.y * 0.64f};
      objectsBefore = countCubes(ed);
    }
    bool left = false, ctrl = false, z = false, y = false;
    glm::vec2 mouse = pixel;
    if (frame == 1) ed.setPlaceKind(scene::PrefabKind::Cube);
    if (frame == 3) {
      const auto g = ed.groundPointUnderPixel(pixel);
      const float grid = ed.settings().gridSnap ? ed.settings().gridSize : 0.0f;
      expectedCube = {scene::snapToGrid(g->x, grid), 0.0f, scene::snapToGrid(g->z, grid)};
      expectedCube.y = scene::surfaceHeightAt(ed.registry(), {expectedCube.x, expectedCube.z});
    }
    if (frame == 4) left = true;  // click: place
    if (frame == 6) {
      placedOk = countCubes(ed) == objectsBefore + 1 && ed.registry().valid(ed.selected()) &&
                 glm::length(ed.registry().get<scene::Transform>(ed.selected()).position - expectedCube) < 1e-3f;
      ed.setTool(app::Tool::Select);
      ed.select(ecs::kNullEntity);
    }
    if (frame == 8) left = true;  // click: pick the cube
    if (frame == 10) {
      const ecs::Entity s = ed.selected();
      pickedOk = ed.registry().valid(s) &&
                 ed.registry().get<scene::SceneObject>(s).kind == scene::PrefabKind::Cube &&
                 glm::length(ed.registry().get<scene::Transform>(s).position - expectedCube) < 1e-3f;
    }
    if (frame == 12) ctrl = z = true;  // undo
    if (frame == 14) undoOk = countCubes(ed) == objectsBefore;
    if (frame == 16) ctrl = y = true;  // redo
    if (frame == 18) redoOk = countCubes(ed) == objectsBefore + 1;
    if (frame >= 20 && frame <= 32) {  // drag 80 px to the right
      left = frame < 32;
      mouse = pixel + glm::vec2{frame >= 22 ? std::min(80.0f, (frame - 21) * 10.0f) : 0.0f, 0.0f};
      if (frame == 21 && ed.registry().valid(ed.selected()))
        xBeforeDrag = ed.registry().get<scene::Transform>(ed.selected()).position.x;
    }
    if (frame == 34 && ed.registry().valid(ed.selected())) {
      const glm::vec3 p = ed.registry().get<scene::Transform>(ed.selected()).position;
      dragOk = std::abs(p.x - xBeforeDrag) > 0.4f || std::abs(p.z - expectedCube.z) > 0.4f;
    }
    in.setMousePosition(mouse.x, mouse.y);
    in.setMouseDown(MouseButton::Left, left);
    in.setDown(Key::LeftCtrl, ctrl);
    in.setDown(Key::Z, z);
    in.setDown(Key::Y, y);
  }
};

// Scripted mouse/keyboard on the game UI layer for --ui-demo (Play mode).
struct UiDemo {
  bool sliderOk = false, checkOk = false, typeOk = false, hideOk = false, blockOk = false;
  glm::vec2 target{0.0f};

  static glm::vec2 centerOf(app::Editor& ed, const char* name, float fx = 0.5f) {
    const canvas::Node* n = ed.hud().find(name);
    if (!n) return {-100.0f, -100.0f};
    return ed.hud().toWindow({n->rect.x + n->rect.w * fx, n->rect.y + n->rect.h * 0.5f});
  }

  void step(int frame, app::Editor& ed, platform::Input& in) {
    if (frame == 0) ed.setMode(app::Mode::Play);
    bool left = false, enter = false;
    if (frame >= 2 && frame <= 3) target = centerOf(ed, "SpeedSlider", 0.9f);
    if (frame == 2) left = true;
    if (frame == 4) sliderOk = ed.hud().number("SpeedSlider").value_or(0) > 10.0;
    if (frame >= 5 && frame <= 6) target = centerOf(ed, "AlwaysRun", 0.1f);
    if (frame == 5) left = true;
    if (frame == 7) {
      checkOk = ed.hud().flag("AlwaysRun").value_or(false);
      blockOk = ed.hud().wantsMouse();  // the mouse is over a part: the game must not take the click
    }
    if (frame >= 8 && frame <= 9) target = centerOf(ed, "NameInput");
    if (frame == 8) left = true;
    if (frame == 10) {
      for (char32_t c : std::u32string(U"Rin")) in.addTypedChar(c);
    }
    if (frame == 11) enter = true;
    if (frame == 13) typeOk = ed.hud().text("Greeting").value_or("") == "ようこそ、Rin さん";
    if (frame >= 14 && frame <= 15) target = centerOf(ed, "HideButton");
    if (frame == 14) left = true;
    if (frame == 16) hideOk = !ed.hud().visible;
    in.setMousePosition(target.x, target.y);
    in.setMouseDown(MouseButton::Left, left);
    in.setDown(Key::Enter, enter);
  }
};

// A pretend Switch Pro controller for --pad-demo: stick to walk, buttons to jump and confirm.
struct PadDemo {
  bool walkOk = false, jumpOk = false, confirmOk = false;
  glm::vec3 start{0.0f};

  void step(int frame, app::Editor& ed) {
    if (frame == 0) ed.setMode(app::Mode::Play);
    const ecs::Entity player = scene::findPlayer(ed.registry());
    const glm::vec3 pos = ed.registry().get<scene::Transform>(player).position;
    if (frame == 1) start = pos;
    input::PadState pad;
    pad.connected = true;
    pad.type = input::PadType::SwitchPro;
    pad.name = "Pretend Switch Pro";
    if (frame >= 1 && frame < 30) pad.axes[static_cast<std::size_t>(input::PadAxis::LeftX)] = 1.0f;  // stick right
    if (frame == 30) walkOk = glm::distance(glm::vec2(pos.x, pos.z), glm::vec2(start.x, start.z)) > 1.0f;
    if (frame == 32) pad.buttons[static_cast<std::size_t>(input::PadButton::South)] = true;  // "B" on Switch: jump
    if (frame == 38) jumpOk = pos.y > 0.3f;
    if (frame == 50) pad.buttons[static_cast<std::size_t>(input::PadButton::East)] = true;  // "A" on Switch: confirm
    if (frame == 52) confirmOk = ed.hud().text("LastAction").value_or("").find("決定") != std::string::npos;
    ed.gameInput().simulatePad(0, pad);
  }
};

// --camera-demo: Unreal-style view controls in the editor, driven by pretend mouse and keys.
struct CameraDemo {
  bool lookOk = false, eyeStillOk = false, flyOk = false, upOk = false, orbitOk = false, gizmoKeysOk = false, panOk = false;
  glm::vec3 eye0{0.0f}, fwd0{0.0f}, right0{0.0f}, eye1{0.0f}, target1{0.0f};
  float yaw1 = 0.0f;

  void step(int frame, app::Editor& ed, platform::Input& in) {
    auto& cam = ed.camera();
    auto fwd = [&] { return glm::normalize(cam.target - cam.position()); };
    const float cx = in.windowWidth() * 0.6f, cy = in.windowHeight() * 0.5f;
    if (frame == 1) {
      eye0 = cam.position();
      fwd0 = fwd();
      right0 = glm::normalize(glm::cross(fwd0, glm::vec3{0, 1, 0}));
    }
    // the real cursor is read every frame: put the pretend one back each time
    in.setMousePosition(cx + (frame >= 4 && frame < 41 ? 60.0f : 0.0f) + (frame >= 45 ? 80.0f : 0.0f) + (frame >= 60 ? 50.0f : 0.0f), cy);
    // right button held, mouse moves 60 px right: the view turns right, the eye stays
    in.setMouseDown(MouseButton::Right, frame >= 2 && frame < 40);
    if (frame == 6) {
      lookOk = glm::dot(fwd(), right0) > 0.1f;
      eyeStillOk = glm::distance(cam.position(), eye0) < 1e-3f;
      eye1 = cam.position();
    }
    in.setDown(Key::W, frame >= 8 && frame < 20);  // fly forward
    if (frame == 21) {
      flyOk = glm::dot(cam.position() - eye1, fwd()) > 0.5f;
      eye1 = cam.position();
    }
    in.setDown(Key::E, frame >= 22 && frame < 32);  // and up
    if (frame == 33) upOk = cam.position().y > eye1.y + 0.5f;
    // middle drag (Godot): turn around the focus point
    if (frame == 41) {
      target1 = cam.target;
      yaw1 = cam.yawDeg;
    }
    in.setMouseDown(MouseButton::Middle, (frame >= 43 && frame < 47) || (frame >= 58 && frame < 63));
    if (frame == 48) orbitOk = std::abs(cam.yawDeg - yaw1) > 5.0f && glm::distance(cam.target, target1) < 1e-3f;
    // Shift + middle drag: slide (the focus point moves, the angle does not)
    if (frame == 56) {
      target1 = cam.target;
      yaw1 = cam.yawDeg;
    }
    in.setDown(Key::LeftShift, frame >= 57 && frame < 64);
    if (frame == 64) panOk = glm::distance(cam.target, target1) > 0.2f && std::abs(cam.yawDeg - yaw1) < 1e-3f;
    // Q W E R pick the handles
    in.setDown(Key::E, (frame >= 22 && frame < 32) || frame == 50);
    if (frame == 51) gizmoKeysOk = ed.gizmoMode() == app::GizmoMode::Rotate;
    in.setDown(Key::R, frame == 52);
    if (frame == 53) gizmoKeysOk = gizmoKeysOk && ed.gizmoMode() == app::GizmoMode::Scale;
    in.setDown(Key::W, (frame >= 8 && frame < 20) || frame == 54);
    if (frame == 55) gizmoKeysOk = gizmoKeysOk && ed.gizmoMode() == app::GizmoMode::Move;
  }
};

// --carry-demo: in play mode, lift the block in front with F, walk right, put it down with F.
struct CarryDemo {
  bool liftOk = false, placeOk = false, snapOk = false, walkOk = false;
  glm::vec3 start{0.0f};
  ecs::Entity block = ecs::kNullEntity;

  void step(int frame, app::Editor& ed, platform::Input& in) {
    auto& reg = ed.registry();
    const ecs::Entity player = scene::findPlayer(reg);
    const glm::vec3 feet = reg.get<scene::Transform>(player).position;
    if (frame == 0) {
      ed.setMode(app::Mode::Play);
      return;
    }
    if (frame == 1) {
      // a block right in front of the player (the player faces away from the camera at first)
      block = ed.spawnForTest(scene::makeDefaultObject(scene::PrefabKind::Cube, feet + glm::vec3{0.0f, 0.0f, -1.0f}));
      start = reg.get<scene::Transform>(block).position;
    }
    in.setDown(Key::F, frame == 2 || frame == 40);
    if (frame == 4) liftOk = ed.carriedBlock() == block && reg.get<scene::Transform>(block).position.y > 1.0f;
    in.setDown(Key::D, frame >= 6 && frame < 36);  // walk right (to screen right) for half a second
    if (frame == 38) walkOk = glm::distance(feet, glm::vec3{0.0f}) > 1.0f;  // carrying does not block walking
    if (frame == 42) {
      const glm::vec3 p = reg.get<scene::Transform>(block).position;
      // stands on whatever is under that cell (here: the floor plate)
      placeOk = ed.carriedBlock() == ecs::kNullEntity && glm::distance(p, start) > 0.5f &&
                std::abs(p.y - scene::surfaceHeightAt(reg, {p.x, p.z}, block)) < 1e-4f;
      snapOk = std::abs(p.x - std::round(p.x)) < 1e-4f && std::abs(p.z - std::round(p.z)) < 1e-4f;
    }
  }
};

}  // namespace

constexpr int kSwitchProject = 1000;

// The project list until one is chosen (or the window is closed). With shot set: draw a few frames,
// save a picture, and stop.
std::optional<project::Project> runProjectBrowser(platform::Window& window, render::Renderer& renderer,
                                                  ui::ImGuiLayer& imgui, project::RecentProjects& recent,
                                                  const fs::path& root, const std::string& shot = {}) {
  app::ProjectBrowser browser(recent, root);
  for (int frame = 0; !window.shouldClose(); ++frame) {
    window.pollEvents();
    renderer.beginFrame(window.framebufferWidth(), window.framebufferHeight(), glm::vec4{0.09f, 0.1f, 0.13f, 1.0f});
    renderer.endFrame();
    imgui.beginFrame();
    auto chosen = browser.draw(imgui.hasJapaneseFont());
    imgui.endFrame();
    if (!shot.empty() && frame == 3) {
      const int w = window.framebufferWidth(), h = window.framebufferHeight();
      const bool saved = writePng(shot, w, h, renderer.readPixels(w, h));
      std::printf("Project list saved: %s\n", saved ? shot.c_str() : "(failed)");
      return std::nullopt;
    }
    window.swapBuffers();
    if (chosen) return chosen;
  }
  return std::nullopt;
}

int runEditor(const Options& opt, platform::Window& window_, render::Renderer& renderer_, ui::ImGuiLayer& imgui,
              const fs::path& root, const project::Project& proj) {
  auto* window = &window_;
  auto* renderer = &renderer_;
  app::Editor editor(*window, *renderer, imgui, root, proj);
  // sound: hidden runs and timed runs (tests, the AI) mix silently, never to R's speakers
  sandbox_modules::audioInit(opt.hidden || opt.frames >= 0, toUtf8String(proj.dir));
  const fs::path mainScene = proj.path(proj.mainScene);
  std::error_code ec;
  if (!opt.scene.empty()) {
    if (!editor.openScene(fs::absolute(opt.scene))) return 1;
  } else if (!opt.newScene && !opt.demo && !opt.editDemo && !opt.uiDemo && !opt.padDemo && !opt.carryDemo && fs::exists(mainScene, ec)) {
    editor.openScene(mainScene);
  } else {
    editor.newScene();
  }
  if (opt.demo) editor.setMode(app::Mode::Play);
  if (opt.inputPanel) editor.showInputSettings(true);
  if (opt.lightsDemo) {
    // an evening: low orange sun, dark blue sky, a lamp by the player and a blue spot on the blocks
    using scene::PrefabKind;
    auto put = [&](PrefabKind k, glm::vec3 p, auto&& edit) {
      scene::ObjectData o = scene::makeDefaultObject(k, p);
      edit(o.light, o);
      return editor.spawnForTest(o);
    };
    put(PrefabKind::DirectionalLight, {0, 4, 0}, [](scene::Light& l, scene::ObjectData& o) {
      l.color = {1.0f, 0.55f, 0.30f};
      l.intensity = 0.7f;
      l.pitchDeg = -20.0f;
      o.yawDeg = 120.0f;
    });
    put(PrefabKind::SkyLight, {0, 4, 2}, [](scene::Light& l, scene::ObjectData&) {
      l.color = {0.25f, 0.30f, 0.55f};
      l.groundColor = {0.15f, 0.12f, 0.12f};
    });
    put(PrefabKind::PointLight, {1.5f, 1.2f, 1.0f}, [](scene::Light& l, scene::ObjectData&) {
      l.intensity = 2.5f;
      l.range = 5.0f;
    });
    put(PrefabKind::SpotLight, {-4.0f, 4.5f, -1.0f}, [](scene::Light& l, scene::ObjectData&) {
      l.intensity = 3.0f;
      l.pitchDeg = -90.0f;
      l.outerDeg = 30.0f;
    });
  }
  if (opt.hd2d) {
    editor.addHd2dVolume();
    if (opt.play) editor.clearSelectionForShot();  // in edit mode keep it selected: its numbers show on the right
  }
  if (opt.play) editor.setMode(app::Mode::Play);
  if (opt.lookAt) {
    editor.camera().target = {opt.lookAtX, 0.0f, opt.lookAtZ};
    editor.camera().distance = opt.lookAtDistance;
  }
  if (opt.lookFrom.size() == 2) editor.lookFromAxis(opt.lookFrom[1] - 'x', opt.lookFrom[0] == '+');
  int exported = 0;
  if (!opt.exportDir.empty()) exported = editor.exportForOtherEngines(fs::absolute(opt.exportDir));
  if (!opt.panel.empty()) {
    for (const char* id : {"###tools", "###outliner", "###fastscene", "###details", "###content", "###filesystem", "###console", "###sequencer", "###statetree"})
      if (opt.panel == id + 3) editor.focusPanel(id);
  }
  if (opt.codeTab >= 0) editor.showCodeViewer(true, opt.codeTab);
  if (!opt.codeFile.empty()) {
    editor.showCodeViewer(true, 0);
    editor.codeViewer().openFile(opt.codeFile, opt.codeLine);
    if (!opt.codeSearch.empty()) editor.codeViewer().setSearch(opt.codeSearch);
  }

  const float startYaw = editor.camera().yawDeg;
  EditDemo editDemo;
  UiDemo uiDemo;
  PadDemo padDemo;
  CarryDemo carryDemo;
  CameraDemo cameraDemo;
  PanelsDemo panelsDemo;
  app::Console& console = editor.console();
  console.headless = opt.console;
  // R's own editor (a visible window): notice when the AI changed the code since this program was built
  if (!opt.hidden && opt.frames < 0) console.watchForNewCode(app::currentExecutable());
  std::vector<std::string> runQueue;
  if (!opt.run.empty()) runQueue.push_back(opt.run);
  if (opt.console && opt.run.empty()) {
    std::printf("Devibe Engine %s コンソール（ウィンドウなし）。help でコマンド一覧、quit で終わり\n", DEVIBE_VERSION);
    std::fflush(stdout);
  }
  double lastTime = window->timeSeconds();
  int frame = 0;
  while (!window->shouldClose()) {
    window->pollEvents();
    platform::Input& in = window->input();
    if (opt.demo) {
      const bool moving = frame < kDemoMoveFrames;
      in.setDown(Key::W, moving);
      in.setDown(Key::D, moving);
    }
    if (opt.editDemo) editDemo.step(frame, editor, in);
    if (opt.uiDemo) uiDemo.step(frame, editor, in);
    if (opt.padDemo) padDemo.step(frame, editor);
    if (opt.carryDemo) carryDemo.step(frame, editor, in);
    if (opt.cameraDemo) cameraDemo.step(frame, editor, in);
    if (opt.panelsDemo) panelsDemo.step(frame, editor);
    if (opt.console) {
      // the next commands, once the frames and the picture the earlier ones asked for are done
      while (console.framesToRun == 0 && console.pendingScreenshot.empty() && !console.quit) {
        std::string line;
        if (!console.waiting.empty()) {
          line = console.waiting.front();
          console.waiting.erase(console.waiting.begin());
        } else if (!opt.run.empty()) {
          if (runQueue.empty()) break;
          line = runQueue.front();
          runQueue.erase(runQueue.begin());
        } else if (!std::getline(std::cin, line)) {
          break;  // end of input
        }
        console.run(line);
      }
      const bool idle = console.framesToRun == 0 && console.pendingScreenshot.empty() && console.waiting.empty();
      if (console.quit || (idle && (opt.run.empty() ? !std::cin.good() : runQueue.empty()))) break;
      if (console.framesToRun > 0) --console.framesToRun;
    }

    const double now = window->timeSeconds();
    float dt = opt.frames > 0 || opt.console ? kFixedDt : static_cast<float>(now - lastTime);
    dt = glm::clamp(dt, 0.0f, 0.1f);
    lastTime = now;

    editor.update(dt);
    editor.render();
    imgui.beginFrame();
    editor.drawUi();
    imgui.endFrame();

    const bool lastFrame = opt.frames > 0 && frame + 1 >= opt.frames;
    if (lastFrame && !opt.screenshot.empty()) {
      const int w = window->framebufferWidth(), h = window->framebufferHeight();
      if (writePng(opt.screenshot, w, h, renderer->readPixels(w, h))) {
        std::printf("Screenshot saved: %s\n", opt.screenshot.c_str());
      } else {
        std::fprintf(stderr, "Could not save screenshot: %s\n", opt.screenshot.c_str());
      }
    }
    if (!console.pendingScreenshot.empty() && --console.screenshotFrames <= 0) {
      const int w = window->framebufferWidth(), h = window->framebufferHeight();
      console.screenshotSaved(writePng(console.pendingScreenshot, w, h, renderer->readPixels(w, h)));
    }
    window->swapBuffers();
    ++frame;
    if (opt.frames > 0 && frame >= opt.frames) break;
    if (editor.wantsProjectSwitch()) return kSwitchProject;
  }

  if (opt.console) return console.errorCount() > 0 ? 1 : 0;
  if (!opt.selftest) return 0;
  bool ok = renderer->drawCallsLastFrame() > 0;
  std::printf("selftest: draw calls %u -> %s\n", renderer->drawCallsLastFrame(), ok ? "OK" : "NG");

  if (opt.demo) {
    // After 1 s of W+D at 5 m/s the player must be 5 m away, exactly between
    // "up on screen" and "right on screen" (a true diagonal, not faster than straight).
    auto& reg = editor.registry();
    const ecs::Entity player = scene::findPlayer(reg);
    const glm::vec3 pos = reg.get<scene::Transform>(player).position;
    const glm::vec3 dir = glm::normalize(scene::groundForward(startYaw) + scene::groundRight(startYaw));
    const glm::vec3 expected = dir * (editor.settings().playerSpeed * kDemoMoveFrames * kFixedDt);
    const bool posOk = glm::length(pos - expected) < 0.05f;
    const bool facingOk = !reg.get<scene::Billboard>(player).flipX;
    std::printf("selftest: player at (%.3f, %.3f), expected (%.3f, %.3f) -> %s\n", pos.x, pos.z, expected.x,
                expected.z, posOk ? "OK" : "NG");
    std::printf("selftest: facing right -> %s\n", facingOk ? "OK" : "NG");
    ok = ok && posOk && facingOk;
  }

  if (opt.editDemo) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    report("click places a cube where the mouse points", editDemo.placedOk);
    report("click on the cube selects it", editDemo.pickedOk);
    report("Ctrl+Z removes it", editDemo.undoOk);
    report("Ctrl+Y brings it back", editDemo.redoOk);
    report("dragging moves it", editDemo.dragOk);
    if (!opt.save.empty()) {
      const auto before = editor.objects();
      const bool saved = editor.saveScene(fs::absolute(opt.save));
      editor.newScene();
      const bool loaded = editor.openScene(fs::absolute(opt.save));
      report("save and load gives the same scene", saved && loaded && editor.objects() == before);
    }
  }
  if (opt.cameraDemo) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    report("camera: right drag turns the view to the right", cameraDemo.lookOk);
    report("camera: the eye stays put while looking around", cameraDemo.eyeStillOk);
    report("camera: right button + W flies forward", cameraDemo.flyOk);
    report("camera: right button + E goes up", cameraDemo.upOk);
    report("camera: middle drag turns around the focus point (Godot)", cameraDemo.orbitOk);
    report("camera: Shift + middle drag slides the view (Godot)", cameraDemo.panOk);
    report("handles: E rotate, R scale, W move", cameraDemo.gizmoKeysOk);
  }
  if (opt.axesBackTest) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    auto& cam = editor.camera();
    for (bool startOrtho : {false, true}) {
      cam.orthographic = startOrtho;
      cam.yawDeg = 30.0f;
      cam.pitchDeg = 40.0f;
      const float height = cam.orthoHeight;
      editor.lookFromAxisForTest(0, true);   // +X
      editor.tickViewForTest(1.0f);
      editor.lookFromAxisForTest(1, true);   // then from above
      editor.tickViewForTest(1.0f);
      const bool straight = cam.orthographic && std::abs(cam.pitchDeg - 90.0f) < 0.5f;
      editor.restoreViewForTest();           // what a middle click on the axes does
      editor.tickViewForTest(1.0f);
      const bool back = std::abs(cam.yawDeg - 30.0f) < 0.01f && std::abs(cam.pitchDeg - 40.0f) < 0.01f &&
                        cam.orthographic == startOrtho && cam.orthoHeight == height && !editor.hasViewBeforeAxes();
      report(startOrtho ? "axes: parallel view -> axis -> middle click back to parallel"
                        : "axes: perspective view -> axis -> middle click back to perspective",
             straight && back);
    }
  }
  if (opt.panelsDemo) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    report("Fast Scene: Add Current Scene lists the open scene", panelsDemo.addCurrentOk);
    report("Fast Scene: a picture of the 3D view is saved for it", panelsDemo.thumbOk);
    report("Fast Scene: Add Scene adds once (not twice)", panelsDemo.addOk);
    report("Fast Scene: Duplicate copies the file and its picture", panelsDemo.dupOk);
    report("Fast Scene: groups", panelsDemo.groupOk);
    report("Fast Scene: reorder inside a group, top stays top", panelsDemo.moveOk);
    report("Fast Scene: checked scenes are removed together", panelsDemo.checkOk);
    report("Fast Scene: Edit Scene opens it for editing", panelsDemo.editOk);
    report("Fast Scene: Run Scene opens it and plays", panelsDemo.runOk);
    report("Fast Scene: the list is saved in the project", panelsDemo.saveOk);
    report("Fast Scene: pictures were written", panelsDemo.pictures >= 3);
    report("FileSystem: go into a folder, back, forward, typed path", panelsDemo.navOk);
    report("FileSystem: filter (*.scene.json / words)", panelsDemo.filterOk);
    report("FileSystem: folder colors (own, inherited, standard, saved)", panelsDemo.colorOk);
  }
  if (opt.carryDemo) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    report("carry: F lifts the block in front", carryDemo.liftOk);
    report("carry: walking while carrying", carryDemo.walkOk);
    report("carry: F puts it down somewhere else, standing on what is there", carryDemo.placeOk);
    report("carry: it snaps to the grid (whole meters)", carryDemo.snapOk);
  }
  if (opt.padDemo) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    report("controller: the left stick walks", padDemo.walkOk);
    report("controller: jump button (B on Switch = South) jumps", padDemo.jumpOk);
    report("controller: confirm is A on Switch (East)", padDemo.confirmOk);
  }
  if (opt.uiDemo) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    report("UI: dragging the slider changes the speed", uiDemo.sliderOk);
    report("UI: clicking the check box ticks it", uiDemo.checkOk);
    report("UI: the game does not take clicks on the UI", uiDemo.blockOk);
    report("UI: typing a name and Enter greets", uiDemo.typeOk);
    report("UI: the hide button hides the UI", uiDemo.hideOk);
  }
  if (!opt.exportDir.empty() && opt.selftest) {
    auto report = [&](const char* what, bool v) {
      std::printf("selftest: %s -> %s\n", what, v ? "OK" : "NG");
      ok = ok && v;
    };
    auto same = [](const std::vector<scene::ObjectData>& a, const std::vector<scene::ObjectData>& b) {
      if (a.size() != b.size()) return false;
      for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].kind != b[i].kind || glm::distance(a[i].position, b[i].position) > 1e-3f ||
            glm::distance(a[i].scale, b[i].scale) > 1e-3f || std::abs(a[i].yawDeg - b[i].yawDeg) > 1e-2f ||
            glm::distance(a[i].color, b[i].color) > 0.01f)
          return false;
      }
      return true;
    };
    report("export wrote the files", exported > 0);
    const auto before = editor.objects();
    const fs::path dir = fs::absolute(opt.exportDir);
    report("scene.gltf reads back the same objects", editor.importFromFile(dir / "scene.gltf") && same(editor.objects(), before));
    report("objects.csv reads back the same objects", editor.importFromFile(dir / "objects.csv") && same(editor.objects(), before));
    report("parameters.json reads back", editor.importFromFile(dir / "parameters.json"));
  }
  return ok ? 0 : 1;
}

#ifdef _WIN32
// The command line as UTF-8 (argv is in the ANSI code page, which breaks Japanese in --run "...").
std::vector<std::string> utf8Arguments() {
  std::vector<std::string> out;
  int n = 0;
  if (wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n)) {
    for (int i = 0; i < n; ++i) {
      const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
      std::string s(static_cast<std::size_t>(std::max(0, len - 1)), '\0');
      if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), len, nullptr, nullptr);
      out.push_back(std::move(s));
    }
    LocalFree(w);
  }
  return out;
}
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
  const std::vector<std::string> wideArgs = utf8Arguments();
  std::vector<char*> utf8Argv;
  for (const std::string& a : wideArgs) utf8Argv.push_back(const_cast<char*>(a.c_str()));
  if (static_cast<int>(utf8Argv.size()) == argc) argv = utf8Argv.data();
#endif
  // A packaged game (game.devibe.json next to this program): run it, not the editor.
  if (const auto gameExit = app::runPackagedGame(argc, argv)) return *gameExit;
  const Options opt = parseOptions(argc, argv);
  const fs::path root = findProjectRoot(opt, argv[0]);

  // Hidden runs (tests, the console used by the AI) write to their own log, never over R's editor log.
  sendOutputToLogFileIfNoConsole(root / "logs" / (opt.hidden ? "background.log" : "devibe.log"));
  // The splash screen shows while starting, except for tests and screenshots (no window / fixed frames).
  const bool splash = !opt.hidden && opt.frames < 0 && !opt.noSplash;
  const std::string title = std::string("Devibe Engine ") + DEVIBE_VERSION;

  platform::WindowDesc wd;
  wd.title = title.c_str();
  if (!opt.splashShot.empty()) {  // draw the splash screen once into a file, then stop
    wd.width = app::Splash::kWidth;
    wd.height = app::Splash::kHeight;
    wd.visible = false;
    auto w = platform::Window::create(wd);
    auto r = render::createOpenGLRenderer();
    if (!w || !r->init(*w)) return 1;
    app::Splash s(*w, *r, root / "branding");
    const auto pixels = s.capture("エディターの準備…", 0.45f);
    const bool saved = writePng(opt.splashShot, w->framebufferWidth(), w->framebufferHeight(), pixels);
    std::printf("Splash saved: %s (version %s)\n", opt.splashShot.c_str(), DEVIBE_VERSION);
    return saved ? 0 : 1;
  }
  wd.visible = !opt.hidden;
  wd.vsync = opt.frames < 0 && !opt.hidden;  // a hidden window with vsync can wait forever
  if (opt.width >= 320 && opt.height >= 240) {
    wd.width = opt.width;
    wd.height = opt.height;
  }
  if (splash) {
    wd.width = app::Splash::kWidth;
    wd.height = app::Splash::kHeight;
    wd.decorated = false;
    wd.centered = true;
  }
  auto window = platform::Window::create(wd);
  if (!window) {
    std::fprintf(stderr, "Could not open a window (OpenGL 3.3 needed).\n");
    return 1;
  }
  auto renderer = render::createOpenGLRenderer();
  if (!renderer->init(*window)) return 1;
  const double startTime = window->timeSeconds();
  std::unique_ptr<app::Splash> splashScreen;
  if (splash) {
    splashScreen = std::make_unique<app::Splash>(*window, *renderer, root / "branding");
    splashScreen->show("画面の準備…", 0.15f);
  } else {
    std::vector<std::uint8_t> icon;
    int iw = 0, ih = 0;
    if (loadImage(toUtf8String(root / "branding" / "icon.png"), iw, ih, icon)) window->setIcon(iw, ih, icon.data());
  }
  ui::ImGuiLayer imgui;
  if (!imgui.init(*window, *renderer)) return 1;
  // hidden runs (tests, the console) never touch R's saved window layout
  ImGui::GetIO().IniFilename = opt.frames > 0 || opt.hidden ? nullptr : "imgui.ini";
  if (splashScreen) splashScreen->show("エディターの準備…", 0.45f);


  // Which project: --project DIR, the starter project for tests, otherwise the project list.
  project::RecentProjects recent(opt.recentFile.empty() ? project::RecentProjects::defaultFile() : fs::path(opt.recentFile));
  std::optional<project::Project> chosen;
  if (!opt.project.empty()) {
    std::string error;
    chosen = project::loadProject(fs::absolute(opt.project), &error);
    if (!chosen) {
      std::fprintf(stderr, "%s\n", error.c_str());
      return 1;
    }
  } else if (!opt.freshProject.empty()) {
    // an empty project made new each run, so a test that writes files never touches a real one
    const fs::path dir = fs::temp_directory_path() / "devibe_test_projects" / fs::path(opt.freshProject).filename();
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::string error;
    chosen = project::createProject(dir, opt.freshProject, DEVIBE_VERSION, &error);
    if (!chosen) {
      std::fprintf(stderr, "%s\n", error.c_str());
      return 1;
    }
  } else if (opt.panelsDemo) {
    // a fresh project, so the test never writes into a real one
    const fs::path dir = fs::temp_directory_path() / "devibe_panels_demo" / "PanelsDemo";
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::string error;
    chosen = project::createProject(dir, "Panels demo", DEVIBE_VERSION, &error);
    if (!chosen) {
      std::fprintf(stderr, "%s\n", error.c_str());
      return 1;
    }
  } else if (opt.projectBrowserShot.empty() && (opt.frames > 0 || opt.hidden || !opt.scene.empty())) {
    chosen = project::loadProject(root / "projects" / "starter");
  }
  bool firstWindow = true;
  for (;;) {
    if (splashScreen) {
      // keep the logo up for a moment, so it does not just flash by
      while (window->timeSeconds() - startTime < 1.2 && !window->shouldClose()) {
        const float t = static_cast<float>((window->timeSeconds() - startTime) / 1.2);
        splashScreen->show("準備ができました", 0.45f + 0.55f * std::min(1.0f, t));
      }
      splashScreen.reset();
    }
    if (firstWindow && splash) {
      // turn the splash into the editor window
      window->setDecorated(true);
      window->setSize(1280, 720);
      window->centerOnScreen();
      window->focus();
    }
    firstWindow = false;
    if (!chosen) {
      if (opt.projectBrowserShot.empty()) {
        chosen = runProjectBrowser(*window, *renderer, imgui, recent, root);
      } else {
        runProjectBrowser(*window, *renderer, imgui, recent, root, opt.projectBrowserShot);
        return 0;
      }
      if (!chosen) return 0;  // the window was closed
    }
    if (!opt.hidden || !opt.recentFile.empty()) {  // hidden runs (tests, the console) keep R's recent list as it is
      recent.touch(*chosen, std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::system_clock::now().time_since_epoch()).count());
      recent.save();
    }
    window->setTitle((title + "  -  " + chosen->name).c_str());
    std::printf("Devibe Engine %s started in %.2f s (project %s)\n", DEVIBE_VERSION,
                window->timeSeconds() - startTime, toUtf8String(chosen->dir).c_str());
    const int result = runEditor(opt, *window, *renderer, imgui, root, *chosen);
    if (result != kSwitchProject) return result;
    chosen.reset();
    window->setTitle(title.c_str());
  }
}
