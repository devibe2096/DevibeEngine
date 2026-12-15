#define _CRT_SECURE_NO_WARNINGS
#include "player.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <imgui.h>

#include "../editor.h"
#include "../modules.h"
#include "../os_open.h"
#include "devibe/core/image_io.h"
#include "devibe/packaging/settings.h"
#include "devibe/platform/window.h"
#include "devibe/project/project.h"
#include "devibe/render/renderer.h"
#include "devibe/ui/imgui_layer.h"
#include "devibe/version.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace devibe::app {

namespace {

namespace fs = std::filesystem;
using platform::Key;

struct PlayerOptions {
  bool hidden = false, selftest = false, windowed = false, fullscreen = false;
  int frames = -1;
  std::string screenshot;
};

PlayerOptions parse(int argc, char** argv) {
  PlayerOptions o;
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (!std::strcmp(a, "--hidden")) o.hidden = true;
    else if (!std::strcmp(a, "--selftest")) o.selftest = true;
    else if (!std::strcmp(a, "--windowed")) o.windowed = true;
    else if (!std::strcmp(a, "--fullscreen")) o.fullscreen = true;
    else if (!std::strcmp(a, "--frames")) o.frames = std::atoi(next().c_str());
    else if (!std::strcmp(a, "--screenshot")) o.screenshot = next();
  }
  return o;
}

// Where a player's PC lets a game write: %LOCALAPPDATA%\<game> (the game's own folder may be
// read-only, e.g. under Program Files or in a Steam library).
fs::path userFolder(const std::string& saveFolder) {
#ifdef _WIN32
  if (const wchar_t* local = _wgetenv(L"LOCALAPPDATA"); local && *local) return fs::path(local) / packaging::pathFromUtf8(saveFolder);
#else
  if (const char* home = std::getenv("HOME"); home && *home) return fs::path(home) / ".local" / "share" / packaging::pathFromUtf8(saveFolder);
#endif
  std::error_code ec;
  return fs::temp_directory_path(ec) / packaging::pathFromUtf8(saveFolder);
}

// Something a player must see: a message window (unless started hidden by a test) and the log.
int fatal(const PlayerOptions& opt, const std::string& title, const std::string& text) {
  std::fprintf(stderr, "%s: %s\n", title.c_str(), text.c_str());
  std::fflush(stderr);
#ifdef _WIN32
  if (!opt.hidden) {
    auto wide = [](const std::string& s) {
      const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
      std::wstring w(static_cast<std::size_t>(n > 0 ? n - 1 : 0), L'\0');
      if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
      return w;
    };
    MessageBoxW(nullptr, wide(text).c_str(), wide(title).c_str(), MB_OK | MB_ICONERROR);
  }
#else
  (void)opt;
#endif
  return 1;
}

}  // namespace

std::optional<int> runPackagedGame(int argc, char** argv) {
  const fs::path exe = currentExecutable();
  if (exe.empty()) return std::nullopt;
  const fs::path dir = exe.parent_path();
  std::error_code ec;
  if (!fs::is_regular_file(dir / packaging::kGameFile, ec)) return std::nullopt;  // the editor

  const PlayerOptions opt = parse(argc, argv);
  packaging::GameInfo game;
  std::string error;
  if (!packaging::loadGameInfo(dir / packaging::kGameFile, game, &error)) return fatal(opt, "起動できません", error);

  const fs::path user = userFolder(game.saveFolder);
  if (!opt.hidden) sendOutputToLogFileIfNoConsole(user / "logs" / "game.log");
  std::printf("%s %s (Devibe Engine %s)\n", game.name.c_str(), game.appVersion.c_str(), DEVIBE_VERSION);

  const bool timed = opt.frames >= 0;
  platform::WindowDesc wd;
  wd.title = game.name.c_str();
  wd.width = game.windowWidth;
  wd.height = game.windowHeight;
  wd.visible = !opt.hidden;
  wd.vsync = game.vsync && !timed && !opt.hidden;  // a hidden window with vsync can wait forever
  wd.centered = true;
  wd.resizable = game.resizable;
  auto window = platform::Window::create(wd);
  if (!window)
    return fatal(opt, game.name, "ウィンドウを開けませんでした。このゲームには OpenGL 3.3 に対応したグラフィック機能が必要です。"
                                 "グラフィックドライバーを新しくすると動くことがあります。");
  auto renderer = render::createOpenGLRenderer();
  if (!renderer->init(*window)) return fatal(opt, game.name, "描画の準備ができませんでした（OpenGL 3.3 が必要です）。");

  const fs::path dataDir = dir / packaging::pathFromUtf8(game.dataDir);
  {
    std::vector<std::uint8_t> icon;
    int w = 0, h = 0;
    if (loadImage(packaging::pathToUtf8(dataDir / packaging::kGameIconFile), w, h, icon)) window->setIcon(w, h, icon.data());
  }
  ui::ImGuiLayer imgui;
  if (!imgui.init(*window, *renderer)) return fatal(opt, game.name, "画面の準備ができませんでした。");
  ImGui::GetIO().IniFilename = nullptr;  // a game keeps no editor layout

  const auto project = project::loadProject(dataDir, &error);
  if (!project) return fatal(opt, game.name, "ゲームのデータを読めません: " + error);

  Editor editor(*window, *renderer, imgui, dir, *project);
  editor.setGameMode(true);
  sandbox_modules::audioInit(opt.hidden || timed, packaging::pathToUtf8(project->dir));
  const fs::path mainScene = project->path(project->mainScene);
  if (!fs::exists(mainScene, ec) || !editor.openScene(mainScene))
    return fatal(opt, game.name, "はじめのシーンを開けません: " + project->mainScene);
  editor.setMode(Mode::Play);
  if (!opt.hidden && !opt.windowed && (game.fullscreen || opt.fullscreen)) window->setFullscreen(true);
  std::printf("started in %.2f s (%s)\n", window->timeSeconds(), packaging::pathToUtf8(dir).c_str());
  std::fflush(stdout);

  constexpr float kFixedDt = 1.0f / 60.0f;
  double lastTime = window->timeSeconds();
  for (int frame = 0; !window->shouldClose(); ++frame) {
    window->pollEvents();
    platform::Input& in = window->input();
    if (!opt.hidden && (in.pressed(Key::F11) || (in.down(Key::LeftAlt) && in.pressed(Key::Enter))))
      window->setFullscreen(!window->fullscreen());

    const double now = window->timeSeconds();
    float dt = timed ? kFixedDt : static_cast<float>(now - lastTime);
    dt = glm::clamp(dt, 0.0f, 0.1f);
    lastTime = now;

    editor.update(dt);
    editor.render();
    imgui.beginFrame();
    editor.drawUi();  // nothing in a game; the frame keeps the input state the game's UI reads
    imgui.endFrame();

    const bool last = timed && frame + 1 >= opt.frames;
    if (last && !opt.screenshot.empty()) {
      const int w = window->framebufferWidth(), h = window->framebufferHeight();
      const bool saved = writePng(opt.screenshot, w, h, renderer->readPixels(w, h));
      std::printf("Screenshot %s: %s\n", saved ? "saved" : "failed", opt.screenshot.c_str());
    }
    window->swapBuffers();
    if (last) break;
  }

  sandbox_modules::audioStop();
  if (!opt.selftest) return 0;
  const bool ok = renderer->drawCallsLastFrame() > 0 && editor.mode() == Mode::Play;
  std::printf("selftest: game mode, draw calls %u -> %s\n", renderer->drawCallsLastFrame(), ok ? "OK" : "NG");
  std::fflush(stdout);
  return ok ? 0 : 1;
}

}  // namespace devibe::app
