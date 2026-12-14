#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "devibe/canvas/font.h"

namespace devibe::canvas {

struct FontAtlas::FontData {
  std::vector<unsigned char> bytes;
  stbtt_fontinfo info{};
  int ascent = 0, descent = 0, lineGap = 0;
};

FontAtlas::FontAtlas() : pixels_(static_cast<std::size_t>(kSize) * kSize * 4, 0) { clear(); }
FontAtlas::~FontAtlas() = default;

bool FontAtlas::loadFile(const std::string& path, int index) {
  std::ifstream f(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
  if (!f) return false;
  auto data = std::make_unique<FontData>();
  data->bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  const int offset = stbtt_GetFontOffsetForIndex(data->bytes.data(), index);
  if (offset < 0 || !stbtt_InitFont(&data->info, data->bytes.data(), offset)) return false;
  stbtt_GetFontVMetrics(&data->info, &data->ascent, &data->descent, &data->lineGap);
  font_ = std::move(data);
  glyphs_.clear();
  clear();
  ++generation_;
  return true;
}

bool FontAtlas::loadSystemFont() {
  const char* candidates[] = {
#if defined(_WIN32)
      "C:/Windows/Fonts/meiryo.ttc", "C:/Windows/Fonts/YuGothM.ttc", "C:/Windows/Fonts/msgothic.ttc",
      "C:/Windows/Fonts/segoeui.ttf",
#elif defined(__APPLE__)
      "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc", "/System/Library/Fonts/Hiragino Sans GB.ttc",
      "/System/Library/Fonts/Helvetica.ttc",
#else
      "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
#endif
  };
  for (const char* c : candidates) {
    if (loadFile(c)) return true;
  }
  return false;
}

void FontAtlas::clear() {
  std::fill(pixels_.begin(), pixels_.end(), std::uint8_t{0});
  // one solid white pixel block at the top left (handy for solid shapes)
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 2; ++x)
      for (int c = 0; c < 4; ++c) pixels_[(static_cast<std::size_t>(y) * kSize + x) * 4 + c] = 255;
  glyphs_.clear();
  penX_ = 4;
  penY_ = 1;
  rowHeight_ = 2;
  dirtyX0_ = 0;
  dirtyY0_ = 0;
  dirtyX1_ = kSize;
  dirtyY1_ = kSize;
}

void FontAtlas::newFrame() {
  if (!overflow_) return;
  overflow_ = false;
  clear();
  ++generation_;
}

float FontAtlas::ascent(int pixelSize) const {
  if (!font_) return pixelSize * 0.8f;
  return font_->ascent * stbtt_ScaleForPixelHeight(&font_->info, static_cast<float>(pixelSize));
}

float FontAtlas::lineHeight(int pixelSize) const {
  if (!font_) return static_cast<float>(pixelSize);
  const float s = stbtt_ScaleForPixelHeight(&font_->info, static_cast<float>(pixelSize));
  return (font_->ascent - font_->descent + font_->lineGap) * s;
}

const Glyph& FontAtlas::glyph(char32_t cp, int pixelSize) {
  pixelSize = std::clamp(pixelSize, 4, 200);
  const std::uint64_t key = (static_cast<std::uint64_t>(pixelSize) << 32) | cp;
  if (auto it = glyphs_.find(key); it != glyphs_.end()) return it->second;
  if (!font_) {
    missing_ = Glyph{};
    missing_.advance = pixelSize * 0.5f;
    return missing_;
  }
  const float scale = stbtt_ScaleForPixelHeight(&font_->info, static_cast<float>(pixelSize));
  int index = stbtt_FindGlyphIndex(&font_->info, static_cast<int>(cp));
  if (index == 0 && cp != U' ') index = stbtt_FindGlyphIndex(&font_->info, 0x25A1);  // □ for missing letters
  int advance = 0, lsb = 0;
  stbtt_GetGlyphHMetrics(&font_->info, index, &advance, &lsb);
  int x0, y0, x1, y1;
  stbtt_GetGlyphBitmapBox(&font_->info, index, scale, scale, &x0, &y0, &x1, &y1);
  Glyph g;
  g.advance = advance * scale;
  const int w = x1 - x0, h = y1 - y0;
  if (w > 0 && h > 0) {
    if (penX_ + w + 1 > kSize) {
      penX_ = 1;
      penY_ += rowHeight_ + 1;
      rowHeight_ = 0;
    }
    if (penY_ + h + 1 > kSize) {
      overflow_ = true;  // start over at the next frame; draw nothing for now
      missing_ = g;
      return missing_;
    }
    std::vector<unsigned char> bitmap(static_cast<std::size_t>(w) * h);
    stbtt_MakeGlyphBitmap(&font_->info, bitmap.data(), w, h, w, scale, scale, index);
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const std::uint8_t a = bitmap[static_cast<std::size_t>(y) * w + x];
        std::uint8_t* p = &pixels_[(static_cast<std::size_t>(penY_ + y) * kSize + penX_ + x) * 4];
        p[0] = p[1] = p[2] = p[3] = a;
      }
    }
    g.offset = {static_cast<float>(x0), static_cast<float>(y0)};
    g.size = {static_cast<float>(w), static_cast<float>(h)};
    g.uv0 = {static_cast<float>(penX_) / kSize, static_cast<float>(penY_) / kSize};
    g.uv1 = {static_cast<float>(penX_ + w) / kSize, static_cast<float>(penY_ + h) / kSize};
    dirtyX0_ = std::min(dirtyX0_, penX_);
    dirtyY0_ = std::min(dirtyY0_, penY_);
    dirtyX1_ = std::max(dirtyX1_, penX_ + w);
    dirtyY1_ = std::max(dirtyY1_, penY_ + h);
    penX_ += w + 1;
    rowHeight_ = std::max(rowHeight_, h);
  }
  return glyphs_.emplace(key, g).first->second;
}

float FontAtlas::measure(std::string_view utf8, int pixelSize) {
  float w = 0.0f;
  for (char32_t c : utf8ToUtf32(utf8)) w += glyph(c, pixelSize).advance;
  return w;
}

bool FontAtlas::takeDirty(int& x, int& y, int& w, int& h) {
  if (dirtyX1_ <= dirtyX0_ || dirtyY1_ <= dirtyY0_) return false;
  x = dirtyX0_;
  y = dirtyY0_;
  w = dirtyX1_ - dirtyX0_;
  h = dirtyY1_ - dirtyY0_;
  dirtyX0_ = dirtyY0_ = kSize;
  dirtyX1_ = dirtyY1_ = 0;
  return true;
}

std::u32string utf8ToUtf32(std::string_view s) {
  std::u32string out;
  for (std::size_t i = 0; i < s.size();) {
    const auto c = static_cast<unsigned char>(s[i]);
    int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (n == 0 || i + n > s.size()) {
      out += U'\uFFFD';
      ++i;
      continue;
    }
    char32_t cp = n == 1 ? c : (c & (0xFF >> (n + 1)));
    bool ok = true;
    for (int k = 1; k < n; ++k) {
      const auto cc = static_cast<unsigned char>(s[i + k]);
      if ((cc >> 6) != 2) ok = false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    out += ok ? cp : U'\uFFFD';
    i += ok ? n : 1;
  }
  return out;
}

std::string utf32ToUtf8(std::u32string_view text) {
  std::string out;
  for (char32_t c : text) {
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (c < 0x800) {
      out += static_cast<char>(0xC0 | (c >> 6));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out += static_cast<char>(0xE0 | (c >> 12));
      out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (c >> 18));
      out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    }
  }
  return out;
}

}  // namespace devibe::canvas
