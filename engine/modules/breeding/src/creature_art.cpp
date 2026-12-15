#include "devibe/breeding/creature_art.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace devibe::breeding {

namespace {

constexpr float kTau = 6.28318530718f;
const glm::vec3 kDark{0.13f, 0.12f, 0.17f};
const glm::vec3 kEyeWhite{0.98f, 0.98f, 1.0f};
const glm::vec3 kCheek{1.0f, 0.45f, 0.55f};

float gene(const Genes& g, int i) { return static_cast<float>(g[static_cast<std::size_t>(i)]); }

// Where and how the creature stands: every point goes through at() (turn, mirror, hop).
struct Pose {
  glm::vec2 origin{0.0f};
  float cs = 1.0f, sn = 0.0f, flip = 1.0f;
  glm::vec2 at(float x, float y) const {
    const float fx = x * flip;
    return origin + glm::vec2{fx * cs - y * sn, fx * sn + y * cs};
  }
};

struct Brush {
  nodes::CanvasPainter& p;
  const glm::mat3& xf;

  void ellipse(const Pose& pose, float cx, float cy, float rx, float ry, float rot, glm::vec4 color, int sides) const {
    if (rx <= 0.05f || ry <= 0.05f || color.a <= 0.003f) return;
    std::vector<glm::vec2> pts(static_cast<std::size_t>(sides));
    const float cr = std::cos(rot), sr = std::sin(rot);
    for (int i = 0; i < sides; ++i) {
      const float a = kTau * static_cast<float>(i) / static_cast<float>(sides);
      const float px = std::cos(a) * rx, py = std::sin(a) * ry;
      pts[static_cast<std::size_t>(i)] = pose.at(cx + px * cr - py * sr, cy + px * sr + py * cr);
    }
    p.polygon(xf, pts, color);
  }
  void quad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, glm::vec4 color) const { p.polygon(xf, {a, b, c, d}, color); }

  void leg(const Pose& pose, float hipX, float hipY, float ang, float reach, float w, glm::vec4 color) const {
    const float fx = hipX + std::sin(ang) * reach, fy = hipY + std::cos(ang) * reach;
    const float nx = std::cos(ang) * w * 0.5f, ny = -std::sin(ang) * w * 0.5f;
    quad(pose.at(hipX - nx, hipY - ny), pose.at(hipX + nx, hipY + ny), pose.at(fx + nx, fy + ny), pose.at(fx - nx, fy - ny), color);
    ellipse(pose, fx + w * 0.15f, fy - w * 0.18f, w * 0.72f, w * 0.40f, 0.0f, color, 12);
  }
  void ear(const Pose& pose, float bx, float by, float rot, float length, float w, glm::vec4 color, glm::vec4 inner) const {
    const float dx = std::sin(rot), dy = -std::cos(rot);
    ellipse(pose, bx + dx * length * 0.5f, by + dy * length * 0.5f, w, length * 0.5f + w * 0.3f, rot, color, 16);
    if (inner != color) ellipse(pose, bx + dx * length * 0.5f, by + dy * length * 0.5f, w * 0.5f, length * 0.36f, rot, inner, 12);
  }
};

glm::vec4 shade(glm::vec4 c, float k) { return {c.r * k, c.g * k, c.b * k, c.a}; }
glm::vec4 rgba(glm::vec3 c, float a) { return {c.r, c.g, c.b, a}; }

float unit(const Genes& g) { return 20.0f * (0.75f + 0.6f * gene(g, kSize)); }
float tailReach(const Genes& g) {
  const float u = unit(g);
  return std::max(u * 0.2f, u * (0.15f + 1.2f * gene(g, kTail)) * 0.45f);
}

}  // namespace

glm::vec4 bodyColor(const Genes& g) {
  // HSV(hue * 0.9, 0.50, 0.95) -> RGB
  const float h = gene(g, kHue) * 0.9f * 6.0f, s = 0.50f, v = 0.95f;
  const int i = static_cast<int>(std::floor(h)) % 6;
  const float f = h - std::floor(h);
  const float pp = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
  switch (i) {
    case 0: return {v, t, pp, 1.0f};
    case 1: return {q, v, pp, 1.0f};
    case 2: return {pp, v, t, 1.0f};
    case 3: return {pp, q, v, 1.0f};
    case 4: return {t, pp, v, 1.0f};
    default: return {v, pp, q, 1.0f};
  }
}

float stepSpeed(const Genes& g) { return 4.0f + 5.0f * gene(g, kEnergy) - 2.0f * gene(g, kHop); }

float creatureHeight(const Genes& g) {
  const float u = unit(g);
  const float ry = u * (0.72f + 0.28f * gene(g, kRound));
  const float legLen = u * (0.25f + 1.0f * gene(g, kLeg));
  const float earLen = u * (0.22f + 1.15f * gene(g, kEar));
  return legLen + ry * 1.30f + u * 0.56f * 1.74f + earLen;
}

float creatureWidth(const Genes& g) {
  const float u = unit(g);
  const float rx = u * (1.30f - 0.40f * gene(g, kRound));
  return rx * 0.92f + tailReach(g) + rx * 0.72f + u * 0.56f * 1.05f;
}

float creatureCenterShift(const Genes& g) {
  const float u = unit(g);
  const float rx = u * (1.30f - 0.40f * gene(g, kRound));
  const float left = rx * 0.92f + tailReach(g);
  const float right = rx * 0.72f + u * 0.56f * 1.05f;
  return (left - right) * 0.5f;
}

void drawCreature(nodes::CanvasPainter& p, const glm::mat3& xf, const Genes& g, glm::vec2 pos, float scale, float t,
                  float moving, int facing, float alpha) {
  const Brush b{p, xf};
  const float u = unit(g) * scale;
  const float rx = u * (1.30f - 0.40f * gene(g, kRound));
  const float ry = u * (0.72f + 0.28f * gene(g, kRound));
  const float legLen = u * (0.25f + 1.0f * gene(g, kLeg));
  const float legW = u * 0.24f;
  const float phase = t * stepSpeed(g);
  const float hopH = u * (0.08f + 0.85f * gene(g, kHop)) * std::fabs(std::sin(phase)) * moving;
  const float breathe = 1.0f + 0.03f * std::sin(t * 2.0f);
  const float swayRot = std::sin(phase * 0.5f + 0.7f) * 0.16f * gene(g, kSway) * (0.35f + 0.65f * moving);

  glm::vec4 base = bodyColor(g);
  base.a = alpha;
  const glm::vec4 far = shade(base, 0.70f);
  const glm::vec4 belly = glm::mix(base, glm::vec4{1.0f, 1.0f, 1.0f, alpha}, 0.5f);
  const glm::vec4 dark = rgba(kDark, alpha);

  // the shadow stays on the ground and shrinks with the hop
  Pose flat;
  flat.origin = pos;
  const float shadowK = 1.0f - 0.35f * std::clamp(hopH / std::max(u, 0.001f), 0.0f, 1.0f);
  b.ellipse(flat, 0.0f, 0.0f, rx * 0.95f * shadowK, u * 0.16f * shadowK, 0.0f, {0.0f, 0.0f, 0.0f, 0.22f * alpha}, 18);

  Pose pose;
  pose.origin = pos + glm::vec2{0.0f, -hopH};
  pose.cs = std::cos(swayRot * static_cast<float>(facing));
  pose.sn = std::sin(swayRot * static_cast<float>(facing));
  pose.flip = static_cast<float>(facing);

  const float bodyY = -(legLen + ry * 0.80f);
  const float hipY = bodyY + ry * 0.55f;
  const float reach = legLen + ry * 0.25f;
  const float swing = std::sin(phase) * 0.55f * moving;

  // tail (behind the body)
  const float tailLen = u * (0.15f + 1.2f * gene(g, kTail));
  for (int i = 0; i < 5; ++i) {
    const float f = static_cast<float>(i) / 4.0f;
    const float ang = 0.6f + 0.5f * f + std::sin(phase * 0.9f + 1.0f) * 0.25f * f;
    const float r = u * 0.20f * (1.0f - 0.55f * f);
    b.ellipse(pose, -rx * 0.92f - std::cos(ang) * tailLen * f, bodyY - ry * 0.15f - std::sin(ang) * tailLen * f, r, r, 0.0f,
              i < 4 ? far : belly, 12);
  }

  // far legs
  b.leg(pose, rx * 0.40f, hipY, -swing, reach, legW, far);
  b.leg(pose, -rx * 0.56f, hipY, swing, reach, legW, far);

  // body, belly, spots
  b.ellipse(pose, 0.0f, bodyY, rx, ry * breathe, 0.0f, base, 28);
  b.ellipse(pose, rx * 0.05f, bodyY + ry * 0.30f, rx * 0.72f, ry * 0.58f, 0.0f, belly, 22);
  if (gene(g, kPattern) > 0.2f) {
    const float k = (gene(g, kPattern) - 0.2f) / 0.8f;
    glm::vec4 spot = shade(base, 0.62f);
    spot.a = alpha * (0.35f + 0.65f * k);
    const float sr = ry * (0.12f + 0.20f * k);
    b.ellipse(pose, -rx * 0.50f, bodyY - ry * 0.22f, sr, sr, 0.0f, spot, 14);
    b.ellipse(pose, -rx * 0.05f, bodyY - ry * 0.52f, sr * 0.8f, sr * 0.8f, 0.0f, spot, 14);
    b.ellipse(pose, -rx * 0.72f, bodyY + ry * 0.18f, sr * 0.6f, sr * 0.6f, 0.0f, spot, 12);
  }

  // near legs
  b.leg(pose, rx * 0.56f, hipY, swing, reach, legW, base);
  b.leg(pose, -rx * 0.40f, hipY, -swing, reach, legW, base);

  // head and ears
  const float hr = u * 0.56f;
  const float hx = rx * 0.72f;
  const float hy = bodyY - ry * 0.50f;
  const float earLen = u * (0.22f + 1.15f * gene(g, kEar));
  const float earW = u * 0.18f + earLen * 0.08f;
  const float earWob = std::sin(phase + 0.5f) * 0.08f * moving;
  b.ear(pose, hx - hr * 0.38f, hy - hr * 0.62f, -0.45f + earWob, earLen, earW, far, far);
  b.ellipse(pose, hx, hy, hr, hr, 0.0f, base, 24);
  b.ear(pose, hx + hr * 0.10f, hy - hr * 0.74f, -0.12f + earWob, earLen, earW, base, belly);

  // face: cheeks (friendly), eyes (lively = wide open), brows (bold = slanted), nose
  const float cheekA = std::clamp((gene(g, kSocial) - 0.3f) * 0.9f, 0.0f, 0.6f);
  if (cheekA > 0.02f) b.ellipse(pose, hx + hr * 0.30f, hy + hr * 0.36f, hr * 0.20f, hr * 0.15f, 0.0f, rgba(kCheek, cheekA * alpha), 12);
  const float ex = hx + hr * 0.38f;
  const float ey = hy - hr * 0.10f;
  const float open = 0.55f + 0.45f * gene(g, kEnergy);
  b.ellipse(pose, ex, ey, hr * 0.27f, hr * 0.27f * open, 0.0f, rgba(kEyeWhite, alpha), 16);
  b.ellipse(pose, ex + hr * 0.06f, ey + hr * 0.01f, hr * 0.17f, hr * 0.17f * open, 0.0f, dark, 14);
  b.ellipse(pose, ex + hr * 0.01f, ey - hr * 0.07f * open, hr * 0.06f, hr * 0.06f, 0.0f, {1.0f, 1.0f, 1.0f, alpha}, 8);
  const float brow = (gene(g, kBold) - 0.5f) * hr * 0.36f;
  const float bt = hr * 0.045f;
  b.quad(pose.at(ex - hr * 0.30f, ey - hr * 0.44f - brow - bt), pose.at(ex + hr * 0.30f, ey - hr * 0.44f + brow - bt),
         pose.at(ex + hr * 0.30f, ey - hr * 0.44f + brow + bt), pose.at(ex - hr * 0.30f, ey - hr * 0.44f - brow + bt), dark);
  b.ellipse(pose, hx + hr * 0.93f, hy + hr * 0.14f, hr * 0.11f, hr * 0.09f, 0.0f, dark, 10);
}

}  // namespace devibe::breeding
