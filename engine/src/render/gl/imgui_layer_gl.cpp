// Dear ImGui glue for the GLFW window + OpenGL backend.
// (Lives in render/gl because ImGui's drawing backend is graphics-API specific.)

#include <cstdio>
#include <filesystem>
#include <utility>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "devibe/ui/imgui_layer.h"

namespace devibe::ui {
namespace {

// Fonts that contain Japanese, tried in order (Windows, macOS, Linux).
constexpr const char* kJapaneseFonts[] = {
    "C:/Windows/Fonts/meiryo.ttc",
    "C:/Windows/Fonts/YuGothM.ttc",
    "C:/Windows/Fonts/msgothic.ttc",
    "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc",
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
};

void applyStyle() {
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowRounding = 6.0f;
  style.FrameRounding = 4.0f;
  style.GrabRounding = 4.0f;
  style.WindowBorderSize = 0.0f;
  style.Colors[ImGuiCol_WindowBg].w = 0.88f;
}

}  // namespace

ImGuiLayer::~ImGuiLayer() {
  if (!initialized_) return;
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
}

bool ImGuiLayer::init(platform::Window& window, render::Renderer& /*renderer*/) {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  applyStyle();

  for (const char* path : kJapaneseFonts) {
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::path(path), ec)) continue;
    if (io.Fonts->AddFontFromFileTTF(path, 18.0f)) {
      japaneseFont_ = true;
      break;
    }
  }
  if (!japaneseFont_) {
    io.Fonts->AddFontDefault();
    std::printf("[UI] No Japanese font found; panels use English.\n");
  }

  // Code font: a fixed-width Latin font, with a fixed-width Japanese font merged in for comments.
  const std::pair<const char*, const char*> codeFonts[] = {
      {"C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/msgothic.ttc"},
      {"/System/Library/Fonts/Menlo.ttc", "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc"},
      {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", nullptr},
  };
  for (const auto& [latin, japanese] : codeFonts) {
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::path(latin), ec)) continue;
    codeFont_ = io.Fonts->AddFontFromFileTTF(latin, 16.0f);
    if (codeFont_ && japanese && std::filesystem::exists(std::filesystem::path(japanese), ec)) {
      ImFontConfig merge;
      merge.MergeMode = true;
      io.Fonts->AddFontFromFileTTF(japanese, 16.0f, &merge);
    }
    if (codeFont_) break;
  }

  auto* glfwWindow = static_cast<GLFWwindow*>(window.nativeHandle());
  if (!ImGui_ImplGlfw_InitForOpenGL(glfwWindow, true)) return false;
  if (!ImGui_ImplOpenGL3_Init("#version 330 core")) return false;
  initialized_ = true;
  return true;
}

void ImGuiLayer::beginFrame() {
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();
}

void ImGuiLayer::endFrame() {
  ImGui::Render();
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

}  // namespace devibe::ui
