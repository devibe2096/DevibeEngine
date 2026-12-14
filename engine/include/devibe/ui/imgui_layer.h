#pragma once
// Dear ImGui setup for editor panels. Panels themselves just call ImGui:: functions;
// only this layer knows about the window system and graphics backend.

namespace devibe::platform {
class Window;
}
namespace devibe::render {
class Renderer;
}

namespace devibe::ui {

class ImGuiLayer {
 public:
  ImGuiLayer() = default;
  ~ImGuiLayer();
  ImGuiLayer(const ImGuiLayer&) = delete;
  ImGuiLayer& operator=(const ImGuiLayer&) = delete;

  bool init(platform::Window& window, render::Renderer& renderer);
  void beginFrame();
  void endFrame();  // draws the panels on top of the scene

  // True when a Japanese-capable font was found, so panels can show Japanese text.
  bool hasJapaneseFont() const { return japaneseFont_; }

 private:
  bool initialized_ = false;
  bool japaneseFont_ = false;
};

}  // namespace devibe::ui
