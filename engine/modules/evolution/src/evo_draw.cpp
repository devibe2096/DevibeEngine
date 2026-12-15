// Drawing of the evolution nodes. Everything is built from the painter's rectangles, convex
// polygons and text (no picture files), so the look is the same in the editor's 2D view and in play.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>

#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/transform.h"
#include "evo_internal.h"

namespace devibe::evo {

using nodes::CanvasItems;
using nodes::CanvasItemType;
using nodes::CanvasPainter;
using nodes::CanvasRect;
using nodes::Node;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTau = 6.28318530717959f;

// ---- the look (the same colors as the Godot version)
glm::vec4 hex(std::uint32_t rgb, float alpha = 1.0f) {
  return {static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
          static_cast<float>(rgb & 0xFF) / 255.0f, alpha};
}
glm::vec4 withAlpha(glm::vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }
glm::vec4 mixColor(glm::vec4 a, glm::vec4 b, float t) { return a + (b - a) * t; }
glm::vec4 darkened(glm::vec4 c, float by) { return {c.r * (1.0f - by), c.g * (1.0f - by), c.b * (1.0f - by), c.a}; }
glm::vec4 lightened(glm::vec4 c, float by) {
  return {c.r + (1.0f - c.r) * by, c.g + (1.0f - c.g) * by, c.b + (1.0f - c.b) * by, c.a};
}

const glm::vec4 kPanel = hex(0x101A2C);
const glm::vec4 kPanelHi = hex(0x17243B);
const glm::vec4 kLine = hex(0x23344F);
const glm::vec4 kText = hex(0xE8EEF8);
const glm::vec4 kSub = hex(0xA9B9D1);
const glm::vec4 kDim = hex(0x7F92B0);
const glm::vec4 kAmber = hex(0xFFC24B);
const glm::vec4 kTeal = hex(0x45D6C2);
const glm::vec4 kMint = hex(0xB6F27A);
const glm::vec4 kRose = hex(0xFF7A90);
const glm::vec4 kWater = hex(0x0D3A4B);
const glm::vec4 kWaterDeep = hex(0x0A2638);
const glm::vec4 kTrack = hex(0x1A2740);

glm::vec4 hsv(float h, float s, float v, float a = 1.0f) {
  h = (h - std::floor(h)) * 6.0f;
  const int i = static_cast<int>(h) % 6;
  const float f = h - std::floor(h);
  const float p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
  switch (i) {
    case 0: return {v, t, p, a};
    case 1: return {q, v, p, a};
    case 2: return {p, v, t, a};
    case 3: return {p, q, v, a};
    case 4: return {t, p, v, a};
    default: return {v, p, q, a};
  }
}

float smooth(float lo, float hi, float x) {
  const float t = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

std::string fixed1(float v) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(v));
  return text;
}

CanvasRect grow(const CanvasRect& r, float by) { return {r.pos - glm::vec2{by}, r.size + glm::vec2{by * 2.0f}}; }
glm::vec2 centerOf(const CanvasRect& r) { return r.pos + r.size * 0.5f; }

// ---- shapes
void disc(CanvasPainter& p, const glm::mat3& xf, glm::vec2 c, float r, glm::vec4 color, int sides = 20) {
  if (r <= 0.0f) return;
  std::vector<glm::vec2> pts;
  pts.reserve(static_cast<std::size_t>(sides));
  for (int i = 0; i < sides; ++i) {
    const float a = kTau * static_cast<float>(i) / static_cast<float>(sides);
    pts.push_back(c + glm::vec2{std::cos(a), std::sin(a)} * r);
  }
  p.polygon(xf, pts, color);
}

// A ring (or a part of one) as short quads.
void ring(CanvasPainter& p, const glm::mat3& xf, glm::vec2 c, float r, float width, glm::vec4 color, float from = 0.0f,
          float to = kTau, int segments = 40) {
  const float r0 = r - width * 0.5f, r1 = r + width * 0.5f;
  for (int i = 0; i < segments; ++i) {
    const float a = mix(from, to, static_cast<float>(i) / static_cast<float>(segments));
    const float b = mix(from, to, static_cast<float>(i + 1) / static_cast<float>(segments));
    const glm::vec2 da{std::cos(a), std::sin(a)}, dbv{std::cos(b), std::sin(b)};
    p.polygon(xf, {c + da * r0, c + da * r1, c + dbv * r1, c + dbv * r0}, color);
  }
}

void line(CanvasPainter& p, const glm::mat3& xf, glm::vec2 a, glm::vec2 b, float width, glm::vec4 color) {
  const glm::vec2 d = b - a;
  const float len = glm::length(d);
  if (len <= 0.0f) return;
  const glm::vec2 n = glm::vec2{-d.y, d.x} / len * (width * 0.5f);
  p.polygon(xf, {a - n, b - n, b + n, a + n}, color);
}

void roundRect(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& r, float radius, glm::vec4 color) {
  if (r.size.x <= 0.0f || r.size.y <= 0.0f) return;
  const float rad = std::min({radius, r.size.x * 0.5f, r.size.y * 0.5f});
  if (rad <= 0.5f) {
    p.rect(xf, r, color);
    return;
  }
  const glm::vec2 lo = r.pos, hi = r.pos + r.size;
  const glm::vec2 corners[4] = {{hi.x - rad, lo.y + rad}, {hi.x - rad, hi.y - rad}, {lo.x + rad, hi.y - rad}, {lo.x + rad, lo.y + rad}};
  const float starts[4] = {-kPi * 0.5f, 0.0f, kPi * 0.5f, kPi};
  std::vector<glm::vec2> pts;
  const int steps = 5;
  for (int c = 0; c < 4; ++c)
    for (int i = 0; i <= steps; ++i) {
      const float a = starts[c] + kPi * 0.5f * static_cast<float>(i) / static_cast<float>(steps);
      pts.push_back(corners[c] + glm::vec2{std::cos(a), std::sin(a)} * rad);
    }
  p.polygon(xf, pts, color);
}

// A rounded board with a 1-unit border.
void board(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& r, float radius, glm::vec4 fill, glm::vec4 border, float width = 1.0f) {
  roundRect(p, xf, r, radius, border);
  roundRect(p, xf, grow(r, -width), radius - width, fill);
}

// ---- text (the painter's `at` is the top left of the line)
// Small letters come out thin and dim at a 720-high window, so every size is drawn a little larger
// than the layout's number (one place to tune how readable the whole screen is).
constexpr float kTextScale = 1.25f;
glm::vec2 measureText(CanvasPainter& p, const std::string& s, float size) { return p.measure(s, size * kTextScale); }
void textLeft(CanvasPainter& p, const glm::mat3& xf, glm::vec2 at, const std::string& s, float size, glm::vec4 color) {
  p.text(xf, at, s, size * kTextScale, color);
}
void textRight(CanvasPainter& p, const glm::mat3& xf, glm::vec2 topRight, const std::string& s, float size, glm::vec4 color) {
  p.text(xf, {topRight.x - measureText(p, s, size).x, topRight.y}, s, size * kTextScale, color);
}
void textCenter(CanvasPainter& p, const glm::mat3& xf, glm::vec2 topCenter, const std::string& s, float size, glm::vec4 color) {
  p.text(xf, {topCenter.x - measureText(p, s, size).x * 0.5f, topCenter.y}, s, size * kTextScale, color);
}
// Centered in a rectangle, both ways.
void textIn(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& r, const std::string& s, float size, glm::vec4 color) {
  const glm::vec2 m = measureText(p, s, size);
  p.text(xf, {r.pos.x + (r.size.x - m.x) * 0.5f, r.pos.y + (r.size.y - m.y) * 0.5f}, s, size * kTextScale, color);
}

// Draws only inside a rectangle (given in the item's space) until it goes out of scope.
class ClipScope {
 public:
  ClipScope(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& r) : p_(p), saved_(p.clip()) {
    const glm::mat3 m = p.view() * xf;
    const glm::vec2 a = nodes::apply2D(m, r.pos), b = nodes::apply2D(m, r.pos + r.size);
    const float x0 = std::max(std::min(a.x, b.x), saved_.x), y0 = std::max(std::min(a.y, b.y), saved_.y);
    const float x1 = std::min(std::max(a.x, b.x), saved_.x + saved_.w), y1 = std::min(std::max(a.y, b.y), saved_.y + saved_.h);
    p_.setClip(render::Rect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)});
  }
  ~ClipScope() { p_.setClip(saved_); }
  ClipScope(const ClipScope&) = delete;
  ClipScope& operator=(const ClipScope&) = delete;

 private:
  CanvasPainter& p_;
  render::Rect saved_;
};

// ---- which pond a node shows
const Node* findPond(const Node& n) {
  const Node* root = &n;
  while (root->parent()) root = root->parent();
  std::vector<const Node*> stack{root};
  while (!stack.empty()) {
    const Node* cur = stack.back();
    stack.pop_back();
    if (cur->type() == "EvoPond2D") return cur;
    for (auto it = cur->children().rbegin(); it != cur->children().rend(); ++it) stack.push_back(it->get());
  }
  return nullptr;
}

// While editing nothing runs: the pond shows its first generation at the start (from its seed).
const EvoState* previewState(const Node& pond) {
  static std::unique_ptr<EvoState> preview;
  static int seed = -1, population = -1, environment = -1;
  static glm::vec2 shape{0.0f};
  const int wantSeed = pond.getInt("seed");
  const int wantPop = std::clamp(pond.getInt("population"), 8, 60);
  const int wantEnv = std::clamp(pond.getInt("environment"), 0, 2);
  if (!preview || seed != wantSeed || population != wantPop || environment != wantEnv || shape != pondSimSize(pond)) {
    shape = pondSimSize(pond);
    preview = std::make_unique<EvoState>();
    preview->pop = std::make_unique<Population>(pondGenes(), wantPop, static_cast<std::uint64_t>(wantSeed));
    preview->sim = std::make_unique<PondSim>(*preview->pop, static_cast<std::uint64_t>(wantSeed), pondSimSize(pond));
    if (wantEnv != 0) preview->sim->setEnvironment(wantEnv);
    preview->shownMeans = preview->pop->geneMeans();
    seed = wantSeed;
    population = wantPop;
    environment = wantEnv;
  }
  preview->pond = pond.id();
  return preview.get();
}

// The state a pond draws: the running one in play, else the preview.
const EvoState* stateOf(const Node* pond) {
  if (!pond) return nullptr;
  if (const EvoState* s = activeState(); s && s->pond == pond->id()) return s;
  return previewState(*pond);
}

bool running(const EvoState* s) { return s && s == activeState(); }

// ---- the creature
glm::mat3 placed(glm::vec2 at, float heading, float zoom) {
  const float c = std::cos(heading) * zoom, s = std::sin(heading) * zoom;
  glm::mat3 m{1.0f};
  m[0] = {c, s, 0.0f};
  m[1] = {-s, c, 0.0f};
  m[2] = {at.x, at.y, 1.0f};
  return m;
}

glm::vec4 bodyColor(const Creature& c, bool tired) {
  glm::vec4 col = hsv(c.hue, 0.62f, 0.97f);
  if (tired) col = mixColor(col, {0.62f, 0.68f, 0.76f, 1.0f}, 0.72f);
  return col;
}

std::vector<glm::vec2> bodyOutline(float a, float b) {
  std::vector<glm::vec2> pts;
  const int segments = 28;
  for (int i = 0; i < segments; ++i) {
    const float t = kTau * static_cast<float>(i) / static_cast<float>(segments);
    // a little pointed in front, narrower behind
    const float taper = 1.0f - 0.22f * std::max(0.0f, -std::cos(t));
    pts.push_back({std::cos(t) * a, std::sin(t) * b * taper});
  }
  return pts;
}

// One creature from its body numbers only, so it looks the same in the pond and in a small card.
void drawCreature(CanvasPainter& p, const glm::mat3& xf, const Creature& c, glm::vec2 at, float heading, float zoom, float alpha,
                  bool tired) {
  if (alpha <= 0.01f) return;
  const glm::mat3 m = xf * placed(at, heading, zoom);
  const glm::vec4 body = withAlpha(bodyColor(c, tired), alpha);
  const glm::vec4 fin = withAlpha(darkened(body, 0.22f), 0.9f);
  const glm::vec4 edge = darkened(body, 0.55f);
  const glm::vec4 shine = withAlpha(lightened(bodyColor(c, tired), 0.45f), 0.55f * alpha);
  const float a = c.halfLen, b = c.halfWid;

  // the tail sways slowly with the stroke
  if (c.tailLen > 0.8f) {
    const float sway = std::sin(c.phase * 0.5f) * 0.4f * (0.35f + c.power);
    const glm::vec2 root{-a * 0.82f, 0.0f};
    const glm::vec2 dir{-std::cos(sway), -std::sin(sway)};
    const glm::vec2 tip = root + dir * c.tailLen;
    const glm::vec2 across = glm::vec2{-dir.y, dir.x} * (b * 0.5f + c.tailLen * 0.3f);
    const glm::vec2 notch = tip - dir * (c.tailLen * 0.22f);
    const glm::vec2 up = root + glm::vec2{0.0f, -b * 0.3f}, down = root + glm::vec2{0.0f, b * 0.3f};
    // a forked tail is not convex: three triangles
    p.polygon(m, {up, tip - across, notch}, fin);
    p.polygon(m, {notch, tip + across, down}, fin);
    p.polygon(m, {up, notch, down}, fin);
  }

  // fins: each pair a little later than the one in front; the right side is off by the gait gene
  const float finWidth = std::max(2.2f, c.finLen * 0.24f);
  for (int pair = 0; pair < c.finPairs; ++pair) {
    const float along = c.finPairs == 1 ? 0.0f : mix(0.45f, -0.5f, static_cast<float>(pair) / static_cast<float>(c.finPairs - 1));
    const float fx = a * along;
    const float fy = b * std::sqrt(std::max(0.0f, 1.0f - along * along)) * 0.9f;  // on the body's outline
    const float base = c.phase + static_cast<float>(pair) * 0.9f;
    for (int side = -1; side <= 1; side += 2) {
      const float strokePhase = side < 0 ? base : base + c.gait * kPi;
      // while cos > 0 the fin moves backwards (the half that pushes in PondSim)
      const float swing = -std::cos(strokePhase) * c.power * 0.8f;
      const float angle = static_cast<float>(side) * (108.0f * kPi / 180.0f + swing);
      const glm::vec2 fdir{std::cos(angle), std::sin(angle)};
      const glm::vec2 root{fx, static_cast<float>(side) * fy};
      const glm::vec2 mid = root + fdir * (c.finLen * 0.55f);
      const glm::vec2 perp = glm::vec2{-fdir.y, fdir.x} * finWidth;
      p.polygon(m, {root - perp * 0.35f, mid - perp, root + fdir * c.finLen, mid + perp, root + perp * 0.35f}, fin);
    }
  }

  // body: a darker, slightly larger shape behind it is the outline
  const float rim = 1.1f / std::max(zoom, 0.2f);
  p.polygon(m, bodyOutline(a + rim, b + rim), edge);
  p.polygon(m, bodyOutline(a, b), body);
  {
    std::vector<glm::vec2> pts;
    for (int i = 0; i < 16; ++i) {
      const float t = kTau * static_cast<float>(i) / 16.0f;
      pts.push_back({a * 0.12f + std::cos(t) * a * 0.5f, std::sin(t) * b * 0.42f});
    }
    p.polygon(m, pts, shine);
  }

  // eyes: bigger the farther it can see
  const float eyeR = std::clamp(1.6f + c.sense / 380.0f * 2.6f, 1.6f, std::max(1.6f, b * 0.6f));
  for (int side = -1; side <= 1; side += 2) {
    const glm::vec2 eye{a * 0.52f, static_cast<float>(side) * b * 0.48f};
    disc(p, m, eye, eyeR, {1.0f, 1.0f, 1.0f, alpha}, 14);
    disc(p, m, eye + glm::vec2{eyeR * 0.3f, 0.0f}, eyeR * 0.55f, {0.06f, 0.09f, 0.14f, alpha}, 10);
  }
}

// A small picture for a card: the whole body fits, facing right.
void drawPortrait(CanvasPainter& p, const glm::mat3& xf, const Creature& c, const CanvasRect& r) {
  const float reachX = c.halfLen + c.tailLen + 4.0f, reachY = c.halfWid + c.finLen + 4.0f;
  const float zoom = std::min({r.size.x * 0.5f / reachX, r.size.y * 0.5f / reachY, 1.8f});
  drawCreature(p, xf, c, centerOf(r) + glm::vec2{c.tailLen * 0.35f * zoom, 0.0f}, 0.0f, zoom, 1.0f, false);
}

// ---- common parts
// The board of a panel node with its title and a note next to it. Returns the area below the title.
CanvasRect titledBoard(CanvasPainter& p, const glm::mat3& xf, glm::vec2 size, const std::string& title, const std::string& note) {
  board(p, xf, {glm::vec2{0.0f}, size}, 10.0f, kPanel, kLine);
  textLeft(p, xf, {12.0f, 9.0f}, title, 12.5f, kText);
  if (!note.empty()) textLeft(p, xf, {12.0f + measureText(p, title, 12.5f).x + 9.0f, 12.0f}, note, 9.0f, kDim);
  return {{12.0f, 30.0f}, size - glm::vec2{24.0f, 40.0f}};
}

void drawButton(CanvasPainter& p, const glm::mat3& xf, const UiButton& b, bool hover, bool segment = false) {
  glm::vec4 fill = kPanelHi, border = kLine, text = kText;
  if (b.primary) {
    fill = hover ? hex(0xFFD272) : kAmber;
    border = fill;
    text = hex(0x1C1403);
  } else if (b.active) {
    fill = hover ? hex(0x6FE3D3) : kTeal;
    border = fill;
    text = hex(0x062421);
  } else if (segment) {
    fill = hover ? hex(0x1F3152) : withAlpha(kPanelHi, 0.0f);
    border = fill;
    text = kSub;
  } else if (hover) {
    fill = hex(0x1F3152);
    border = hex(0x34507C);
  }
  if (!b.enabled) {
    fill = b.primary ? hex(0x5A4A2A) : hex(0x111A2A);
    border = fill;
    text = b.primary ? hex(0x9C8A63) : kDim;
  }
  if (fill.a > 0.0f) board(p, xf, b.rect, 6.0f, fill, border);
  textIn(p, xf, b.rect, b.label, 10.5f, text);
}

glm::vec2 localPointer(const Node& n, const EvoState* s) {
  if (!running(s)) return glm::vec2{-1.0e6f};
  return nodes::apply2D(glm::inverse(nodes::globalTransform2D(n)), s->pointer);
}

// ---- the pond
void drawBadge(CanvasPainter& p, const glm::mat3& xf, glm::vec2 at, const std::string& text, float alpha) {
  disc(p, xf, at, 8.0f, withAlpha(kAmber, alpha), 18);
  textIn(p, xf, {at - glm::vec2{8.0f}, glm::vec2{16.0f}}, text, 9.5f, {0.11f, 0.08f, 0.01f, alpha});
}

void drawTag(CanvasPainter& p, const glm::mat3& xf, glm::vec2 at, const std::string& text) {
  const float w = measureText(p, text, 8.5f).x + 12.0f;
  const CanvasRect r{at - glm::vec2{w * 0.5f, 7.0f}, {w, 14.0f}};
  board(p, xf, r, 7.0f, {0.04f, 0.08f, 0.14f, 0.82f}, withAlpha(kAmber, 0.75f));
  textIn(p, xf, r, text, 8.5f, kAmber);
}

void drawBanner(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& water, const EvoState& s) {
  const float w = std::max(measureText(p, s.banner, 15.0f).x, measureText(p, s.bannerSub, 9.5f).x) + 40.0f;
  const CanvasRect r{{water.pos.x + (water.size.x - w) * 0.5f, water.pos.y + 14.0f}, {w, s.bannerSub.empty() ? 34.0f : 50.0f}};
  board(p, xf, r, 11.0f, {0.03f, 0.07f, 0.13f, 0.88f}, withAlpha(kAmber, 0.6f));
  textCenter(p, xf, {r.pos.x + r.size.x * 0.5f, r.pos.y + 8.0f}, s.banner, 15.0f, kAmber);
  if (!s.bannerSub.empty()) textCenter(p, xf, {r.pos.x + r.size.x * 0.5f, r.pos.y + 30.0f}, s.bannerSub, 9.5f, kText);
}

void drawCard(CanvasPainter& p, const glm::mat3& xf, const Node& pond, const EvoState& s) {
  const Genome* g = s.pop->find(s.selectedId);
  const Creature* c = nullptr;
  for (const Creature& each : s.sim->creatures)
    if (each.id == s.selectedId) c = &each;
  if (!g || !c) return;
  const CanvasRect r = cardRect(pond);
  roundRect(p, xf, {r.pos + glm::vec2{0.0f, 3.0f}, r.size}, 10.0f, {0.0f, 0.0f, 0.0f, 0.3f});
  board(p, xf, r, 10.0f, {0.05f, 0.09f, 0.16f, 0.95f}, hex(0x2C4169));
  const float x = r.pos.x + 10.0f, w = r.size.x - 20.0f;
  float y = r.pos.y + 9.0f;
  textLeft(p, xf, {x, y}, "個体 #" + std::to_string(g->id), 12.0f, kText);
  y += 18.0f;
  const std::string born = "第" + std::to_string(g->born) + "世代うまれ";
  textLeft(p, xf, {x, y}, g->parentA < 0 ? born + " ・ 最初の世代" : born + " ・ 変異 " + std::to_string(g->mutations) + " か所", 8.5f, kSub);
  y += 13.0f;
  textLeft(p, xf, {x, y}, g->parentA < 0 ? "親なし" : "親 #" + std::to_string(g->parentA) + " と #" + std::to_string(g->parentB), 8.5f, kSub);
  y += 16.0f;
  const CanvasRect window{{x, y}, {w, 56.0f}};
  roundRect(p, xf, window, 7.0f, withAlpha(kWater, 0.85f));
  drawPortrait(p, xf, *c, grow(window, -4.0f));
  y += 62.0f;
  textLeft(p, xf, {x, y}, "食べたえさ " + std::to_string(c->eaten) + " こ    体力 " + std::to_string(static_cast<int>(std::lround(c->energy))) + "%", 9.5f,
           kText);
  y += 17.0f;
  for (std::size_t i = 0; i < s.pop->genes.size(); ++i) {
    const Gene& gene = s.pop->genes[i];
    textLeft(p, xf, {x, y - 1.0f}, gene.labelJa, 8.0f, kSub);
    const CanvasRect track{{x + 116.0f, y + 4.0f}, {w - 116.0f, 4.0f}};
    roundRect(p, xf, track, 2.0f, kTrack);
    if (gene.neutral) {
      roundRect(p, xf, track, 2.0f, hsv(g->values[i], 0.62f, 0.97f));
    } else {
      roundRect(p, xf, {track.pos, {std::max(track.size.x * g->values[i], 2.0f), track.size.y}}, 2.0f, kTeal);
    }
    y += 11.0f;
  }
  const glm::vec2 pointer = localPointer(pond, &s);
  for (const UiButton& b : cardButtons(pond, &s)) drawButton(p, xf, b, b.rect.contains(pointer), b.id == "close");
}

void drawPond(const Node& n, const glm::mat3& xf, CanvasPainter& p) {
  const EvoState* state = stateOf(&n);
  if (!state) return;
  const EvoState& s = *state;
  const PondSim& sim = *s.sim;
  const glm::vec2 size = n.getVec2("size");
  const float zoom = pondZoom(n, sim.size);
  const glm::vec2 origin = pondOrigin(n, sim.size);
  const CanvasRect water{origin, sim.size * zoom};
  const float stageT = s.phase == Phase::Select ? std::clamp(s.phaseTime / kSelectSeconds, 0.0f, 1.0f)
                       : s.phase == Phase::Birth ? std::clamp(s.phaseTime / kBirthSeconds, 0.0f, 1.0f) : 0.0f;

  // in play the pond is the screen: cover the 3D stage behind it (the 2D view keeps its grid)
  if (!p.editorView) p.rect(glm::mat3{1.0f}, {glm::vec2{-4000.0f}, glm::vec2{8000.0f}}, n.getColor("backdrop"));
  board(p, xf, {glm::vec2{0.0f}, size}, 11.0f, kPanel, kLine);
  roundRect(p, xf, water, 13.0f, {0.45f * 0.3f, 0.85f * 0.3f, 0.9f * 0.3f, 1.0f});
  roundRect(p, xf, grow(water, -1.5f), 12.0f, kWaterDeep);
  roundRect(p, xf, grow(water, -3.0f), 11.0f, kWater);
  {
    ClipScope clip(p, xf, grow(water, -3.0f));
    // the water's shimmer: large soft lights drifting slowly (layers of faint discs)
    for (int i = 0; i < 5; ++i) {
      const float fi = static_cast<float>(i);
      const glm::vec2 spot{0.5f + 0.34f * std::sin(s.clock * 0.07f + fi * 1.9f), 0.5f + 0.30f * std::cos(s.clock * 0.05f + fi * 2.7f)};
      const float radius = water.size.y * (0.34f + 0.05f * fi);
      const glm::vec2 at = water.pos + water.size * spot;
      // many very faint layers: no edge of any single disc can be seen
      for (int layer = 0; layer < 12; ++layer)
        disc(p, xf, at, radius * (1.0f - 0.075f * static_cast<float>(layer)), {0.35f, 0.85f, 0.9f, 0.0065f}, 40);
    }

    // food
    for (std::size_t i = 0; i < sim.foodPos.size(); ++i) {
      if (sim.foodWait[i] > 0.0f) continue;
      const glm::vec2 fp = origin + sim.foodPos[i] * zoom;
      const float pulse = 1.0f + 0.12f * std::sin(s.clock * 2.4f + static_cast<float>(i));
      disc(p, xf, fp, 8.0f * zoom * pulse, withAlpha(kMint, 0.10f), 16);
      disc(p, xf, fp, 5.2f * zoom * pulse, withAlpha(kMint, 0.16f), 14);
      disc(p, xf, fp, 3.1f * zoom, kMint, 12);
      disc(p, xf, fp - glm::vec2{0.9f, 0.9f} * zoom, 1.1f * zoom, {1.0f, 1.0f, 1.0f, 0.8f}, 8);
    }

    // creatures
    const Creature* leader = nullptr;
    if (s.phase == Phase::Swim && running(&s))
      for (const Creature& c : sim.creatures)
        if (c.eaten > 0 && (!leader || c.eaten > leader->eaten)) leader = &c;
    for (const Creature& c : sim.creatures) {
      const glm::vec2 at = origin + c.pos * zoom;
      const Genome* g = s.pop->find(c.id);
      float alpha = 1.0f, scaleUp = 1.0f;
      const auto parent = s.parentRanks.find(c.id);
      const bool isParent = parent != s.parentRanks.end();
      if (s.phase == Phase::Select && !isParent) {
        alpha = mix(1.0f, 0.16f, smooth(0.1f, 0.55f, stageT));
      } else if (s.phase == Phase::Birth && g && !g->carried) {
        // newborns grow out of nothing; the ones that stayed are simply there
        const float t = smooth(0.0f, 0.8f, stageT);
        alpha = t;
        scaleUp = mix(0.35f, 1.0f, t);
      }
      const float bodyZoom = zoom * scaleUp;
      // shadow: the body's own shape, a little below
      p.polygon(xf * placed(at + glm::vec2{2.5f, 5.0f} * zoom, c.heading, bodyZoom), bodyOutline(c.halfLen, c.halfWid),
                {0.0f, 0.03f, 0.06f, 0.26f * alpha});
      if (c.id == s.selectedId) {
        ring(p, xf, at, c.sense * zoom, 1.0f, {1.0f, 1.0f, 1.0f, 0.16f}, 0.0f, kTau, 64);  // how far it sees
        ring(p, xf, at, (c.halfLen + 9.0f) * bodyZoom, 1.6f, {1.0f, 1.0f, 1.0f, 0.95f});
      } else if (c.id == s.hoverId) {
        ring(p, xf, at, (c.halfLen + 8.0f) * bodyZoom, 1.2f, {1.0f, 1.0f, 1.0f, 0.45f});
      }
      if (g && g->favorite) ring(p, xf, at, (c.halfLen + 13.0f) * bodyZoom, 1.6f, withAlpha(kRose, 0.9f * alpha));
      drawCreature(p, xf, c, at, c.heading, bodyZoom, alpha, c.tired());
      if (c.eatFlash > 0.0f) {
        const float t = 1.0f - c.eatFlash / 0.35f;
        ring(p, xf, at, (c.halfLen + 6.0f + 16.0f * t) * zoom, 1.6f, withAlpha(kMint, 0.8f * (1.0f - t)), 0.0f, kTau, 28);
      }
      if (s.phase == Phase::Select && isParent) {
        const float t = smooth(0.0f, 0.35f, stageT);
        const float r = (c.halfLen + 12.0f) * zoom * mix(1.6f, 1.0f, t);
        ring(p, xf, at, r, 2.0f, withAlpha(kAmber, t));
        drawBadge(p, xf, at + glm::vec2{0.0f, -r - 10.0f}, std::to_string(parent->second + 1), t);
      } else if (&c == leader) {
        drawTag(p, xf, at + glm::vec2{0.0f, -(c.halfLen + 18.0f) * zoom}, "いま1位");
      }
    }
  }

  textLeft(p, xf, water.pos + glm::vec2{12.0f, 9.0f}, kEnvNotes[std::clamp(sim.environment, 0, 2)], 9.0f, withAlpha(kText, 0.75f));
  if (running(&s)) {
    textRight(p, xf, water.pos + water.size - glm::vec2{12.0f, 19.0f}, "個体をクリックすると、くわしく見られます", 8.5f, withAlpha(kText, 0.5f));
  } else {
    textRight(p, xf, water.pos + water.size - glm::vec2{12.0f, 19.0f}, "プレイ（Tab）すると進化が始まります", 8.5f, withAlpha(kText, 0.6f));
  }
  if (!s.banner.empty()) drawBanner(p, xf, water, s);
  if (s.selectedId >= 0) drawCard(p, xf, n, s);
}

// ---- the chart
void drawChart(const Node& n, const glm::mat3& xf, CanvasPainter& p) {
  const glm::vec2 size = n.getVec2("size");
  titledBoard(p, xf, size, "スコアの移り変わり", "1ひきが食べたえさの数");
  const EvoState* s = stateOf(findPond(n));
  const CanvasRect plot{{34.0f, 52.0f}, {size.x - 46.0f, size.y - 76.0f}};
  line(p, xf, {12.0f, 40.0f}, {24.0f, 40.0f}, 2.0f, kAmber);
  textLeft(p, xf, {28.0f, 35.0f}, "最高", 8.5f, kSub);
  line(p, xf, {58.0f, 40.0f}, {70.0f, 40.0f}, 2.0f, kTeal);
  textLeft(p, xf, {74.0f, 35.0f}, "平均", 8.5f, kSub);

  static const std::vector<Record> kNone;
  const std::vector<Record>& history = s ? s->pop->history : kNone;
  float top = 10.0f;
  for (const Record& r : history) top = std::max(top, r.best);
  top = std::ceil(top / 5.0f) * 5.0f;
  for (int i = 0; i < 3; ++i) {
    const float y = plot.pos.y + plot.size.y * (1.0f - static_cast<float>(i) / 2.0f);
    p.rect(xf, {{plot.pos.x, y}, {plot.size.x, 1.0f}}, withAlpha(kLine, 0.9f));
    textRight(p, xf, {plot.pos.x - 5.0f, y - 5.0f}, std::to_string(static_cast<int>(top * static_cast<float>(i) / 2.0f)), 8.0f, kDim);
  }
  if (history.empty()) {
    textIn(p, xf, plot, "最初の世代が終わると、ここに線が出ます", 9.0f, kDim);
    return;
  }
  const std::size_t count = history.size();
  const float span = static_cast<float>(std::max<std::size_t>(count - 1, 9));
  std::vector<glm::vec2> best, mean;
  for (std::size_t i = 0; i < count; ++i) {
    const float x = plot.pos.x + plot.size.x * static_cast<float>(i) / span;
    best.push_back({x, plot.pos.y + plot.size.y * (1.0f - std::clamp(history[i].best / top, 0.0f, 1.0f))});
    mean.push_back({x, plot.pos.y + plot.size.y * (1.0f - std::clamp(history[i].mean / top, 0.0f, 1.0f))});
  }
  const float bottom = plot.pos.y + plot.size.y;
  for (std::size_t i = 0; i + 1 < count; ++i) {
    p.polygon(xf, {mean[i], mean[i + 1], {mean[i + 1].x, bottom}, {mean[i].x, bottom}}, withAlpha(kTeal, 0.10f));
  }
  for (std::size_t i = 0; i + 1 < count; ++i) line(p, xf, best[i], best[i + 1], 1.4f, withAlpha(kAmber, 0.95f));
  for (std::size_t i = 0; i + 1 < count; ++i) line(p, xf, mean[i], mean[i + 1], 1.7f, kTeal);
  disc(p, xf, best.back(), 2.8f, kAmber, 12);
  disc(p, xf, mean.back(), 2.8f, kTeal, 12);
  textLeft(p, xf, {plot.pos.x - 2.0f, bottom + 5.0f}, "第1世代", 8.0f, kDim);
  if (count >= 2) textRight(p, xf, {plot.pos.x + plot.size.x, bottom + 5.0f}, "第" + std::to_string(history.back().generation) + "世代", 8.0f, kDim);
  textRight(p, xf, {size.x - 12.0f, 34.0f}, "最高 " + fixed1(history.back().best) + "   平均 " + fixed1(history.back().mean), 9.5f, kText);
}

// ---- the gene bars
void drawGenes(const Node& n, const glm::mat3& xf, CanvasPainter& p) {
  const glm::vec2 size = n.getVec2("size");
  titledBoard(p, xf, size, "遺伝子の平均", "白い線 = 第1世代。右の数字は動いた量");
  const EvoState* s = stateOf(findPond(n));
  if (!s) return;
  const Population& pop = *s->pop;
  const std::vector<float> means = pop.geneMeans();
  const float head = 17.0f;
  const float row = std::clamp((size.y - 38.0f - head * 2.0f) / static_cast<float>(pop.genes.size()), 16.0f, 26.0f);
  const float labelW = 112.0f, deltaW = 32.0f;
  const float trackX = 12.0f + labelW, trackW = size.x - 24.0f - labelW - deltaW - 4.0f;
  float y = 30.0f;
  std::string group;
  for (std::size_t i = 0; i < pop.genes.size(); ++i) {
    const Gene& gene = pop.genes[i];
    if (gene.group != group) {
      group = gene.group;
      textLeft(p, xf, {12.0f, y + 2.0f}, group == "body" ? "からだ" : "うごき", 9.0f, kTeal);
      p.rect(xf, {{50.0f, y + 8.0f}, {size.x - 62.0f, 1.0f}}, withAlpha(kLine, 0.9f));
      y += head;
    }
    const float mid = y + row * 0.5f;
    textLeft(p, xf, {12.0f, mid - 7.5f}, gene.labelJa, 9.5f, kText);
    const CanvasRect track{{trackX, mid - 5.5f}, {trackW, 5.0f}};
    if (gene.neutral) {
      // color: not a mean but everyone's color side by side (families closing up are easy to see)
      std::vector<float> hues;
      for (const Genome& g : pop.individuals) hues.push_back(g.values[i]);
      std::sort(hues.begin(), hues.end());
      const float chipW = (size.x - 12.0f - trackX) / static_cast<float>(std::max<std::size_t>(hues.size(), 1));
      for (std::size_t h = 0; h < hues.size(); ++h)
        roundRect(p, xf, {{trackX + chipW * static_cast<float>(h), mid - 7.5f}, {chipW - 1.0f, 9.0f}}, 2.0f, hsv(hues[h], 0.62f, 0.97f));
    } else {
      roundRect(p, xf, track, 2.5f, kTrack);
      const float first = pop.firstMeans[i];
      const float now = i < s->shownMeans.size() ? s->shownMeans[i] : means[i];
      const float x0 = track.pos.x + track.size.x * first, x1 = track.pos.x + track.size.x * now;
      const glm::vec4 color = now >= first ? kAmber : kTeal;
      if (std::abs(x1 - x0) > 0.4f) p.rect(xf, {{std::min(x0, x1), track.pos.y}, {std::abs(x1 - x0), track.size.y}}, withAlpha(color, 0.55f));
      p.rect(xf, {{x0 - 0.5f, track.pos.y - 3.0f}, {1.0f, track.size.y + 6.0f}}, {1.0f, 1.0f, 1.0f, 0.55f});
      disc(p, xf, {x1, track.pos.y + track.size.y * 0.5f}, 4.0f, color, 14);
      disc(p, xf, {x1, track.pos.y + track.size.y * 0.5f}, 1.6f, hex(0x0B1322), 10);
      textLeft(p, xf, {track.pos.x, track.pos.y + 6.0f}, gene.lowJa, 7.5f, kDim);
      textRight(p, xf, {track.pos.x + track.size.x, track.pos.y + 6.0f}, gene.highJa, 7.5f, kDim);
      const int change = static_cast<int>(std::lround((means[i] - first) * 100.0f));
      char text[16];
      std::snprintf(text, sizeof(text), "%+d", change);
      textRight(p, xf, {size.x - 12.0f, mid - 8.0f}, change == 0 ? "±0" : text, 9.5f, change == 0 ? kDim : color);
    }
    y += row;
  }
}

// ---- the champions
void drawGallery(const Node& n, const glm::mat3& xf, CanvasPainter& p) {
  const glm::vec2 size = n.getVec2("size");
  titledBoard(p, xf, size, "歴代チャンピオン", "各世代の1位の姿。左が古く、右が新しい");
  const EvoState* s = stateOf(findPond(n));
  if (!s) return;
  const std::vector<Record>& history = s->pop->history;
  if (history.empty()) {
    textLeft(p, xf, {14.0f, size.y * 0.5f + 4.0f}, "世代が終わるたびに、その世代の1位の姿がここに並びます", 9.5f, kDim);
    return;
  }
  const glm::vec2 card{88.0f, size.y - 44.0f};
  const float gap = 7.0f;
  const int fit = std::max(2, static_cast<int>((size.x - 24.0f + gap) / (card.x + gap)));
  // when they no longer fit: the first generation stays at the left (to compare), then the newest
  std::vector<std::size_t> shown;
  if (static_cast<int>(history.size()) <= fit) {
    for (std::size_t i = 0; i < history.size(); ++i) shown.push_back(i);
  } else {
    shown.push_back(0);
    for (std::size_t i = history.size() - static_cast<std::size_t>(fit - 1); i < history.size(); ++i) shown.push_back(i);
  }
  for (std::size_t k = 0; k < shown.size(); ++k) {
    const Record& r = history[shown[k]];
    const CanvasRect c{{12.0f + static_cast<float>(k) * (card.x + gap), 32.0f}, card};
    const bool newest = shown[k] + 1 == history.size();
    board(p, xf, c, 8.0f, hex(0x131E33), newest ? kAmber : kLine, newest ? 1.5f : 1.0f);
    textLeft(p, xf, c.pos + glm::vec2{7.0f, 5.0f}, "第" + std::to_string(r.generation) + "世代", 9.0f, newest ? kAmber : kText);
    const CanvasRect window{c.pos + glm::vec2{6.0f, 20.0f}, {card.x - 12.0f, card.y - 40.0f}};
    roundRect(p, xf, window, 6.0f, withAlpha(kWater, 0.8f));
    Creature look;
    setupCreature(look, r.champion, *s->pop);
    look.phase = s->clock * kTau * look.rate * 0.5f + static_cast<float>(shown[k]);
    drawPortrait(p, xf, look, grow(window, -3.0f));
    textLeft(p, xf, {c.pos.x + 7.0f, c.pos.y + card.y - 16.0f}, "スコア", 7.5f, kSub);
    textRight(p, xf, {c.pos.x + card.x - 7.0f, c.pos.y + card.y - 17.5f}, fixed1(r.best), 9.5f, kText);
    if (k == 0 && shown.size() > 1 && shown[1] != 1) {
      // a mark that generations are left out between the first and the rest
      for (int d = 0; d < 3; ++d) disc(p, xf, {c.pos.x + card.x + gap * 0.5f, c.pos.y + card.y * 0.5f - 6.0f + 6.0f * static_cast<float>(d)}, 1.2f, kDim, 8);
    }
  }
}

// ---- settings
void drawSettings(const Node& n, const glm::mat3& xf, CanvasPainter& p) {
  const glm::vec2 size = n.getVec2("size");
  titledBoard(p, xf, size, "進化のしかた", "次の世代から効きます");
  const Node* pond = findPond(n);
  const EvoState* s = stateOf(pond);
  if (!pond || !s) return;
  const glm::vec2 pointer = localPointer(n, s);
  const char* labels[2] = {"変異の起きやすさ", "変異の大きさ"};
  const char* props[2] = {"mutation_rate", "mutation_strength"};
  const float highs[2] = {0.6f, 0.4f};
  for (int i = 0; i < 2; ++i) {
    const float y = 36.0f + 24.0f * static_cast<float>(i);
    const float value = pond->getFloat(props[i]);
    textLeft(p, xf, {12.0f, y + 2.0f}, labels[i], 9.5f, kText);
    const CanvasRect track{{112.0f, y + 6.0f}, {size.x - 112.0f - 96.0f, 4.0f}};
    roundRect(p, xf, track, 2.0f, kTrack);
    roundRect(p, xf, {track.pos, {std::max(track.size.x * std::clamp(value / highs[i], 0.0f, 1.0f), 3.0f), track.size.y}}, 2.0f, kTeal);
    textRight(p, xf, {size.x - 60.0f, y + 1.0f}, std::to_string(static_cast<int>(std::lround(value * 100.0f))) + "%", 10.0f, kText);
  }
  for (const UiButton& b : settingsButtons(n)) drawButton(p, xf, b, running(s) && b.rect.contains(pointer));
  textLeft(p, xf, {12.0f, 88.0f},
           "子孫が残っている家系  " + std::to_string(s->pop->families()) + " / " + std::to_string(s->pop->size) + "（最初の世代のうち）", 8.5f,
           kSub);
}

// ---- the top bar and the wait panel
void drawWait(CanvasPainter& p, const EvoState& s, const Node& pond) {
  const glm::mat3 id{1.0f};
  const glm::vec2 viewport = CanvasItems::instance().viewport;
  p.rect(id, {glm::vec2{-4000.0f}, glm::vec2{8000.0f}}, {0.02f, 0.04f, 0.08f, 0.62f});
  const glm::vec2 cardSize{370.0f, 172.0f};
  const CanvasRect card{(viewport - cardSize) * 0.5f, cardSize};
  roundRect(p, id, {card.pos + glm::vec2{0.0f, 6.0f}, card.size}, 14.0f, {0.0f, 0.0f, 0.0f, 0.35f});
  board(p, id, card, 13.0f, hex(0x111C30), hex(0x2C4169));
  // the turning mark: part of a ring is bright and goes round
  const glm::vec2 center = card.pos + glm::vec2{36.0f, 38.0f};
  ring(p, id, center, 12.0f, 3.0f, kLine);
  const float spin = s.clock * 5.0f;
  ring(p, id, center, 12.0f, 3.0f, kAmber, spin, spin + kPi * 0.75f, 16);

  const int left = pond.getInt("fast_forward");
  const int done = std::max(0, s.fastTotal - left);
  const int whole = static_cast<int>(s.fastElapsed);
  char clock[16];
  std::snprintf(clock, sizeof(clock), "%d:%02d", whole / 60, whole % 60);
  textLeft(p, id, card.pos + glm::vec2{60.0f, 22.0f}, std::to_string(s.fastTotal) + " 世代ぶん早送りしています", 14.5f, kText);
  textLeft(p, id, card.pos + glm::vec2{60.0f, 44.0f}, std::string("経過 ") + clock, 9.5f, kSub);
  textLeft(p, id, card.pos + glm::vec2{22.0f, 72.0f},
           "第 " + std::to_string(s.pop->generation) + " 世代を計算中（" + std::to_string(std::min(done + 1, s.fastTotal)) + " / " +
               std::to_string(s.fastTotal) + "）",
           11.0f, kAmber);
  textLeft(p, id, card.pos + glm::vec2{22.0f, 90.0f}, "泳がせて成績をつける → 上位を親に選ぶ → 子を生む", 9.0f, kSub);
  const CanvasRect track{card.pos + glm::vec2{22.0f, 110.0f}, {card.size.x - 44.0f, 5.0f}};
  roundRect(p, id, track, 2.5f, hex(0x1B2942));
  const float ratio = (static_cast<float>(done) + s.sim->progress()) / static_cast<float>(std::max(s.fastTotal, 1));
  roundRect(p, id, {track.pos, {std::max(track.size.x * std::clamp(ratio, 0.0f, 1.0f), 5.0f), track.size.y}}, 2.5f, kAmber);
  UiButton cancel;
  cancel.rect = waitCancelRect(viewport);
  cancel.label = "やめる";
  drawButton(p, id, cancel, cancel.rect.contains(s.pointer));
}

void drawControls(const Node& n, const glm::mat3& xf, CanvasPainter& p) {
  const glm::vec2 size = n.getVec2("size");
  const Node* pond = findPond(n);
  const EvoState* s = stateOf(pond);
  textLeft(p, xf, {0.0f, 0.0f}, "進化の池", 22.0f, kText);
  textLeft(p, xf, {0.0f, 29.0f}, "えさをよく食べた個体が親になり、体と動きが世代ごとに変わっていきます", 9.0f, kSub);
  if (!pond || !s) return;

  // the generation and how far it is
  const float cx = size.x * 0.44f, meterW = 200.0f;
  const std::string number = std::to_string(s->pop->generation);
  const float numberW = measureText(p, number, 24.0f).x, sideW = measureText(p, "第", 11.0f).x, tailW = measureText(p, "世代", 11.0f).x;
  float x = cx - (sideW + numberW + tailW + 8.0f) * 0.5f;
  textLeft(p, xf, {x, 9.0f}, "第", 11.0f, kSub);
  textLeft(p, xf, {x + sideW + 4.0f, -3.0f}, number, 24.0f, kText);
  textLeft(p, xf, {x + sideW + numberW + 8.0f, 9.0f}, "世代", 11.0f, kSub);
  const CanvasRect track{{cx - meterW * 0.5f, 28.0f}, {meterW, 3.5f}};
  roundRect(p, xf, track, 1.75f, hex(0x1B2942));
  float ratio = s->sim->progress();
  std::string note = "プレイすると始まります";
  if (running(s)) {
    switch (s->phase) {
      case Phase::Swim:
        note = pond->getBool("paused") ? "一時停止中"
                                       : "世代交代まで のこり " + std::to_string(static_cast<int>(std::ceil(s->sim->duration - s->sim->time))) + " 秒";
        break;
      case Phase::Select:
        ratio = 1.0f;
        note = "世代交代: 親を選んでいます";
        break;
      case Phase::Birth:
        ratio = 0.0f;
        note = "世代交代: 子が生まれました";
        break;
      case Phase::Fast:
        note = "早送り中";
        break;
    }
  }
  roundRect(p, xf, {track.pos, {std::max(track.size.x * ratio, 3.5f), track.size.y}}, 1.75f, kTeal);
  textCenter(p, xf, {cx, 34.0f}, note, 8.0f, kDim);

  // buttons (the speed ones sit in one frame)
  const std::vector<UiButton> buttons = controlsButtons(n, pond, s);
  const glm::vec2 pointer = localPointer(n, s);
  std::optional<CanvasRect> speedFrame;
  for (const UiButton& b : buttons) {
    if (b.id.rfind("speed", 0) != 0) continue;
    if (!speedFrame) speedFrame = b.rect;
    speedFrame->size.x = b.rect.pos.x + b.rect.size.x - speedFrame->pos.x;
  }
  if (speedFrame) board(p, xf, grow(*speedFrame, 2.0f), 7.0f, kPanelHi, kLine);
  for (const UiButton& b : buttons) drawButton(p, xf, b, b.enabled && b.rect.contains(pointer), b.id.rfind("speed", 0) == 0);

  if (running(s) && s->phase == Phase::Fast) drawWait(p, *s, *pond);
}

std::optional<CanvasRect> sizeBounds(const Node& n) { return CanvasRect{glm::vec2{0.0f}, n.getVec2("size")}; }

}  // namespace

// ---- layout shared with the runner (evo_internal.h)
glm::vec2 pondSimSize(const Node& pond) {
  const glm::vec2 inner = glm::max(pond.getVec2("size") - glm::vec2{16.0f}, glm::vec2{32.0f});
  return {std::clamp(640.0f * inner.x / inner.y, 800.0f, 1600.0f), 640.0f};
}

float pondZoom(const Node& pond, glm::vec2 simSize) {
  const glm::vec2 inner = glm::max(pond.getVec2("size") - glm::vec2{16.0f}, glm::vec2{32.0f});
  return std::min(inner.x / simSize.x, inner.y / simSize.y);
}

glm::vec2 pondOrigin(const Node& pond, glm::vec2 simSize) { return (pond.getVec2("size") - simSize * pondZoom(pond, simSize)) * 0.5f; }

std::vector<UiButton> controlsButtons(const Node& n, const Node* pond, const EvoState* s) {
  std::vector<UiButton> out;
  if (!pond) return out;
  const bool play = s && s == activeState();
  const bool fast = play && s->phase == Phase::Fast;
  const float h = 26.0f, y = 6.0f;
  float x = n.getVec2("size").x;
  auto add = [&](std::string id, std::string label, float w, float gap) {
    x -= w;
    UiButton b;
    b.id = std::move(id);
    b.label = std::move(label);
    b.rect = {{x, y}, {w, h}};
    b.enabled = play && !fast;
    x -= gap;
    out.push_back(std::move(b));
    return &out.back();
  };
  add("restart", "最初から", 66.0f, 8.0f);
  add("fast", std::to_string(kFastGenerations) + " 世代すすめる", 112.0f, 10.0f)->primary = true;
  for (int i = 3; i >= 0; --i) {
    UiButton* b = add("speed" + std::to_string(i), "×" + std::to_string(kSpeeds[i]), 32.0f, i == 0 ? 10.0f : 1.0f);
    b->active = pond->getInt("speed") == i;
  }
  add("pause", pond->getBool("paused") ? "つづける" : "一時停止", 66.0f, 8.0f)->active = pond->getBool("paused");
  add("env", std::string("環境: ") + kEnvNames[std::clamp(pond->getInt("environment"), 0, 2)], 142.0f, 0.0f);
  return out;
}

std::vector<UiButton> settingsButtons(const Node& n) {
  std::vector<UiButton> out;
  const float right = n.getVec2("size").x - 12.0f;
  const char* ids[2][2] = {{"rate-", "rate+"}, {"strength-", "strength+"}};
  for (int i = 0; i < 2; ++i) {
    const float y = 34.0f + 24.0f * static_cast<float>(i);
    UiButton minus, plus;
    minus.id = ids[i][0];
    minus.label = "−";
    minus.rect = {{right - 44.0f, y}, {20.0f, 18.0f}};
    plus.id = ids[i][1];
    plus.label = "+";
    plus.rect = {{right - 20.0f, y}, {20.0f, 18.0f}};
    out.push_back(minus);
    out.push_back(plus);
  }
  return out;
}

CanvasRect cardRect(const Node& pond) {
  const glm::vec2 size = pond.getVec2("size");
  const glm::vec2 card{236.0f, 326.0f};
  return {{16.0f, std::max(16.0f, size.y - card.y - 16.0f)}, card};
}

std::vector<UiButton> cardButtons(const Node& pond, const EvoState* s) {
  std::vector<UiButton> out;
  if (!s || s->selectedId < 0) return out;
  const CanvasRect r = cardRect(pond);
  UiButton close;
  close.id = "close";
  close.label = "とじる";
  close.rect = {{r.pos.x + r.size.x - 54.0f, r.pos.y + 6.0f}, {46.0f, 18.0f}};
  out.push_back(close);
  const Genome* g = s->pop->find(s->selectedId);
  UiButton favorite;
  favorite.id = "favorite";
  favorite.label = g && g->favorite ? "お気に入りをやめる" : "お気に入りにする";
  favorite.primary = !(g && g->favorite);
  favorite.rect = {{r.pos.x + 10.0f, r.pos.y + r.size.y - 32.0f}, {r.size.x - 20.0f, 24.0f}};
  out.push_back(favorite);
  return out;
}

CanvasRect waitCancelRect(glm::vec2 viewport) {
  const glm::vec2 cardSize{370.0f, 172.0f};
  const glm::vec2 card = (viewport - cardSize) * 0.5f;
  return {{card.x + (cardSize.x - 84.0f) * 0.5f, card.y + 130.0f}, {84.0f, 26.0f}};
}

void registerDrawers() {
  CanvasItems& items = CanvasItems::instance();
  items.registerType("EvoPond2D", CanvasItemType{drawPond, sizeBounds});
  items.registerType("EvoControls2D", CanvasItemType{drawControls, sizeBounds});
  items.registerType("EvoChart2D", CanvasItemType{drawChart, sizeBounds});
  items.registerType("EvoGenes2D", CanvasItemType{drawGenes, sizeBounds});
  items.registerType("EvoGallery2D", CanvasItemType{drawGallery, sizeBounds});
  items.registerType("EvoSettings2D", CanvasItemType{drawSettings, sizeBounds});
}

}  // namespace devibe::evo
