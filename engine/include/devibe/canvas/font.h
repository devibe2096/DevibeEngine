#pragma once
// Text for the UI layer: a TrueType font whose letters are drawn into one picture
// (the "atlas") the first time they are used. Works for Japanese without a fixed glyph list.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

namespace devibe::canvas {

struct Glyph {
  glm::vec2 offset{0.0f};  // from the pen position (on the baseline) to the top left of the picture
  glm::vec2 size{0.0f};    // picture size in pixels
  glm::vec2 uv0{0.0f}, uv1{0.0f};
  float advance = 0.0f;    // how far the pen moves
};

class FontAtlas {
 public:
  static constexpr int kSize = 1024;

  FontAtlas();
  ~FontAtlas();
  FontAtlas(const FontAtlas&) = delete;
  FontAtlas& operator=(const FontAtlas&) = delete;

  // A .ttf / .otf / .ttc file (UTF-8 path). index = which font inside a .ttc.
  bool loadFile(const std::string& path, int index = 0);
  // A Japanese-capable font of the operating system. Returns false if none is found.
  bool loadSystemFont();
  bool loaded() const { return font_ != nullptr; }

  // Size is the line height in pixels (like CSS font-size).
  const Glyph& glyph(char32_t codepoint, int pixelSize);
  float measure(std::string_view utf8, int pixelSize);
  float ascent(int pixelSize) const;
  float lineHeight(int pixelSize) const;

  // RGBA picture of all letters so far (white, alpha in every channel).
  const std::vector<std::uint8_t>& pixels() const { return pixels_; }
  // Area changed since the last call (w = 0: nothing). The renderer uploads only that.
  bool takeDirty(int& x, int& y, int& w, int& h);
  // Bumped when the atlas was full and had to start over: cached UVs are no longer valid.
  int generation() const { return generation_; }
  // Start of a frame: if the atlas overflowed during the last frame, start over now.
  void newFrame();

 private:
  struct FontData;
  std::unique_ptr<FontData> font_;
  std::vector<std::uint8_t> pixels_;
  std::unordered_map<std::uint64_t, Glyph> glyphs_;
  int penX_ = 1, penY_ = 1, rowHeight_ = 0;
  int dirtyX0_ = kSize, dirtyY0_ = kSize, dirtyX1_ = 0, dirtyY1_ = 0;
  bool overflow_ = false;
  int generation_ = 0;
  Glyph missing_;
  void clear();
};

// UTF-8 -> code points (bad bytes become U+FFFD).
std::u32string utf8ToUtf32(std::string_view text);
std::string utf32ToUtf8(std::u32string_view text);

}  // namespace devibe::canvas
