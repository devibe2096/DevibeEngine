#pragma once
// Private to the breeding module: colors and the small drawing kit the lab's views use
// (round boxes, lines, aligned text, bars, creature portraits). The colors and sizes are the
// same as the Godot version's lab_style.gd.

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/breeding/creature_art.h"
#include "devibe/breeding/genetics.h"
#include "devibe/nodes/canvas_items.h"
#include "lab_layout.h"

namespace devibe::breeding::ui {

using Color = glm::vec4;
using layout::Rect;
inline constexpr float kTau = 6.28318530718f;

constexpr Color hex(std::uint32_t rgb, float a = 1.0f) {
  return {static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
          static_cast<float>(rgb & 0xFF) / 255.0f, a};
}
constexpr Color withAlpha(Color c, float a) { return {c.r, c.g, c.b, a}; }
inline Color lighten(Color c, float k) { return {c.r + (1.0f - c.r) * k, c.g + (1.0f - c.g) * k, c.b + (1.0f - c.b) * k, c.a}; }
inline Color darken(Color c, float k) { return {c.r * (1.0f - k), c.g * (1.0f - k), c.b * (1.0f - k), c.a}; }

inline constexpr Color kBg = hex(0x10151e), kBgTop = hex(0x172033);
inline constexpr Color kPanel = hex(0x19212e), kPanelHi = hex(0x222c3d), kPanelLo = hex(0x141b26);
inline constexpr Color kLine = hex(0x2e3a52), kText = hex(0xeaf0f8), kSub = hex(0x90a1b9), kDim = hex(0x5b6a82);
// parent A, parent B, child, a good change, a mutation: the same meaning everywhere on the screen
inline constexpr Color kColA = hex(0xff8a5c), kColB = hex(0x58b6ff), kColChild = hex(0xffd257);
inline constexpr Color kGood = hex(0x6fdc8c), kMut = hex(0xe070ff), kAccent = hex(0x5f7dff);
inline constexpr Color kInk = hex(0x14181f);  // dark text on a bright pill
inline constexpr Color kWhite{1.0f, 1.0f, 1.0f, 1.0f};
inline constexpr Color kGroupColors[kGroupCount] = {hex(0x7fd1a8), hex(0xffb454), hex(0xff8fb1), hex(0x8fa8ff)};
inline constexpr Color kTrialColors[kTrialCount] = {hex(0x7ccf6a), hex(0xffb24d), hex(0xa9c8ee), hex(0x8f7bff)};

// A font size here is the height of the letters' em box (like Godot). The painter wants the whole
// line height (ascent + descent), which is about this much bigger for the system fonts.
inline constexpr float kFontScale = 1.30f;

enum class Align { Left, Center, Right };

inline std::string fmt(const char* format, ...) {
  char buf[512];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buf, sizeof(buf), format, args);
  va_end(args);
  return buf;
}

inline float gf(const Creature& c, int gene) { return static_cast<float>(c.genes[static_cast<std::size_t>(gene)]); }

// Draws in the space of one view: (0, 0) = the view's top left corner on the lab screen.
struct Ui {
  nodes::CanvasPainter& p;
  const glm::mat3& xf;
  glm::vec2 o{0.0f};

  void rect(Rect r, Color c) const { p.rect(xf, {{r.x + o.x, r.y + o.y}, {r.w, r.h}}, c); }
  void poly(std::vector<glm::vec2> pts, Color c) const {
    for (glm::vec2& v : pts) v += o;
    p.polygon(xf, pts, c);
  }
  void roundRect(Rect r, Color c, float radius) const {
    if (r.w <= 0.0f || r.h <= 0.0f || c.a <= 0.0f) return;
    radius = std::min({radius, r.w * 0.5f, r.h * 0.5f});
    if (radius < 0.75f) {
      rect(r, c);
      return;
    }
    std::vector<glm::vec2> pts;
    const glm::vec2 centers[4] = {{r.right() - radius, r.y + radius},
                                  {r.right() - radius, r.bottom() - radius},
                                  {r.x + radius, r.bottom() - radius},
                                  {r.x + radius, r.y + radius}};
    const int steps = radius > 6.0f ? 6 : 4;
    for (int corner = 0; corner < 4; ++corner)
      for (int i = 0; i <= steps; ++i) {
        const float a = (static_cast<float>(corner) - 1.0f + static_cast<float>(i) / static_cast<float>(steps)) * kTau * 0.25f;
        pts.push_back(centers[corner] + glm::vec2{std::cos(a), std::sin(a)} * radius);
      }
    poly(std::move(pts), c);
  }
  // A rectangle with round corners. With a border: the border color first, the fill laid inside.
  void box(Rect r, Color c, float radius = 8.0f, Color border = Color{0.0f}, float borderW = 0.0f) const {
    if (borderW > 0.0f && border.a > 0.0f) {
      roundRect(r, border, radius);
      roundRect(r.grow(-borderW), withAlpha(c, 1.0f), std::max(0.0f, radius - borderW));
    } else {
      roundRect(r, c, radius);
    }
  }
  void ellipse(glm::vec2 c, float rx, float ry, Color col, int sides = 20) const {
    std::vector<glm::vec2> pts;
    for (int i = 0; i < sides; ++i) {
      const float a = kTau * static_cast<float>(i) / static_cast<float>(sides);
      pts.push_back(c + glm::vec2{std::cos(a) * rx, std::sin(a) * ry});
    }
    poly(std::move(pts), col);
  }
  void circle(glm::vec2 c, float r, Color col) const { ellipse(c, r, r, col, r > 8.0f ? 24 : 12); }
  void line(glm::vec2 a, glm::vec2 b, Color c, float w) const {
    const glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len <= 0.001f) return;
    const glm::vec2 n = glm::vec2{-d.y, d.x} / len * (w * 0.5f);
    poly({a - n, b - n, b + n, a + n}, c);
  }
  void polyline(const std::vector<glm::vec2>& pts, Color c, float w, bool roundJoints = true) const {
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) line(pts[i], pts[i + 1], c, w);
    if (roundJoints && w >= 2.0f)
      for (std::size_t i = 1; i + 1 < pts.size(); ++i) ellipse(pts[i], w * 0.5f, w * 0.5f, c, 8);
  }
  float textWidth(const std::string& s, float size) const { return p.measure(s, size * kFontScale).x; }
  // One line, top left at pos. With a width the text is centered / right aligned inside it.
  void text(glm::vec2 pos, const std::string& s, float size, Color c, bool bold = false, Align align = Align::Left,
            float width = -1.0f) const {
    if (s.empty()) return;
    float x = pos.x;
    if (align != Align::Left && width > 0.0f) {
      const float w = textWidth(s, size);
      x += align == Align::Center ? (width - w) * 0.5f : width - w;
    }
    const glm::vec2 at{x + o.x, pos.y + o.y};
    p.text(xf, at, s, size * kFontScale, c);
    // The font has one weight: big bold text is drawn twice, one window pixel apart. Small text stays
    // as it is (letters are placed on whole pixels, so a second copy would only smear it).
    if (bold && size >= 14.0f) {
      const float pixel = 1.0f / std::max(glm::length(glm::vec2((p.view() * xf)[0])), 1e-4f);
      p.text(xf, at + glm::vec2{pixel, 0.0f}, s, size * kFontScale, c);
    }
  }
  // Centered in `width`, with a dark edge (for names over the ranch, whose colors change).
  void textOutlined(glm::vec2 pos, const std::string& s, float size, Color c, Color outline, float width) const {
    const glm::vec2 at{pos.x + (width - textWidth(s, size)) * 0.5f, pos.y};
    static const glm::vec2 offsets[4] = {{-1.2f, 0.0f}, {1.2f, 0.0f}, {0.0f, -1.2f}, {0.0f, 1.2f}};
    for (glm::vec2 d : offsets) text(at + d, s, size, outline);
    text(at, s, size, c, true);
  }
  void bar(Rect r, float value, Color c, Color track = kPanelLo) const {
    box(r, track, r.h * 0.5f);
    const float w = r.w * std::clamp(value, 0.0f, 1.0f);
    if (w >= r.h) box({r.x, r.y, w, r.h}, c, r.h * 0.5f);
    else if (w > 0.5f) box({r.x, r.y, r.h, r.h}, withAlpha(c, c.a * w / r.h), r.h * 0.5f);
  }
  // Top color to bottom color, in bands (the painter has one color per shape).
  void vgrad(Rect r, Color top, Color bottom, int bands = 24) const {
    for (int i = 0; i < bands; ++i) {
      const float k0 = static_cast<float>(i) / static_cast<float>(bands);
      const float k = (static_cast<float>(i) + 0.5f) / static_cast<float>(bands);
      rect({r.x, r.y + r.h * k0, r.w, r.h / static_cast<float>(bands) + 0.5f}, glm::mix(top, bottom, k));
    }
  }
  void creature(const Creature& c, glm::vec2 pos, float scale, float t, float moving, int facing, float alpha = 1.0f) const {
    drawCreature(p, xf, c.genes, pos + o, scale, t + static_cast<float>(c.id) * 0.37f, moving, facing, alpha);
  }
  // A creature fitted into a box (by height and by width, so the face is never cut).
  void portrait(const Creature* c, Rect r, float t, float moving = 0.0f, float alpha = 1.0f) const {
    if (!c) return;
    const float s = std::min(r.h * 0.90f / creatureHeight(c->genes), r.w * 0.92f / creatureWidth(c->genes));
    const float cx = r.x + r.w * 0.5f + creatureCenterShift(c->genes) * s;
    creature(*c, {cx, r.bottom() - r.h * 0.06f}, s, t, moving, 1, alpha);
  }
  // A small label on a colored pill, centered on centerTop.x.
  void pill(glm::vec2 centerTop, const std::string& s, Color c, float size = 11.0f) const {
    const float w = textWidth(s, size) + 16.0f;
    box({centerTop.x - w * 0.5f, centerTop.y, w, 18.0f}, c, 9.0f);
    text({centerTop.x - w * 0.5f, centerTop.y + 2.0f}, s, size, kInk, true, Align::Center, w);
  }
};

}  // namespace devibe::breeding::ui
