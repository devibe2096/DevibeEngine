#include "splash.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "devibe/canvas/font.h"
#include "devibe/core/image_io.h"
#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "devibe/version.h"

namespace devibe::app {

namespace {
std::uint32_t rgba(int r, int g, int b, int a = 255) {
  return static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8) | (static_cast<std::uint32_t>(b) << 16) |
         (static_cast<std::uint32_t>(a) << 24);
}

struct Quads {
  std::vector<render::Vertex2D> v;
  std::vector<std::uint32_t> i;
  void add(float x, float y, float w, float h, glm::vec2 uv0, glm::vec2 uv1, std::uint32_t color) {
    const auto base = static_cast<std::uint32_t>(v.size());
    v.push_back({{x, y}, {uv0.x, uv0.y}, color});
    v.push_back({{x + w, y}, {uv1.x, uv0.y}, color});
    v.push_back({{x + w, y + h}, {uv1.x, uv1.y}, color});
    v.push_back({{x, y + h}, {uv0.x, uv1.y}, color});
    for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) i.push_back(base + k);
  }
  void submit(render::Renderer& r, render::TextureHandle tex, bool alphaOnly = false) {
    if (i.empty()) return;
    render::OverlayBatch b;
    b.vertices = v;
    b.indices = i;
    b.texture = tex;
    b.alphaOnlyTexture = alphaOnly;
    r.submitOverlay(b);
  }
};
}  // namespace

struct Splash::Impl {
  platform::Window& window;
  render::Renderer& renderer;
  render::TextureHandle picture;
  int pictureW = 0, pictureH = 0;
  canvas::FontAtlas font;
  render::TextureHandle fontTexture;
  Impl(platform::Window& w, render::Renderer& r) : window(w), renderer(r) {}
};

Splash::Splash(platform::Window& window, render::Renderer& renderer, const std::filesystem::path& brandingDir)
    : impl_(std::make_unique<Impl>(window, renderer)) {
  std::vector<std::uint8_t> pixels;
  const std::u8string path = (brandingDir / "splash.png").u8string();
  if (loadImage(std::string(path.begin(), path.end()), impl_->pictureW, impl_->pictureH, pixels)) {
    render::TextureDesc d;
    d.width = impl_->pictureW;
    d.height = impl_->pictureH;
    d.rgba = pixels.data();
    d.pixelated = false;
    impl_->picture = renderer.createTexture(d);
  }
  impl_->font.loadSystemFont();
  std::vector<std::uint8_t> icon;
  int iw = 0, ih = 0;
  const std::u8string iconPath = (brandingDir / "icon.png").u8string();
  if (loadImage(std::string(iconPath.begin(), iconPath.end()), iw, ih, icon)) window.setIcon(iw, ih, icon.data());
}

Splash::~Splash() = default;

void Splash::show(const std::string& step, float progress) {
  impl_->window.pollEvents();
  draw(step, progress);
  impl_->window.swapBuffers();
}

std::vector<std::uint8_t> Splash::capture(const std::string& step, float progress) {
  draw(step, progress);
  return impl_->renderer.readPixels(impl_->window.framebufferWidth(), impl_->window.framebufferHeight());
}

void Splash::draw(const std::string& step, float progress) {
  Impl& m = *impl_;
  const float W = static_cast<float>(m.window.framebufferWidth());
  const float H = static_cast<float>(m.window.framebufferHeight());
  m.renderer.beginFrame(static_cast<int>(W), static_cast<int>(H), glm::vec4{0.086f, 0.106f, 0.173f, 1.0f});

  if (m.picture.valid()) {  // fill the window, keeping the picture's shape (cut the edges)
    const float s = std::max(W / static_cast<float>(m.pictureW), H / static_cast<float>(m.pictureH));
    const float w = m.pictureW * s, h = m.pictureH * s;
    Quads q;
    q.add((W - w) * 0.5f, (H - h) * 0.5f, w, h, {0, 0}, {1, 1}, rgba(255, 255, 255));
    q.submit(m.renderer, m.picture);
  }
  // progress bar along the bottom
  const float barH = std::max(3.0f, H * 0.012f);
  Quads bar;
  bar.add(0, H - barH, W, barH, {0, 0}, {1, 1}, rgba(255, 255, 255, 40));
  bar.add(0, H - barH, W * std::clamp(progress, 0.0f, 1.0f), barH, {0, 0}, {1, 1}, rgba(245, 166, 60));
  bar.submit(m.renderer, {});

  if (m.font.loaded()) {
    const int px = std::max(12, static_cast<int>(H * 0.045f));
    Quads text;
    auto write = [&](const std::string& s, float x, float baseline, int size, std::uint32_t color) {
      for (char32_t c : canvas::utf8ToUtf32(s)) {
        const canvas::Glyph& g = m.font.glyph(c, size);
        text.add(x + g.offset.x, baseline + g.offset.y, g.size.x, g.size.y, g.uv0, g.uv1, color);
        x += g.advance;
      }
    };
    const float baseline = H - barH - H * 0.04f;
    write(step, H * 0.04f, baseline, px, rgba(200, 208, 228));
    const std::string version = std::string("version ") + DEVIBE_VERSION;
    const int vpx = std::max(10, px * 4 / 5);
    write(version, W - H * 0.04f - m.font.measure(version, vpx), baseline, vpx, rgba(150, 160, 190));
    int x, y, w, h;
    if (!m.fontTexture.valid()) {
      render::TextureDesc d;
      d.width = d.height = canvas::FontAtlas::kSize;
      d.rgba = m.font.pixels().data();
      m.fontTexture = m.renderer.createTexture(d);
      m.font.takeDirty(x, y, w, h);
    } else if (m.font.takeDirty(x, y, w, h)) {
      m.renderer.updateTexture(m.fontTexture, 0, 0, canvas::FontAtlas::kSize, canvas::FontAtlas::kSize,
                               m.font.pixels().data());
    }
    text.submit(m.renderer, m.fontTexture, true);
  }
  m.renderer.endFrame();
}

}  // namespace devibe::app
