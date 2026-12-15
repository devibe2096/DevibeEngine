#include "stage_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "devibe/companion/text.h"

namespace devibe::companion {

using nodes::CanvasPainter;
using nodes::CanvasRect;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTau = 2.0f * kPi;
const glm::mat3 kId{1.0f};

glm::vec4 rgb(unsigned hex, float a = 1.0f) {
  return {static_cast<float>((hex >> 16) & 0xFF) / 255.0f, static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
          static_cast<float>(hex & 0xFF) / 255.0f, a};
}
glm::vec4 alpha(glm::vec4 c, float a) { return {c.r, c.g, c.b, a}; }
glm::vec4 mix(glm::vec4 a, glm::vec4 b, float t) { return a + (b - a) * std::clamp(t, 0.0f, 1.0f); }
glm::vec4 lighten(glm::vec4 c, float t) { return {c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a}; }

// The colors of the screen, in one place (the Godot version's KkStyle has the same ones).
const glm::vec4 kBgTop = rgb(0x0e1230), kBgBottom = rgb(0x2a1d42);
const glm::vec4 kPanel{0.075f, 0.09f, 0.185f, 0.80f};
const glm::vec4 kPanelSolid = rgb(0x141a33);
const glm::vec4 kBorder{1.0f, 1.0f, 1.0f, 0.08f};
// (dim and faint are a little lighter than in the Godot version: this font is thinner)
const glm::vec4 kText = rgb(0xf4eddc), kTextDim = rgb(0xc3c0dc), kTextFaint = rgb(0x9391b8);
const glm::vec4 kAmber = rgb(0xffc56e), kTeal = rgb(0x74d8c4), kRose = rgb(0xff8f9c), kLavender = rgb(0xb9a7ff);
const glm::vec4 kInk = rgb(0x2a1b24);
const glm::vec4 kTrack{1.0f, 1.0f, 1.0f, 0.07f};
const glm::vec4 kTraitColors[kTraitCount] = {rgb(0xff9fb5), rgb(0x7fd4ff), rgb(0x9be58a), rgb(0xffb35c), rgb(0xb9a7ff)};
const glm::vec4 kBodyWarm = rgb(0xffc46a), kBodyDim = rgb(0xd9a273), kBodyMid = rgb(0xffe0a0), kBodyCore = rgb(0xfff4d6);
const glm::vec4 kFaceInk = rgb(0x4a2c2a), kCheek = rgb(0xff8f8a);

// Text sizes (line heights in canvas units). Few sizes: every size is drawn into the font picture.
constexpr float kTextBig = 30.0f, kTextTitle = 27.0f, kTextButton = 24.0f, kTextBody = 21.0f, kTextSmall = 19.0f, kTextTiny = 17.0f;

// ---- shapes ----

struct Draw {
  CanvasPainter& p;

  void rect(const CanvasRect& r, glm::vec4 c) { p.rect(kId, r, c); }
  void poly(const std::vector<glm::vec2>& pts, glm::vec4 c) { p.polygon(kId, pts, c); }

  void circle(glm::vec2 center, float r, glm::vec4 c, int sides = 28) { ellipse(center, {r, r}, c, sides); }
  void ellipse(glm::vec2 center, glm::vec2 radii, glm::vec4 c, int sides = 32) {
    std::vector<glm::vec2> pts;
    pts.reserve(static_cast<std::size_t>(sides));
    for (int i = 0; i < sides; ++i) {
      const float a = kTau * static_cast<float>(i) / static_cast<float>(sides);
      pts.push_back(center + glm::vec2{std::cos(a) * radii.x, std::sin(a) * radii.y});
    }
    poly(pts, c);
  }
  // A shape seen whole from `center` (it may have dents): drawn as a fan around the center.
  void blob(glm::vec2 center, const std::vector<glm::vec2>& outline, glm::vec4 c) {
    std::vector<glm::vec2> pts;
    pts.reserve(outline.size() + 2);
    pts.push_back(center);
    pts.insert(pts.end(), outline.begin(), outline.end());
    pts.push_back(outline.front());
    poly(pts, c);
  }
  void roundRect(const CanvasRect& r, float radius, glm::vec4 c) {
    const float rad = std::min({radius, r.size.x * 0.5f, r.size.y * 0.5f});
    if (rad <= 0.5f) return rect(r, c);
    std::vector<glm::vec2> pts;
    const glm::vec2 corners[4] = {{r.pos.x + r.size.x - rad, r.pos.y + rad},
                                  {r.pos.x + r.size.x - rad, r.pos.y + r.size.y - rad},
                                  {r.pos.x + rad, r.pos.y + r.size.y - rad},
                                  {r.pos.x + rad, r.pos.y + rad}};
    for (int k = 0; k < 4; ++k) {
      for (int i = 0; i <= 6; ++i) {
        const float a = -kPi * 0.5f + kPi * 0.5f * (static_cast<float>(k) + static_cast<float>(i) / 6.0f);
        pts.push_back(corners[k] + glm::vec2{std::cos(a), std::sin(a)} * rad);
      }
    }
    poly(pts, c);
  }
  void line(glm::vec2 a, glm::vec2 b, float width, glm::vec4 c) {
    const glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f) return;
    const glm::vec2 n = glm::vec2{-d.y, d.x} / len * (width * 0.5f);
    poly({a - n, b - n, b + n, a + n}, c);
  }
  void polyline(const std::vector<glm::vec2>& pts, float width, glm::vec4 c, bool closed = false) {
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) line(pts[i], pts[i + 1], width, c);
    if (closed && pts.size() > 2) line(pts.back(), pts.front(), width, c);
  }
  void arc(glm::vec2 center, float r, float a0, float a1, float width, glm::vec4 c, int segments = 12) {
    std::vector<glm::vec2> pts;
    for (int i = 0; i <= segments; ++i) {
      const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(segments);
      pts.push_back(center + glm::vec2{std::cos(a), std::sin(a)} * r);
    }
    polyline(pts, width, c);
    circle(pts.front(), width * 0.5f, c, 8);
    circle(pts.back(), width * 0.5f, c, 8);
  }
  // A panel: a soft shadow, the fill, and a thin light edge.
  void panel(const CanvasRect& r, float radius, glm::vec4 fill, bool shadow = true, glm::vec4 edge = kBorder) {
    if (shadow) {
      for (int i = 3; i >= 1; --i) {
        const float g = static_cast<float>(i) * 4.0f;
        roundRect({r.pos + glm::vec2{-g, 6.0f - g}, r.size + glm::vec2{2.0f * g}}, radius + g, {0.0f, 0.0f, 0.0f, 0.06f});
      }
    }
    roundRect(r, radius, fill);
    if (edge.a > 0.0f) roundFrame(r, radius, edge, 1.2f);
  }
  void roundFrame(const CanvasRect& r, float radius, glm::vec4 c, float width) {
    const float rad = std::min({radius, r.size.x * 0.5f, r.size.y * 0.5f});
    std::vector<glm::vec2> pts;
    const glm::vec2 corners[4] = {{r.pos.x + r.size.x - rad, r.pos.y + rad},
                                  {r.pos.x + r.size.x - rad, r.pos.y + r.size.y - rad},
                                  {r.pos.x + rad, r.pos.y + r.size.y - rad},
                                  {r.pos.x + rad, r.pos.y + rad}};
    for (int k = 0; k < 4; ++k) {
      for (int i = 0; i <= 6; ++i) {
        const float a = -kPi * 0.5f + kPi * 0.5f * (static_cast<float>(k) + static_cast<float>(i) / 6.0f);
        pts.push_back(corners[k] + glm::vec2{std::cos(a), std::sin(a)} * rad);
      }
    }
    polyline(pts, width, c, true);
  }

  float width(const std::string& s, float size) { return p.measure(s, size).x; }
  void text(glm::vec2 at, const std::string& s, float size, glm::vec4 c) { p.text(kId, at, s, size, c); }
  void textRight(float right, float y, const std::string& s, float size, glm::vec4 c) { text({right - width(s, size), y}, s, size, c); }
  void textCenter(const CanvasRect& r, const std::string& s, float size, glm::vec4 c) {
    const glm::vec2 m = p.measure(s, size);
    text({r.pos.x + (r.size.x - m.x) * 0.5f, r.pos.y + (r.size.y - m.y) * 0.5f}, s, size, c);
  }
  // Cuts `s` so it fits `maxWidth`, ending in "…" when something was left out.
  std::string fit(const std::string& s, float size, float maxWidth) {
    if (width(s, size) <= maxWidth) return s;
    std::u32string cps = toCodepoints(s);
    while (!cps.empty() && width(toUtf8(cps) + "…", size) > maxWidth) cps.pop_back();
    return toUtf8(cps) + "…";
  }
  // Breaks `s` into lines that fit `maxWidth` (Japanese: a line may break between any two letters).
  std::vector<std::string> wrap(const std::string& s, float size, float maxWidth) {
    std::vector<std::string> lines;
    std::u32string line;
    for (char32_t c : toCodepoints(s)) {
      if (c == U'\n') {
        lines.push_back(toUtf8(line));
        line.clear();
        continue;
      }
      line.push_back(c);
      if (line.size() > 1 && width(toUtf8(line), size) > maxWidth) {
        line.pop_back();
        lines.push_back(toUtf8(line));
        line.assign(1, c);
      }
    }
    if (!line.empty()) lines.push_back(toUtf8(line));
    return lines;
  }

  void sparkle(glm::vec2 center, float r, glm::vec4 c) {
    std::vector<glm::vec2> pts{center};
    for (int i = 0; i <= 8; ++i) {
      const float a = kTau * static_cast<float>(i % 8) / 8.0f - kPi * 0.5f;
      pts.push_back(center + glm::vec2{std::cos(a), std::sin(a)} * (i % 2 == 0 ? r : r * 0.32f));
    }
    poly(pts, c);
  }
  void heart(glm::vec2 center, float size, glm::vec4 c) {
    if (c.a <= 0.01f) return;
    std::vector<glm::vec2> outline;
    for (int i = 0; i < 28; ++i) {
      const float t = kTau * static_cast<float>(i) / 28.0f;
      const float x = 16.0f * std::pow(std::sin(t), 3.0f);
      const float y = -(13.0f * std::cos(t) - 5.0f * std::cos(2.0f * t) - 2.0f * std::cos(3.0f * t) - std::cos(4.0f * t));
      outline.push_back(center + glm::vec2{x, y} * (size / 16.0f));
    }
    blob(center, outline, c);
  }
};

float frac(float v) { return v - std::floor(v); }

// ---- the room ----

std::vector<glm::vec2> archPoints(const CanvasRect& r, float arch) {
  std::vector<glm::vec2> pts;
  const glm::vec2 center{r.pos.x + arch, r.pos.y + arch};
  for (int i = 0; i <= 24; ++i) {
    const float a = kPi + kPi * static_cast<float>(i) / 24.0f;
    pts.push_back(center + glm::vec2{std::cos(a), std::sin(a)} * arch);
  }
  pts.push_back({r.pos.x + r.size.x, r.pos.y + r.size.y});
  pts.push_back({r.pos.x, r.pos.y + r.size.y});
  return pts;
}

bool insideArch(glm::vec2 p, const CanvasRect& r, float arch) {
  if (p.x < r.pos.x + 6.0f || p.x > r.pos.x + r.size.x - 6.0f || p.y < r.pos.y + 6.0f || p.y > r.pos.y + r.size.y - 6.0f) return false;
  if (p.y >= r.pos.y + arch) return true;
  return glm::distance(p, {r.pos.x + arch, r.pos.y + arch}) < arch - 6.0f;
}

void drawRoom(Draw& d, const StageView& v, const StageLayout& l) {
  const CanvasRect& s = l.stage;
  const float w = s.size.x, h = s.size.y;
  d.roundRect(s, 22.0f, {1.0f, 1.0f, 1.0f, 0.025f});
  d.roundFrame(s, 22.0f, kBorder, 1.2f);

  // the window: night sky, moon and stars
  const CanvasRect win{{s.pos.x + w * 0.07f, s.pos.y + h * 0.07f}, {w * 0.36f, h * 0.56f}};
  const float arch = win.size.x * 0.5f;
  const std::vector<glm::vec2> sky = archPoints(win, arch);
  d.blob({win.pos.x + arch, win.pos.y + arch}, sky, rgb(0x121a45));
  for (int i = 0; i < 5; ++i) {
    const float k = static_cast<float>(i) / 5.0f;
    d.rect({{win.pos.x, win.pos.y + arch + (win.size.y - arch) * k}, {win.size.x, (win.size.y - arch) / 5.0f + 1.0f}},
           mix(rgb(0x121a45), rgb(0x2a2a66), k));
  }
  const glm::vec2 moon = win.pos + glm::vec2{win.size.x * 0.66f, win.size.y * 0.30f};
  for (int i = 0; i < 4; ++i) d.circle(moon, 30.0f + static_cast<float>(i) * 12.0f, {1.0f, 0.95f, 0.8f, 0.05f});
  d.circle(moon, 24.0f, rgb(0xfff1c9));
  d.circle(moon + glm::vec2{9.0f, -6.0f}, 20.0f, rgb(0x161d4a));
  Rng stars(20261216);
  for (int i = 0; i < 26; ++i) {
    const glm::vec2 at = win.pos + glm::vec2{stars.next01() * win.size.x, stars.next01() * win.size.y * 0.9f};
    const float size = 0.9f + stars.next01() * 1.2f;
    const float phase = stars.next01() * kTau;
    if (!insideArch(at, win, arch) || glm::distance(at, moon) < 40.0f) continue;
    const float twinkle = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(v.time * 1.3f + phase));
    d.circle(at, size, {1.0f, 0.97f, 0.88f, twinkle * 0.85f}, 8);
  }
  const glm::vec4 frame = rgb(0x3a3560);
  d.polyline(sky, 6.0f, frame, true);
  d.line({win.pos.x + arch, win.pos.y}, {win.pos.x + arch, win.pos.y + win.size.y}, 4.0f, frame);
  d.line({win.pos.x, win.pos.y + arch}, {win.pos.x + win.size.x, win.pos.y + arch}, 4.0f, frame);
  d.rect({{win.pos.x - 14.0f, win.pos.y + win.size.y}, {win.size.x + 28.0f, 10.0f}}, rgb(0x46406e));
  // moonlight falling from the window to the floor
  const float bottom = s.pos.y + h;
  d.poly({{win.pos.x + 10.0f, win.pos.y + win.size.y + 10.0f},
          {win.pos.x + win.size.x - 10.0f, win.pos.y + win.size.y + 10.0f},
          {win.pos.x + win.size.x + w * 0.10f, bottom},
          {win.pos.x + w * 0.02f, bottom}},
         {0.55f, 0.6f, 1.0f, 0.035f});

  // the floor and the rug
  d.rect({{s.pos.x, l.floorY}, {w, bottom - l.floorY}}, {0.05f, 0.05f, 0.12f, 0.45f});
  d.line({s.pos.x, l.floorY}, {s.pos.x + w, l.floorY}, 1.5f, {1.0f, 1.0f, 1.0f, 0.07f});
  const glm::vec2 rug{l.lumi.x, l.floorY + (bottom - l.floorY) * 0.42f};
  d.ellipse(rug, {170.0f, 30.0f}, rgb(0x3b2f5e));
  d.ellipse(rug, {150.0f, 24.0f}, rgb(0x4a3a72));
  d.ellipse(rug, {112.0f, 16.0f}, rgb(0x57447f));
  const float light = 0.55f + 0.45f * v.mood;
  d.ellipse(rug, {210.0f, 40.0f}, {1.0f, 0.78f, 0.42f, 0.05f * light});
  d.ellipse(rug, {140.0f, 26.0f}, {1.0f, 0.78f, 0.42f, 0.07f * light});

  // dust in the air (the room feels alive)
  Rng motes(77);
  for (int i = 0; i < 16; ++i) {
    const float x0 = motes.next01(), y0 = motes.next01();
    const float speed = 0.006f + motes.next01() * 0.014f, phase = motes.next01() * kTau;
    const float y = frac(y0 - v.time * speed);
    const float x = x0 + std::sin(v.time * 0.4f + phase) * 0.01f;
    d.circle({s.pos.x + x * w, s.pos.y + y * (l.floorY - s.pos.y)}, 1.3f, {1.0f, 0.9f, 0.7f, 0.10f + 0.08f * std::sin(v.time + phase)}, 6);
  }
}

// ---- the character ----

std::vector<glm::vec2> bodyPoints(glm::vec2 center, float radius, float sway, glm::vec2 squash, float lean) {
  std::vector<glm::vec2> pts;
  const int count = 56;
  const float cs = std::cos(lean), sn = std::sin(lean);
  for (int i = 0; i < count; ++i) {
    const float a = kTau * static_cast<float>(i) / static_cast<float>(count);
    const float top = std::max(0.0f, -std::sin(a));     // 1 at the top
    const float low = std::max(0.0f, std::sin(a));      // 1 at the bottom
    const float r = radius * (1.0f + 0.62f * std::pow(top, 7.0f)) * (1.0f + 0.05f * low);
    glm::vec2 q{std::cos(a) * r, std::sin(a) * r};
    q.x += sway * std::pow(top, 4.0f) * radius * 0.30f;  // only the tip of the flame sways
    q *= squash;
    pts.push_back(center + glm::vec2{q.x * cs - q.y * sn, q.x * sn + q.y * cs});
  }
  return pts;
}

void drawFace(Draw& d, const StageView& v, glm::vec2 o, float radius, glm::vec2 squash) {
  auto at = [&](glm::vec2 q) { return o + q * squash; };
  bool happy = v.mood >= 0.67f, sad = v.mood < 0.34f;
  const float eyeR = radius * 0.105f;
  glm::vec2 look{0.0f};
  float open = 1.0f - v.blink;
  int closedKind = 0;  // 0 open, 1 smiling (an arc up), 2 asleep (an arc down)
  switch (v.action) {
    case Rest: closedKind = 2; break;
    case Prank:
      open *= 0.55f;
      look = {std::sin(v.time * 1.4f) * radius * 0.05f, 0.0f};
      break;
    case Study: look = {0.0f, radius * 0.05f}; break;
    case Explore: look = {radius * 0.05f, -radius * 0.02f}; break;
    default:
      if (happy && v.pulseKind >= 0.0f && v.pulse > 0.2f) closedKind = 1;
      break;
  }
  if (v.pulseKind < 0.0f && v.pulse > 0.15f) {
    closedKind = 0;
    sad = true;
  }
  for (float side : {-1.0f, 1.0f}) {
    const glm::vec2 eye = at(glm::vec2{side * radius * 0.34f, radius * 0.02f} + look);
    if (closedKind == 1) {
      d.arc(eye + glm::vec2{0.0f, eyeR * 0.5f}, eyeR * 1.15f, kPi * 1.12f, kPi * 1.88f, 3.6f, kFaceInk);
    } else if (closedKind == 2) {
      d.arc(eye - glm::vec2{0.0f, eyeR * 0.4f}, eyeR * 1.15f, kPi * 0.12f, kPi * 0.88f, 3.6f, kFaceInk);
    } else {
      d.ellipse(eye, {eyeR, eyeR * 1.28f * std::max(open, 0.08f)}, kFaceInk, 20);
      if (open > 0.5f) d.circle(eye + glm::vec2{-eyeR * 0.3f, -eyeR * 0.45f}, eyeR * 0.32f, {1.0f, 1.0f, 1.0f, 0.9f}, 10);
    }
    if (sad) d.line(eye + glm::vec2{-side * eyeR * 1.1f, -eyeR * 2.5f}, eye + glm::vec2{side * eyeR * 1.3f, -eyeR * 1.8f}, 3.0f, kFaceInk);
    d.circle(at({side * radius * 0.54f, radius * 0.24f}), radius * 0.13f, alpha(kCheek, 0.22f + 0.25f * v.mood), 16);
  }
  const glm::vec2 mouth = at({0.0f, radius * 0.27f});
  const glm::vec4 inside = rgb(0x6a3030);
  if (v.speaking) {
    const float gap = 0.35f + 0.65f * std::abs(std::sin(v.time * 11.0f));
    d.ellipse(mouth + glm::vec2{0.0f, radius * 0.03f}, {radius * 0.10f, radius * 0.11f * gap}, inside, 16);
  } else if (v.action == Rest) {
    d.ellipse(mouth + glm::vec2{0.0f, radius * 0.02f}, {radius * 0.045f, radius * 0.055f}, inside, 12);
  } else if (sad) {
    d.arc(mouth + glm::vec2{0.0f, radius * 0.14f}, radius * 0.11f, kPi * 1.2f, kPi * 1.8f, 3.2f, kFaceInk, 10);
  } else if (v.action == Prank) {
    d.arc(mouth + glm::vec2{radius * 0.03f, -radius * 0.06f}, radius * 0.16f, kPi * 0.05f, kPi * 0.80f, 3.2f, kFaceInk);
  } else if (happy) {
    d.arc(mouth - glm::vec2{0.0f, radius * 0.07f}, radius * 0.15f, kPi * 0.14f, kPi * 0.86f, 3.4f, kFaceInk);
  } else {
    d.arc(mouth - glm::vec2{0.0f, radius * 0.05f}, radius * 0.09f, kPi * 0.2f, kPi * 0.8f, 3.0f, kFaceInk, 10);
  }
}

void drawLumi(Draw& d, const StageView& v, const StageLayout& l) {
  const float radius = 62.0f;
  const glm::vec2 center = l.lumi;
  const bool resting = v.action == Rest;
  const float bobSpeed = (1.0f + 0.9f * v.energy) * (resting ? 0.6f : 1.0f);
  const float bob = std::sin(v.time * bobSpeed) * (resting ? 4.0f : 7.0f);
  float jump = 0.0f, shake = 0.0f;
  glm::vec2 squash{1.0f};
  if (v.pulse > 0.0f) {
    const float arc = std::sin(kPi * (1.0f - v.pulse));
    if (v.pulseKind > 0.0f) {
      jump = -46.0f * arc;
      squash = {1.0f - 0.08f * arc, 1.0f + 0.10f * arc};
    } else if (v.pulseKind < 0.0f) {
      shake = std::sin(v.time * 42.0f) * 3.0f * v.pulse;
      squash = {1.0f + 0.06f * v.pulse, 1.0f - 0.10f * v.pulse};
    }
  }
  if (resting) squash *= glm::vec2{1.04f, 0.93f};
  if (v.action == Play) jump += -18.0f * std::abs(std::sin(v.time * 4.2f));
  const float lean = v.action == Cuddle ? 0.10f * std::sin(v.time * 1.2f) : 0.0f;
  const glm::vec2 o = center + glm::vec2{shake, bob + jump - radius * 0.9f};
  const float bottom = l.stage.pos.y + l.stage.size.y;
  const float rugY = l.floorY + (bottom - l.floorY) * 0.42f;

  // the shadow on the rug
  const float lift = std::clamp((rugY - (o.y + radius)) / 120.0f, 0.0f, 1.0f);
  d.ellipse({center.x, rugY}, {64.0f - 18.0f * lift, 11.0f - 3.0f * lift}, {0.0f, 0.0f, 0.05f, 0.38f - 0.15f * lift});

  // the glow
  const float dim = v.pulseKind < 0.0f ? std::clamp(v.pulse, 0.0f, 1.0f) : 0.0f;
  const float glow = (0.55f + 0.45f * v.mood) * (1.0f + 0.06f * std::sin(v.time * 3.1f)) * (1.0f - 0.5f * dim);
  const float steps[5] = {3.1f, 2.5f, 2.0f, 1.6f, 1.3f};
  for (int i = 0; i < 5; ++i) d.circle(o, radius * steps[i], {1.0f, 0.76f, 0.40f, (0.030f + 0.016f * static_cast<float>(i)) * glow}, 40);

  // props behind the body
  if (v.action == Prank) {
    const float peek = 6.0f + 5.0f * std::sin(v.time * 2.4f);
    const glm::vec2 q = o + glm::vec2{-radius * 1.05f - peek, radius * 0.55f};
    d.rect({q + glm::vec2{-12.0f, -34.0f}, {24.0f, 42.0f}}, kRose);
    d.ellipse(q + glm::vec2{-13.0f, 8.0f}, {25.0f, 13.0f}, kRose);
    d.rect({q + glm::vec2{-12.0f, -34.0f}, {24.0f, 8.0f}}, {1.0f, 1.0f, 1.0f, 0.85f});
    d.line(q + glm::vec2{-12.0f, -16.0f}, q + glm::vec2{12.0f, -16.0f}, 3.0f, {1.0f, 1.0f, 1.0f, 0.6f});
  }

  const float sway = std::sin(v.time * 2.3f) * 0.5f + std::sin(v.time * 3.7f) * 0.25f;
  const glm::vec4 body = mix(mix(kBodyDim, kBodyWarm, v.mood * 1.2f), kBodyDim, dim * 0.6f);
  d.blob(o, bodyPoints(o, radius, sway, squash, lean), body);
  const glm::vec2 mid = o + glm::vec2{0.0f, radius * 0.10f} * squash;
  d.blob(mid, bodyPoints(mid, radius * 0.80f, sway, squash, lean), mix(kBodyMid, body, 0.25f));
  const glm::vec2 core = o + glm::vec2{0.0f, radius * 0.26f} * squash;
  d.blob(core, bodyPoints(core, radius * 0.50f, sway, squash, lean), alpha(kBodyCore, 0.85f));
  const float wave = (v.speaking || v.action == Cuddle) ? std::sin(v.time * 5.0f) * 6.0f : std::sin(v.time * 1.6f) * 2.0f;
  d.circle(o + glm::vec2{-radius * 0.98f, radius * 0.42f + wave} * squash, radius * 0.17f, body, 18);
  d.circle(o + glm::vec2{radius * 0.98f, radius * 0.42f - wave} * squash, radius * 0.17f, body, 18);
  drawFace(d, v, o, radius, squash);

  // props in front of the body
  switch (v.action) {
    case Cuddle:
      for (int i = 0; i < 3; ++i) {
        const float k = frac(v.time * 0.45f + static_cast<float>(i) / 3.0f);
        const glm::vec2 at = o + glm::vec2{radius * (0.9f + 0.25f * std::sin(v.time * 2.0f + static_cast<float>(i) * 2.0f)), -radius * (0.2f + 1.3f * k)};
        d.heart(at, 9.0f + 3.0f * static_cast<float>(i % 2), {1.0f, 0.62f, 0.72f, std::sin(kPi * k) * 0.9f});
      }
      break;
    case Play: {
      const glm::vec2 ball{center.x + radius * 1.9f, rugY - 22.0f - 70.0f * std::abs(std::sin(v.time * 3.4f))};
      d.ellipse({ball.x, rugY}, {18.0f, 4.0f}, {0.0f, 0.0f, 0.05f, 0.3f});
      d.circle(ball, 21.0f, kTeal);
      d.arc(ball, 13.0f, v.time * 3.0f, v.time * 3.0f + kPi * 0.9f, 4.0f, {1.0f, 1.0f, 1.0f, 0.75f});
      d.circle(ball + glm::vec2{-7.0f, -8.0f}, 4.0f, {1.0f, 1.0f, 1.0f, 0.55f}, 10);
      break;
    }
    case Study: {
      const glm::vec2 c = o + glm::vec2{0.0f, radius * 1.02f};
      const float tilt = std::sin(v.time * 1.5f) * 1.5f;
      const glm::vec4 cover = rgb(0x6f8fd8), page = rgb(0xf7f0e2), ink{0.3f, 0.3f, 0.45f, 0.35f};
      d.poly({c + glm::vec2{-50.0f, -12.0f + tilt}, c + glm::vec2{50.0f, -12.0f - tilt}, c + glm::vec2{50.0f, 19.0f - tilt}, c + glm::vec2{0.0f, 27.0f},
              c + glm::vec2{-50.0f, 19.0f + tilt}},
             cover);
      d.poly({c + glm::vec2{-46.0f, -16.0f + tilt}, c + glm::vec2{0.0f, -8.0f}, c + glm::vec2{0.0f, 22.0f}, c + glm::vec2{-46.0f, 14.0f + tilt}}, page);
      d.poly({c + glm::vec2{0.0f, -8.0f}, c + glm::vec2{46.0f, -16.0f - tilt}, c + glm::vec2{46.0f, 14.0f - tilt}, c + glm::vec2{0.0f, 22.0f}},
             {page.r * 0.94f, page.g * 0.94f, page.b * 0.94f, 1.0f});
      for (int i = 0; i < 3; ++i) {
        const float y = -4.0f + static_cast<float>(i) * 7.0f;
        d.line(c + glm::vec2{-38.0f, y - 6.0f + tilt}, c + glm::vec2{-8.0f, y}, 1.5f, ink);
        d.line(c + glm::vec2{8.0f, y}, c + glm::vec2{38.0f, y - 6.0f - tilt}, 1.5f, ink);
      }
      d.line(c + glm::vec2{0.0f, -8.0f}, c + glm::vec2{0.0f, 22.0f}, 1.5f, ink);
      break;
    }
    case Help: {
      const glm::vec2 hand = o + glm::vec2{radius, radius * 0.35f};
      const float swing = std::sin(v.time * 3.2f) * 26.0f;
      const glm::vec2 foot{hand.x + 46.0f + swing, rugY - 4.0f};
      const glm::vec2 top = hand + glm::vec2{-10.0f - swing * 0.2f, -44.0f};
      d.line(top, foot, 6.0f, rgb(0xc79a62));
      const glm::vec2 dir = glm::normalize(foot - top);
      const glm::vec2 side{-dir.y, dir.x};
      const glm::vec2 neck = foot - dir * 26.0f;
      d.poly({neck - side * 9.0f, neck + side * 9.0f, foot + side * 24.0f, foot - side * 24.0f}, rgb(0xf1d38a));
      d.line(neck - side * 10.0f, neck + side * 10.0f, 5.0f, rgb(0xb0703a));
      for (int i = 0; i < 3; ++i) {
        const float k = frac(v.time * 1.4f + static_cast<float>(i) * 0.33f);
        const float way = std::cos(v.time * 3.2f) >= 0.0f ? -1.0f : 1.0f;
        d.circle(foot + glm::vec2{way * (10.0f + 30.0f * k), -4.0f - 10.0f * k}, 3.0f * (1.0f - k) + 1.0f, {1.0f, 1.0f, 1.0f, 0.25f * (1.0f - k)}, 8);
      }
      break;
    }
    case Explore: {
      const glm::vec2 lens = o + glm::vec2{radius * 1.25f, -radius * 0.15f + std::sin(v.time * 1.8f) * 5.0f};
      d.line(lens + glm::vec2{14.0f, 14.0f}, lens + glm::vec2{34.0f, 36.0f}, 7.0f, rgb(0xb08a5a));
      d.circle(lens, 22.0f, {0.8f, 0.95f, 1.0f, 0.16f});
      d.arc(lens, 22.0f, 0.0f, kTau, 5.0f, rgb(0xf0dfb4), 32);
      d.arc(lens, 14.0f, kPi * 1.1f, kPi * 1.5f, 3.0f, {1.0f, 1.0f, 1.0f, 0.7f}, 8);
      for (int i = 0; i < 3; ++i) {
        const float tw = 0.5f + 0.5f * std::sin(v.time * 3.0f + static_cast<float>(i) * 2.1f);
        d.sparkle(o + glm::vec2{radius * (1.9f - 0.5f * static_cast<float>(i)), -radius * (1.0f + 0.35f * static_cast<float>(i))}, 4.0f + 5.0f * tw,
                  {1.0f, 0.95f, 0.75f, 0.35f + 0.6f * tw});
      }
      break;
    }
    case Rest:
      for (int i = 0; i < 3; ++i) {
        const float k = frac(v.time * 0.35f + static_cast<float>(i) / 3.0f);
        const glm::vec2 at = o + glm::vec2{radius * (0.7f + 0.5f * k), -radius * (0.9f + 1.0f * k) - 20.0f};
        d.text(at, "z", i == 0 ? kTextBody : i == 1 ? kTextButton : kTextBig, {0.78f, 0.74f, 1.0f, std::sin(kPi * k) * 0.9f});
      }
      break;
    default: break;
  }

  for (const Sparkle& s : v.sparkles) {
    const float k = 1.0f - s.age / s.life;
    d.sparkle(s.pos, 7.0f * k + 2.0f, alpha(s.color, k));
  }
}

// ---- the panels ----

void drawBar(Draw& d, const Bar& bar, const CanvasRect& row, const std::string& title, glm::vec4 tint, bool compact, bool highlighted,
             const char* suffix = "") {
  const float size = compact ? kTextTiny : kTextBody;
  const float labelW = 96.0f, numberW = 46.0f, changeW = compact ? 0.0f : 42.0f;
  const float barH = compact ? 6.0f : 9.0f;
  const float barX = row.pos.x + labelW;
  const float barW = std::max(row.size.x - labelW - numberW - changeW, 20.0f);
  const float barY = row.pos.y + (row.size.y - barH) * 0.5f;
  const float textY = row.pos.y + (row.size.y - d.p.measure("あ", size).y) * 0.5f;
  const bool strong = highlighted || !compact;
  d.text({row.pos.x, textY}, title, size, strong ? kText : kTextDim);
  d.roundRect({{barX, barY}, {barW, barH}}, barH * 0.5f, kTrack);
  const float fill = barW * bar.shown;
  if (fill > 1.0f) d.roundRect({{barX, barY}, {std::max(fill, barH), barH}}, barH * 0.5f, strong ? tint : alpha(tint, 0.6f));
  if (highlighted) d.circle({barX + fill, row.pos.y + row.size.y * 0.5f}, barH * 0.9f, kText, 14);
  char number[16];
  std::snprintf(number, sizeof(number), "%d%s", static_cast<int>(std::lround(bar.shown * 100.0f)), suffix);
  d.textRight(barX + barW + numberW - 4.0f, textY, number, size, strong ? kText : kTextDim);
  if (!compact && bar.flash > 0.0f) {
    const int points = static_cast<int>(std::lround(bar.delta * 100.0f));
    if (points != 0)
      d.text({row.pos.x + row.size.x - changeW + 4.0f, textY}, pointsText(points), kTextSmall,
             alpha(points > 0 ? kTeal : kRose, std::clamp(bar.flash / 0.6f, 0.0f, 1.0f)));
  }
}

float drawSection(Draw& d, const CanvasRect& side, float y, const char* title, const char* note) {
  d.text({side.pos.x + 18.0f, y}, title, kTextBody, kText);
  d.textRight(side.pos.x + side.size.x - 18.0f, y + 4.0f, note, kTextTiny, kTextFaint);
  return y + 26.0f;
}

void drawSide(Draw& d, const StageView& v, const StageLayout& l) {
  const CanvasRect& s = l.side;
  d.panel(s, 22.0f, kPanel);
  const float x = s.pos.x + 18.0f, w = s.size.x - 36.0f;
  float y = s.pos.y + 16.0f;
  auto divider = [&] {
    d.rect({{x, y + 5.0f}, {w, 1.0f}}, {1.0f, 1.0f, 1.0f, 0.07f});
    y += 13.0f;
  };

  y = drawSection(d, s, y, "せいかく", "ほめられた行動に つながる性格が のびる");
  for (int t = 0; t < kTraitCount; ++t) {
    drawBar(d, v.traits[static_cast<std::size_t>(t)], {{x, y}, {w, 25.0f}}, kTraitLabels[static_cast<std::size_t>(t)], kTraitColors[t], false, false);
    y += 26.0f;
  }
  divider();
  y = drawSection(d, s, y, "いまの 行動の好み", "いまの気分で それぞれを えらぶ確率");
  for (int a = 0; a < kActionCount; ++a) {
    drawBar(d, v.probs[static_cast<std::size_t>(a)], {{x, y}, {w, 20.0f}}, kActionLabels[static_cast<std::size_t>(a)], kAmber, true, a == v.highlightAction, "%");
    y += 20.0f;
  }
  divider();
  y = drawSection(d, s, y, "おぼえていること", "会話から ひろった あなたのこと");
  for (int i = 0; i < StageView::kListLines; ++i) {
    if (v.memoryLines.empty() && i == 0) d.text({x, y}, d.fit("まだ なにも おぼえていません。じぶんのことを はなしてみよう。", kTextSmall, w), kTextSmall, kTextFaint);
    else if (static_cast<std::size_t>(i) < v.memoryLines.size()) d.text({x, y}, d.fit("・" + v.memoryLines[static_cast<std::size_t>(i)], kTextSmall, w), kTextSmall, kText);
    y += 21.0f;
  }
  divider();
  y = drawSection(d, s, y, "まなびの記録", "反応が どう つたわったか");
  for (int i = 0; i < StageView::kListLines; ++i) {
    if (v.logLines.empty() && i == 0) {
      d.text({x, y}, "まだ きろくが ありません。", kTextSmall, kTextFaint);
    } else if (static_cast<std::size_t>(i) < v.logLines.size()) {
      const LogLine& line = v.logLines[static_cast<std::size_t>(i)];
      d.text({x, y}, d.fit(line.text, kTextSmall, w), kTextSmall, line.tone > 0 ? kTeal : line.tone < 0 ? kRose : kTextDim);
    }
    y += 21.0f;
  }
}

void drawWait(Draw& d, const StageView& v, glm::vec2 at) {
  const glm::vec2 center = at + glm::vec2{12.0f, 13.0f};
  for (int i = 0; i < 10; ++i) {
    const float a = kTau * static_cast<float>(i) / 10.0f;
    // the leading dot is the brightest and the ones behind fade: the turning direction shows
    const float lead = frac(static_cast<float>(i) / 10.0f - v.waitElapsed * 1.1f);
    d.circle(center + glm::vec2{std::cos(a), std::sin(a)} * 8.0f, 1.9f, alpha(kAmber, 0.12f + 0.88f * std::pow(lead, 2.2f)), 8);
  }
  const char* stage = v.waitStage == LlmStage::Connecting ? "つないでいます" : v.waitStage == LlmStage::Speaking ? "話しています" : "考えています";
  float x = at.x + 30.0f;
  d.text({x, at.y + 3.0f}, stage, kTextSmall, kAmber);
  x += d.width(stage, kTextSmall) + 12.0f;
  char seconds[24];
  std::snprintf(seconds, sizeof(seconds), "%.1f 秒", static_cast<double>(v.waitElapsed));
  d.text({x, at.y + 3.0f}, seconds, kTextSmall, kTextDim);
  if (v.waitStage == LlmStage::Thinking && v.waitElapsed >= 4.0f) {
    x += d.width(seconds, kTextSmall) + 12.0f;
    d.text({x, at.y + 5.0f}, "はじめは 10〜20 秒 かかります", kTextTiny, kTextFaint);
  }
}

void drawBubble(Draw& d, const StageView& v, const StageLayout& l) {
  const CanvasRect& b = l.bubble;
  // the tail points at the character
  const float ty = b.pos.y + 96.0f;
  for (int i = 3; i >= 1; --i) {
    const float g = static_cast<float>(i) * 4.0f;
    d.roundRect({b.pos + glm::vec2{-g, 6.0f - g}, b.size + glm::vec2{2.0f * g}}, 20.0f + g, {0.0f, 0.0f, 0.0f, 0.06f});
  }
  d.poly({{b.pos.x + 2.0f, ty - 16.0f}, {b.pos.x + 2.0f, ty + 12.0f}, {b.pos.x - 24.0f, ty + 14.0f}}, kPanelSolid);
  d.roundRect(b, 20.0f, kPanelSolid);

  const float x = b.pos.x + 18.0f, w = b.size.x - 36.0f;
  float y = b.pos.y + 16.0f;
  const float tagW = d.width(v.name, kTextSmall) + 24.0f;
  d.roundRect({{x, y}, {tagW, 26.0f}}, 12.0f, kAmber);
  d.textCenter({{x, y}, {tagW, 26.0f}}, v.name, kTextSmall, kInk);
  if (!v.actionText.empty()) d.text({x + tagW + 10.0f, y + 3.0f}, d.fit(v.actionText, kTextSmall, w - tagW - 10.0f), kTextSmall, kTextDim);
  y += 34.0f;
  if (!v.playerLine.empty()) {
    d.text({x, y}, d.fit(v.playerLine, kTextSmall, w), kTextSmall, kLavender);
    y += 24.0f;
  }
  const std::string shown = leftLetters(v.target, static_cast<std::size_t>(std::max(v.shown, 0.0f)));
  const std::vector<std::string> lines = d.wrap(shown, kTextBig, w);
  for (std::size_t i = 0; i < lines.size() && i < 3; ++i) d.text({x, y + static_cast<float>(i) * 38.0f}, lines[i], kTextBig, kText);

  const float footY = b.pos.y + b.size.y - 38.0f;
  if (v.waiting) drawWait(d, v, {x, footY});
  if (!v.metaText.empty()) d.textRight(b.pos.x + b.size.x - 18.0f, footY + 5.0f, v.metaText, kTextTiny, kTextFaint);
}

void drawNeeds(Draw& d, const StageView& v, const StageLayout& l) {
  const CanvasRect& n = l.needs;
  d.panel(n, 16.0f, {0.06f, 0.07f, 0.15f, 0.62f}, false);
  const char* names[4] = {"きげん", "げんき", "さみしさ", "なつき度"};
  const glm::vec4 colors[4] = {kAmber, kTeal, kLavender, kRose};
  for (int i = 0; i < 4; ++i)
    drawBar(d, v.needs[static_cast<std::size_t>(i)], {{n.pos.x + 14.0f, n.pos.y + 12.0f + static_cast<float>(i) * 21.0f}, {n.size.x - 28.0f, 20.0f}}, names[i],
            colors[i], true, false);
}

void drawButton(Draw& d, const StageView& v, const StageLayout& l, int id, const char* label, glm::vec4 tint, bool filled) {
  const CanvasRect& r = l.buttons[static_cast<std::size_t>(id)];
  const bool enabled = buttonEnabled(v, id);
  const bool hover = enabled && v.hover == id;
  const float radius = r.size.y * 0.5f;
  if (!enabled) {
    d.roundRect(r, radius, {1.0f, 1.0f, 1.0f, 0.04f});
    d.roundFrame(r, radius, {1.0f, 1.0f, 1.0f, 0.08f}, 1.2f);
    d.textCenter(r, label, kTextButton, kTextFaint);
    return;
  }
  if (filled) {
    d.roundRect(r, radius, hover ? lighten(tint, 0.14f) : tint);
    d.textCenter(r, label, kTextButton, kInk);
  } else {
    d.roundRect(r, radius, alpha(tint, hover ? 0.26f : 0.13f));
    d.roundFrame(r, radius, alpha(tint, 0.55f), 1.2f);
    d.textCenter(r, label, kTextButton, lighten(tint, 0.25f));
  }
}

void drawControls(Draw& d, const StageView& v, const StageLayout& l) {
  const CanvasRect& c = l.controls;
  d.panel(c, 20.0f, kPanel);
  d.text({c.pos.x + 18.0f, c.pos.y + 16.0f}, d.fit(v.hint, kTextSmall, c.size.x - 36.0f), kTextSmall, kTextDim);
  drawButton(d, v, l, BtnPraise, "ほめる", kTeal, false);
  drawButton(d, v, l, BtnWatch, "みまもる", kLavender, false);
  drawButton(d, v, l, BtnScold, "しかる", kRose, false);
  drawButton(d, v, l, BtnNext, "ようすを見る", kAmber, true);
  drawButton(d, v, l, BtnTalk, "はなす", kLavender, false);

  // the text field (always ready to type)
  const CanvasRect& in = l.input;
  const float radius = 16.0f;
  d.roundRect(in, radius, {1.0f, 1.0f, 1.0f, v.canSay ? 0.07f : 0.03f});
  d.roundFrame(in, radius, v.canSay ? alpha(kAmber, 0.55f) : glm::vec4{1.0f, 1.0f, 1.0f, 0.06f}, 1.2f);
  const float textY = in.pos.y + (in.size.y - d.p.measure("あ", kTextBody).y) * 0.5f;
  const float maxW = in.size.x - 36.0f;
  if (v.input.empty()) {
    d.text({in.pos.x + 18.0f, textY}, d.fit("ルミに はなしかける（ことばの調子も つたわります）", kTextBody, maxW), kTextBody, kTextFaint);
    if (v.canSay && frac(v.time * 1.1f) < 0.55f) d.rect({{in.pos.x + 16.0f, in.pos.y + 11.0f}, {2.0f, in.size.y - 22.0f}}, kAmber);
  } else {
    // a long text keeps its end in sight
    std::u32string shown = v.input;
    while (shown.size() > 1 && d.width(toUtf8(shown), kTextBody) > maxW) shown.erase(shown.begin());
    const std::string text = toUtf8(shown);
    d.text({in.pos.x + 18.0f, textY}, text, kTextBody, kText);
    if (v.canSay && frac(v.time * 1.1f) < 0.55f)
      d.rect({{in.pos.x + 20.0f + d.width(text, kTextBody), in.pos.y + 11.0f}, {2.0f, in.size.y - 22.0f}}, kAmber);
  }
}

void drawTopBar(Draw& d, const StageView& v, const StageLayout& l) {
  d.text({24.0f, 14.0f}, "Kokoro Companion", kTextTitle, kText);
  d.text({24.0f + d.width("Kokoro Companion", kTextTitle) + 14.0f, 21.0f}, "ことばと 経験で 育つ こころ", kTextSmall, kTextFaint);

  const CanvasRect& reset = l.buttons[BtnReset];
  d.textCenter(reset, "はじめから", kTextSmall, v.hover == BtnReset ? kText : kTextFaint);

  // the LLM state (click to connect again)
  const CanvasRect& hit = l.buttons[BtnStatus];
  const float pillW = std::min(d.width(v.statusText, kTextSmall) + 46.0f, hit.size.x);
  const CanvasRect pill{{hit.pos.x + hit.size.x - pillW, hit.pos.y}, {pillW, hit.size.y}};
  d.roundRect(pill, 17.0f, {1.0f, 1.0f, 1.0f, v.hover == BtnStatus ? 0.09f : 0.05f});
  d.roundFrame(pill, 17.0f, kBorder, 1.2f);
  glm::vec4 dot = v.statusKind == 1 ? kTeal : v.statusKind == 2 ? kRose : v.statusKind == 3 ? kTextFaint : kAmber;
  if (v.statusKind == 0) dot.a = 0.45f + 0.55f * std::abs(std::sin(v.time * 3.8f));  // blinks while it looks for the LLM
  d.circle({pill.pos.x + 18.0f, pill.pos.y + pill.size.y * 0.5f}, 4.5f, dot, 14);
  d.text({pill.pos.x + 30.0f, pill.pos.y + (pill.size.y - d.p.measure("あ", kTextSmall).y) * 0.5f}, d.fit(v.statusText, kTextSmall, pillW - 42.0f),
         kTextSmall, kTextDim);

  char turn[96];
  std::snprintf(turn, sizeof(turn), "%sと すごして %d かいめ", v.name.c_str(), v.turn);
  const float chipW = d.width(turn, kTextSmall) + 36.0f;
  const CanvasRect chip{{pill.pos.x - 12.0f - chipW, hit.pos.y}, {chipW, hit.size.y}};
  d.roundRect(chip, 17.0f, {1.0f, 1.0f, 1.0f, 0.05f});
  d.roundFrame(chip, 17.0f, kBorder, 1.2f);
  d.textCenter(chip, turn, kTextSmall, kTextDim);
}

void drawChips(Draw& d, const StageView& v, const StageLayout& l) {
  for (const Chip& chip : v.chips) {
    const float in = std::clamp(chip.age / 0.18f, 0.0f, 1.0f);
    const float out = std::clamp((chip.life - chip.age) / 0.5f, 0.0f, 1.0f);
    const float a = in * out;
    const float rise = 18.0f * (1.0f - std::pow(1.0f - std::clamp(chip.age / 0.5f, 0.0f, 1.0f), 3.0f));
    glm::vec2 at;
    if (chip.slot < 0) {
      at = l.stage.pos + glm::vec2{24.0f, 22.0f};
    } else {
      // stacked above the character's head, left and right in turn
      at = l.lumi + glm::vec2{-170.0f + static_cast<float>(chip.slot % 2) * 150.0f, -236.0f - static_cast<float>(chip.slot / 2) * 34.0f};
    }
    at.y -= rise;
    const float w = d.width(chip.text, kTextSmall) + 24.0f;
    const CanvasRect r{at, {w, 28.0f}};
    d.roundRect(r, 14.0f, {0.05f, 0.06f, 0.13f, 0.88f * a});
    d.roundFrame(r, 14.0f, alpha(chip.color, 0.7f * a), 1.2f);
    d.textCenter(r, chip.text, kTextSmall, alpha(lighten(chip.color, 0.2f), a));
  }
}

void drawConfirm(Draw& d, const StageView& v, const StageLayout& l) {
  d.rect({{0.0f, 0.0f}, l.viewport}, {0.02f, 0.02f, 0.06f, 0.72f});
  const CanvasRect& p = l.confirmPanel;
  d.panel(p, 22.0f, kPanelSolid);
  d.text({p.pos.x + 28.0f, p.pos.y + 26.0f}, "はじめから 育て直しますか？", kTextTitle, kText);
  const std::vector<std::string> lines = d.wrap("いまの性格・学んだこと・記憶は すべて消えます。元には戻せません。", kTextSmall, p.size.x - 56.0f);
  for (std::size_t i = 0; i < lines.size(); ++i) d.text({p.pos.x + 28.0f, p.pos.y + 70.0f + static_cast<float>(i) * 26.0f}, lines[i], kTextSmall, kTextDim);
  drawButton(d, v, l, BtnConfirmCancel, "やめる", kLavender, false);
  drawButton(d, v, l, BtnConfirmOk, "はじめから", kRose, true);
}

}  // namespace

// ---------------------------------------------------------------- state

void Bar::set(float v, bool showChange) {
  v = std::clamp(v, 0.0f, 1.0f);
  if (has && showChange && std::abs(v - value) >= 0.005f) {
    delta = v - value;
    flash = 3.0f;
  }
  if (!has) shown = v;
  value = v;
  has = true;
}

void Bar::tick(float dt) {
  shown += (value - shown) * std::clamp(dt * 6.0f, 0.0f, 1.0f);
  flash = std::max(flash - dt, 0.0f);
}

void StageView::tick(float dt) {
  time += dt;
  blinkWait -= dt;
  if (blinkWait <= 0.0f) {
    blink = 1.0f;
    blinkWait = 2.2f + rng.next01() * 2.8f;
  }
  blink = std::max(blink - dt * 7.0f, 0.0f);
  pulse = std::max(pulse - dt * 1.2f, 0.0f);
  if (waiting) waitElapsed += dt;
  const float total = static_cast<float>(letterCount(target));
  if (shown < total) shown = std::min(shown + 36.0f * dt, total);  // never ahead of what the LLM has sent
  for (Bar& b : traits) b.tick(dt);
  for (Bar& b : probs) b.tick(dt);
  for (Bar& b : needs) b.tick(dt);
  for (Sparkle& s : sparkles) {
    s.age += dt;
    s.pos += s.vel * dt;
    s.vel = s.vel * (1.0f - 1.8f * dt) + glm::vec2{0.0f, 90.0f} * dt;
  }
  sparkles.erase(std::remove_if(sparkles.begin(), sparkles.end(), [](const Sparkle& s) { return s.age >= s.life; }), sparkles.end());
  for (Chip& c : chips) c.age += dt;
  chips.erase(std::remove_if(chips.begin(), chips.end(), [](const Chip& c) { return c.age >= c.life; }), chips.end());
}

void StageView::reactPulse(float value, glm::vec2 center) {
  pulse = 1.0f;
  pulseKind = value > 0.0f ? 1.0f : value < 0.0f ? -1.0f : 0.0f;
  if (value <= 0.0f) return;
  for (int i = 0; i < 14; ++i) {
    const float a = rng.next01() * kTau;
    Sparkle s;
    s.pos = center + glm::vec2{std::cos(a), std::sin(a)} * 50.0f;
    s.vel = glm::vec2{std::cos(a), std::sin(a) - 0.6f} * (60.0f + rng.next01() * 90.0f);
    s.life = 0.6f + rng.next01() * 0.5f;
    s.color = i % 2 == 0 ? kAmber : kTeal;
    sparkles.push_back(s);
  }
}

StageLayout computeLayout(glm::vec2 viewport, float bottomInset) {
  StageLayout l;
  l.viewport = viewport;
  const float W = viewport.x, H = viewport.y - std::max(bottomInset, 0.0f);
  const float margin = 16.0f, top = 62.0f, sideW = 392.0f, controlsH = 172.0f;
  // the side panel goes further down than the rest: at the bottom right only the status line is in the way
  const float sideBottom = viewport.y - std::min(std::max(bottomInset, 0.0f), 34.0f) - margin;
  l.side = {{W - sideW - margin, top}, {sideW, sideBottom - top}};
  const float leftW = W - sideW - margin * 3.0f;
  l.controls = {{margin, H - margin - controlsH}, {leftW, controlsH}};
  l.stage = {{margin, top}, {leftW, H - top - margin - controlsH - 12.0f}};
  l.bubble = {{l.stage.pos.x + l.stage.size.x * 0.47f, l.stage.pos.y + 22.0f}, {l.stage.size.x * 0.53f - 20.0f, 196.0f}};
  l.needs = {{l.stage.pos.x + l.stage.size.x - 300.0f, l.stage.pos.y + l.stage.size.y - 126.0f}, {280.0f, 108.0f}};
  l.floorY = l.stage.pos.y + l.stage.size.y * 0.80f;
  l.lumi = {l.stage.pos.x + l.stage.size.x * 0.30f, l.floorY};

  const float x = l.controls.pos.x + 18.0f, right = l.controls.pos.x + l.controls.size.x - 18.0f;
  const float row1 = l.controls.pos.y + 50.0f, row2 = row1 + 58.0f;
  l.buttons[BtnPraise] = {{x, row1}, {116.0f, 46.0f}};
  l.buttons[BtnWatch] = {{x + 126.0f, row1}, {116.0f, 46.0f}};
  l.buttons[BtnScold] = {{x + 252.0f, row1}, {116.0f, 46.0f}};
  l.buttons[BtnNext] = {{right - 190.0f, row1}, {190.0f, 46.0f}};
  l.buttons[BtnTalk] = {{right - 110.0f, row2}, {110.0f, 46.0f}};
  l.input = {{x, row2}, {right - 120.0f - x, 46.0f}};
  l.buttons[BtnReset] = {{W - margin - 84.0f, 14.0f}, {84.0f, 34.0f}};
  l.buttons[BtnStatus] = {{W - margin - 84.0f - 8.0f - 360.0f, 14.0f}, {360.0f, 34.0f}};
  l.confirmPanel = {{(W - 480.0f) * 0.5f, (viewport.y - 210.0f) * 0.5f}, {480.0f, 210.0f}};
  const float by = l.confirmPanel.pos.y + l.confirmPanel.size.y - 28.0f - 46.0f;
  const float bx = l.confirmPanel.pos.x + l.confirmPanel.size.x - 28.0f;
  l.buttons[BtnConfirmOk] = {{bx - 150.0f, by}, {150.0f, 46.0f}};
  l.buttons[BtnConfirmCancel] = {{bx - 150.0f - 10.0f - 120.0f, by}, {120.0f, 46.0f}};
  return l;
}

bool buttonEnabled(const StageView& v, int button) {
  if (v.confirm) return button == BtnConfirmCancel || button == BtnConfirmOk;
  switch (button) {
    case BtnPraise:
    case BtnWatch:
    case BtnScold: return v.canReact;
    case BtnNext: return v.canAct;
    case BtnTalk: return v.canSay;
    case BtnStatus: return v.statusKind == 1 || v.statusKind == 2;
    case BtnReset: return true;
    default: return false;
  }
}

void drawStage(const StageView& view, const StageLayout& layout, CanvasPainter& painter) {
  Draw d{painter};
  // the night: a gradient from top to bottom (it also hides the 3D picture behind)
  const int bands = 24;
  for (int i = 0; i < bands; ++i) {
    const float k0 = static_cast<float>(i) / static_cast<float>(bands);
    d.rect({{-2.0f, layout.viewport.y * k0 - 1.0f}, {layout.viewport.x + 4.0f, layout.viewport.y / static_cast<float>(bands) + 2.0f}},
           mix(kBgTop, kBgBottom, (static_cast<float>(i) + 0.5f) / static_cast<float>(bands)));
  }
  drawRoom(d, view, layout);
  drawLumi(d, view, layout);
  drawBubble(d, view, layout);
  drawNeeds(d, view, layout);
  drawChips(d, view, layout);
  drawControls(d, view, layout);
  drawSide(d, view, layout);
  drawTopBar(d, view, layout);
  if (view.confirm) drawConfirm(d, view, layout);
}

const char* reactionWord(float player) { return player > kToneDeadzone ? "ほめた" : player < -kToneDeadzone ? "しかった" : "みまもった"; }
const char* toneWord(float player) { return player > kToneDeadzone ? "やさしい" : player < -kToneDeadzone ? "きびしい" : "ふつう"; }

std::string signedText(float value) {
  if (std::abs(value) < 0.005f) return "0";
  char text[24];
  std::snprintf(text, sizeof(text), "%s%.1f", value > 0.0f ? "+" : "−", static_cast<double>(std::abs(value)));
  return text;
}

std::string pointsText(int points) { return (points > 0 ? "+" : "−") + std::to_string(std::abs(points)); }

}  // namespace devibe::companion
