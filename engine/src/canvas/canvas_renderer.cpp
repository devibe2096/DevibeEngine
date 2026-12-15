// Sends UI layers to the renderer: font atlas and images become textures there.
#define _CRT_SECURE_NO_WARNINGS
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_TGA
#include <stb_image.h>

#include <algorithm>
#include <filesystem>

#include "devibe/canvas/canvas.h"
#include "devibe/canvas/font.h"

namespace devibe::canvas {

CanvasRenderer::CanvasRenderer(render::Renderer& renderer, std::string imageRoot)
    : renderer_(renderer), imageRoot_(std::move(imageRoot)) {}

render::TextureHandle CanvasRenderer::image(const std::string& source) {
  if (auto it = images_.find(source); it != images_.end()) return it->second;
  namespace fs = std::filesystem;
  fs::path p = fs::path(std::u8string(source.begin(), source.end()));
  if (p.is_relative() && !imageRoot_.empty()) p = fs::path(std::u8string(imageRoot_.begin(), imageRoot_.end())) / p;
  render::TextureHandle handle;
  int w = 0, h = 0, n = 0;
#if defined(_WIN32)
  FILE* f = _wfopen(p.wstring().c_str(), L"rb");
#else
  FILE* f = std::fopen(p.string().c_str(), "rb");
#endif
  if (f) {
    if (stbi_uc* data = stbi_load_from_file(f, &w, &h, &n, 4)) {
      render::TextureDesc d;
      d.width = w;
      d.height = h;
      d.rgba = data;
      d.pixelated = false;
      handle = renderer_.createTexture(d);
      stbi_image_free(data);
    }
    std::fclose(f);
  }
  images_[source] = handle;  // remember failures too (drawn as nothing)
  return handle;
}

void CanvasRenderer::draw(const std::vector<CanvasLayer*>& layersIn, const ComponentCatalog& catalog, FontAtlas& font) {
  font.newFrame();
  std::vector<CanvasLayer*> layers = layersIn;
  std::stable_sort(layers.begin(), layers.end(), [](const CanvasLayer* a, const CanvasLayer* b) { return a->layer < b->layer; });
  list_.clear();
  for (const CanvasLayer* l : layers) {
    if (l && l->visible) l->buildDrawList(list_, catalog, font);
  }
  submit(list_, font);
}

void CanvasRenderer::submit(const DrawList& list, FontAtlas& font) {
  if (!fontTexture_.valid()) {
    render::TextureDesc d;
    d.width = FontAtlas::kSize;
    d.height = FontAtlas::kSize;
    d.rgba = font.pixels().data();
    d.pixelated = true;
    fontTexture_ = renderer_.createTexture(d);
    int x, y, w, h;
    font.takeDirty(x, y, w, h);
  } else {
    int x, y, w, h;
    if (font.takeDirty(x, y, w, h)) {
      std::vector<std::uint8_t> part(static_cast<std::size_t>(w) * h * 4);
      for (int row = 0; row < h; ++row) {
        const std::uint8_t* src = font.pixels().data() + (static_cast<std::size_t>(y + row) * FontAtlas::kSize + x) * 4;
        std::copy(src, src + static_cast<std::size_t>(w) * 4, part.data() + static_cast<std::size_t>(row) * w * 4);
      }
      renderer_.updateTexture(fontTexture_, x, y, w, h, part.data());
    }
  }
  for (const DrawCommand& c : list.commands) {
    render::OverlayBatch b;
    b.vertices = list.vertices;
    b.indices = std::span<const std::uint32_t>(list.indices).subspan(c.firstIndex, c.indexCount);
    b.clip = c.clip;
    if (c.source == DrawCommand::Source::Font) b.texture = fontTexture_;
    if (c.source == DrawCommand::Source::Image) {
      b.texture = image(c.image);
      if (!b.texture.valid()) continue;
    }
    if (!c.material.empty() && materialResolver_) {
      b.material = materialResolver_(c.material);
      b.materialSpace = c.toCanvas;
    }
    renderer_.submitOverlay(b);
  }
}

}  // namespace devibe::canvas
