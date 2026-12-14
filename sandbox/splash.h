#pragma once
// The splash screen: the logo (branding/splash.png) and what is being loaded, shown in a
// small window without a title bar while the editor starts. Replace branding/splash.png to
// change the picture.

#include <filesystem>
#include <memory>
#include <cstdint>
#include <string>
#include <vector>

namespace devibe::platform {
class Window;
}
namespace devibe::render {
class Renderer;
}

namespace devibe::app {

class Splash {
 public:
  static constexpr int kWidth = 640;
  static constexpr int kHeight = 360;

  Splash(platform::Window& window, render::Renderer& renderer, const std::filesystem::path& brandingDir);
  ~Splash();
  // Draws one frame: the picture, a progress bar (0..1) and the step name.
  void show(const std::string& step, float progress);
  // Same picture, not shown: returned as RGBA (for tests and screenshots).
  std::vector<std::uint8_t> capture(const std::string& step, float progress);

 private:
  void draw(const std::string& step, float progress);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace devibe::app
