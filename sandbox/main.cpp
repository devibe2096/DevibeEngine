// Devibe Sandbox: first playable goal.
// Oblique top-down camera over a 3D ground, a paper-like character moved with the keyboard
// (diagonals included), and an ImGui panel to tweak things live.
//
// Command line (used by tests and screenshots):
//   --frames N          quit after N frames (fixed 1/60 s steps)
//   --hidden            no visible window
//   --demo              simulated keys: W+D (diagonal) for the first second
//   --selftest          check the demo result, exit code 1 on failure
//   --screenshot FILE   save the last frame as PNG

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include "devibe/core/ecs.h"
#include "devibe/core/image_io.h"
#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "devibe/scene/camera.h"
#include "devibe/scene/components.h"
#include "devibe/scene/procedural.h"
#include "devibe/scene/systems.h"
#include "devibe/ui/imgui_layer.h"

using namespace devibe;
using platform::Key;

namespace {

constexpr float kWorldHalf = 20.0f;  // ground is 40 m x 40 m
constexpr float kFixedDt = 1.0f / 60.0f;
constexpr int kDemoMoveFrames = 60;

struct Options {
  int frames = -1;
  bool hidden = false;
  bool demo = false;
  bool selftest = false;
  std::string screenshot;
};

Options parseOptions(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    if (!std::strcmp(a, "--frames") && i + 1 < argc) o.frames = std::atoi(argv[++i]);
    else if (!std::strcmp(a, "--hidden")) o.hidden = true;
    else if (!std::strcmp(a, "--demo")) o.demo = true;
    else if (!std::strcmp(a, "--selftest")) o.selftest = true;
    else if (!std::strcmp(a, "--screenshot") && i + 1 < argc) o.screenshot = argv[++i];
  }
  return o;
}

render::TextureHandle upload(render::Renderer& r, const scene::Image& img, bool repeat = false) {
  render::TextureDesc d;
  d.width = img.width;
  d.height = img.height;
  d.rgba = img.rgba.data();
  d.pixelated = true;
  d.repeat = repeat;
  return r.createTexture(d);
}

render::MeshHandle upload(render::Renderer& r, const scene::MeshData& m) {
  return r.createMesh(m.vertices, m.indices);
}

struct World {
  scene::SceneMeshes meshes;
  ecs::Entity player = ecs::kNullEntity;
};

World buildWorld(ecs::Registry& reg, render::Renderer& r) {
  World w;
  w.meshes.billboardQuad = upload(r, scene::makeBillboardQuad());
  w.meshes.groundQuad = upload(r, scene::makeGroundQuad());
  const auto groundTex = upload(r, scene::makeCheckerImage(), true);
  const auto characterTex = upload(r, scene::makePaperCharacterImage());
  const auto treeTex = upload(r, scene::makePaperTreeImage());
  const auto shadowTex = upload(r, scene::makeShadowImage());

  // Ground: 40 m square, one checker cell per meter.
  const ecs::Entity ground = reg.create();
  reg.emplace<scene::StaticMesh>(
      ground, w.meshes.groundQuad, groundTex,
      glm::scale(glm::mat4{1.0f}, glm::vec3{kWorldHalf * 2.0f, 1.0f, kWorldHalf * 2.0f}),
      glm::vec2{kWorldHalf, kWorldHalf}, glm::vec4{1.0f});

  // Paper trees scattered with a fixed seed (same layout every run).
  std::uint32_t seed = 12345;
  auto rnd = [&seed]() {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24);
  };
  for (int placed = 0; placed < 30;) {
    const glm::vec3 p{(rnd() * 2.0f - 1.0f) * 18.0f, 0.0f, (rnd() * 2.0f - 1.0f) * 18.0f};
    if (glm::length(p) < 4.0f) continue;
    const float s = 0.8f + rnd() * 0.6f;
    const ecs::Entity tree = reg.create();
    reg.emplace<scene::Transform>(tree, p);
    reg.emplace<scene::Billboard>(tree, treeTex, glm::vec2{1.6f, 2.4f} * s);
    reg.emplace<scene::GroundShadow>(tree, shadowTex, 0.75f * s);
    ++placed;
  }

  // The player: a paper cut-out person.
  w.player = reg.create();
  reg.emplace<scene::Transform>(w.player, glm::vec3{0.0f});
  reg.emplace<scene::Velocity>(w.player);
  reg.emplace<scene::PlayerControl>(w.player);
  scene::Billboard body{characterTex, {1.0f, 1.5f}};
  body.faceMovement = true;
  body.hopHeight = 0.12f;
  reg.emplace<scene::Billboard>(w.player, body);
  reg.emplace<scene::GroundShadow>(w.player, shadowTex, 0.45f);
  return w;
}

struct PanelState {
  bool visible = true;
  float followSharpness = 8.0f;
  float rotateSpeedDeg = 90.0f;
};

void drawPanel(PanelState& ps, bool ja, scene::OrbitCamera& cam, ecs::Registry& reg,
               ecs::Entity player, const render::Renderer& renderer) {
  auto T = [ja](const char* jp, const char* en) { return ja ? jp : en; };
  ImGui::SetNextWindowPos(ImVec2{12, 12}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2{340, 0}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(T("Devibe Engine 設定", "Devibe Engine"), &ps.visible)) {
    ImGui::End();
    return;
  }
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::Text("%.0f FPS (%.2f ms)", io.Framerate, 1000.0f / (io.Framerate > 0 ? io.Framerate : 1));
  ImGui::Text("%s: %s / %s: %u", T("描画", "Renderer"), renderer.backendName(),
              T("描画回数", "Draw calls"), renderer.drawCallsLastFrame());
  ImGui::Text("%s: %zu", T("エンティティ数", "Entities"), reg.aliveCount());

  if (ImGui::CollapsingHeader(T("プレイヤー", "Player"), ImGuiTreeNodeFlags_DefaultOpen)) {
    auto& t = reg.get<scene::Transform>(player);
    auto& pc = reg.get<scene::PlayerControl>(player);
    ImGui::Text("%s: (%.2f, %.2f)", T("位置 X,Z", "Position X,Z"), t.position.x, t.position.z);
    ImGui::SliderFloat(T("歩く速さ", "Walk speed"), &pc.speed, 1.0f, 15.0f, "%.1f m/s");
    ImGui::SliderFloat(T("走る倍率", "Run x"), &pc.runMultiplier, 1.0f, 3.0f, "%.1f");
    if (ImGui::Button(T("中央に戻す", "Back to center"))) t.position = glm::vec3{0.0f};
  }

  if (ImGui::CollapsingHeader(T("カメラ", "Camera"), ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::SliderFloat(T("向き", "Yaw"), &cam.yawDeg, -180.0f, 180.0f, "%.0f deg");
    ImGui::SliderFloat(T("見下ろす角度", "Pitch"), &cam.pitchDeg, 15.0f, 89.0f, "%.0f deg");
    ImGui::SliderFloat(T("距離", "Distance"), &cam.distance, 4.0f, 40.0f, "%.1f m");
    ImGui::Checkbox(T("平行投影（遠近なし）", "Orthographic"), &cam.orthographic);
    if (cam.orthographic) {
      ImGui::SliderFloat(T("映す高さ", "Ortho height"), &cam.orthoHeight, 4.0f, 40.0f, "%.1f m");
    } else {
      ImGui::SliderFloat(T("画角", "FOV"), &cam.fovDeg, 15.0f, 90.0f, "%.0f deg");
    }
    ImGui::SliderFloat(T("追従の速さ", "Follow"), &ps.followSharpness, 1.0f, 30.0f, "%.1f");
    ImGui::SliderFloat(T("回転の速さ", "Rotate speed"), &ps.rotateSpeedDeg, 30.0f, 360.0f, "%.0f deg/s");
    if (ImGui::Button(T("カメラを初期値に", "Reset camera"))) {
      const glm::vec3 target = cam.target;
      cam = scene::OrbitCamera{};
      cam.target = target;
    }
  }

  if (ImGui::CollapsingHeader(T("操作", "Controls"), ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::TextUnformatted(T("WASD / 矢印: 移動（2つ同時押しで斜め）", "WASD / arrows: move (two keys = diagonal)"));
    ImGui::TextUnformatted(T("Shift: 走る", "Shift: run"));
    ImGui::TextUnformatted(T("Q / E: カメラを回す", "Q / E: rotate camera"));
    ImGui::TextUnformatted(T("マウスホイール: ズーム", "Mouse wheel: zoom"));
    ImGui::TextUnformatted(T("F1: このパネルの表示切替 / Esc: 終了", "F1: toggle panel / Esc: quit"));
  }
  ImGui::End();
}

}  // namespace

int main(int argc, char** argv) {
  const Options opt = parseOptions(argc, argv);

  platform::WindowDesc wd;
  wd.title = "Devibe Engine";
  wd.visible = !opt.hidden;
  wd.vsync = opt.frames < 0;
  auto window = platform::Window::create(wd);
  if (!window) {
    std::fprintf(stderr, "Could not open a window (OpenGL 3.3 needed).\n");
    return 1;
  }
  auto renderer = render::createOpenGLRenderer();
  if (!renderer->init(*window)) return 1;
  ui::ImGuiLayer imgui;
  if (!imgui.init(*window, *renderer)) return 1;

  ecs::Registry reg;
  const World world = buildWorld(reg, *renderer);
  scene::OrbitCamera camera;
  camera.target = reg.get<scene::Transform>(world.player).position;
  PanelState panel;

  const float startYaw = camera.yawDeg;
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

    const double now = window->timeSeconds();
    float dt = opt.frames > 0 ? kFixedDt : static_cast<float>(now - lastTime);
    dt = glm::clamp(dt, 0.0f, 0.1f);
    lastTime = now;

    const ImGuiIO& io = ImGui::GetIO();
    const bool keyboardForGame = opt.demo || !io.WantCaptureKeyboard;
    const bool mouseForGame = !io.WantCaptureMouse;

    if (keyboardForGame) {
      if (in.pressed(Key::Escape)) window->requestClose();
      if (in.pressed(Key::F1)) panel.visible = !panel.visible;
      if (in.down(Key::Q)) camera.yawDeg -= panel.rotateSpeedDeg * dt;
      if (in.down(Key::E)) camera.yawDeg += panel.rotateSpeedDeg * dt;
      if (camera.yawDeg > 180.0f) camera.yawDeg -= 360.0f;
      if (camera.yawDeg < -180.0f) camera.yawDeg += 360.0f;
    }
    if (mouseForGame && in.scrollY() != 0.0f) {
      const float zoom = std::pow(0.9f, in.scrollY());
      camera.distance = glm::clamp(camera.distance * zoom, 4.0f, 40.0f);
      camera.orthoHeight = glm::clamp(camera.orthoHeight * zoom, 4.0f, 40.0f);
    }

    scene::MoveInput move;
    if (keyboardForGame) {
      move.axis = scene::moveAxisFromKeys(in.down(Key::W) || in.down(Key::Up),
                                          in.down(Key::S) || in.down(Key::Down),
                                          in.down(Key::A) || in.down(Key::Left),
                                          in.down(Key::D) || in.down(Key::Right));
      move.run = in.down(Key::LeftShift);
    }

    scene::playerControlSystem(reg, move, camera.yawDeg);
    scene::movementSystem(reg, dt, kWorldHalf - 0.5f);
    scene::billboardAnimationSystem(reg, camera.yawDeg, dt);
    camera.target = scene::smoothFollow(camera.target, reg.get<scene::Transform>(world.player).position,
                                        panel.followSharpness, dt);

    const int fbw = window->framebufferWidth();
    const int fbh = window->framebufferHeight();
    if (fbw > 0 && fbh > 0) {
      const float aspect = static_cast<float>(fbw) / static_cast<float>(fbh);
      renderer->beginFrame(fbw, fbh, glm::vec4{0.66f, 0.80f, 0.92f, 1.0f});
      renderer->setViewProjection(camera.projection(aspect) * camera.view());
      scene::renderSceneSystem(reg, *renderer, camera, world.meshes);
      renderer->endFrame();

      imgui.beginFrame();
      if (panel.visible) drawPanel(panel, imgui.hasJapaneseFont(), camera, reg, world.player, *renderer);
      imgui.endFrame();

      const bool lastFrame = opt.frames > 0 && frame + 1 >= opt.frames;
      if (lastFrame && !opt.screenshot.empty()) {
        const auto pixels = renderer->readPixels(fbw, fbh);
        if (writePng(opt.screenshot, fbw, fbh, pixels)) {
          std::printf("Screenshot saved: %s\n", opt.screenshot.c_str());
        } else {
          std::fprintf(stderr, "Could not save screenshot: %s\n", opt.screenshot.c_str());
        }
      }
    }
    window->swapBuffers();

    ++frame;
    if (opt.frames > 0 && frame >= opt.frames) break;
  }

  if (opt.selftest) {
    // After 1 s of W+D at 5 m/s the player must be 5 m away, exactly between
    // "up on screen" and "right on screen" (a true diagonal, not faster than straight).
    const glm::vec3 pos = reg.get<scene::Transform>(world.player).position;
    const glm::vec3 expectedDir =
        glm::normalize(scene::groundForward(startYaw) + scene::groundRight(startYaw));
    const float expectedDist = reg.get<scene::PlayerControl>(world.player).speed *
                               kDemoMoveFrames * kFixedDt;
    const glm::vec3 expected = expectedDir * expectedDist;
    const bool posOk = glm::length(pos - expected) < 0.05f;
    const bool facingOk = !reg.get<scene::Billboard>(world.player).flipX;
    const bool drewOk = renderer->drawCallsLastFrame() > 0;
    std::printf("selftest: player at (%.3f, %.3f), expected (%.3f, %.3f) -> %s\n", pos.x, pos.z,
                expected.x, expected.z, posOk ? "OK" : "NG");
    std::printf("selftest: facing right -> %s, draw calls %u -> %s\n", facingOk ? "OK" : "NG",
                renderer->drawCallsLastFrame(), drewOk ? "OK" : "NG");
    if (!(posOk && facingOk && drewOk)) return 1;
  }
  return 0;
}
