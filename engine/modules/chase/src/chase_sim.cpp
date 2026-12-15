#include "devibe/chase/chase_sim.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace devibe::chase {

namespace {
constexpr float kPi = 3.14159265358979f;

glm::vec2 clampLength(glm::vec2 v, float maxLen) {
  const float len = glm::length(v);
  return len > maxLen && len > 0.0f ? v * (maxLen / len) : v;
}

glm::vec2 normalizedOrZero(glm::vec2 v) {
  const float len = glm::length(v);
  return len > 1e-5f ? v / len : glm::vec2{0.0f};
}

// Ray against a box: the distance where the ray enters it (0 when it starts inside), or -1.
float rayBox(glm::vec2 from, glm::vec2 dir, const Wall& w) {
  float tMin = 0.0f, tMax = std::numeric_limits<float>::max();
  for (int axis = 0; axis < 2; ++axis) {
    if (std::fabs(dir[axis]) < 1e-8f) {
      if (from[axis] < w.min[axis] || from[axis] > w.max[axis]) return -1.0f;
      continue;
    }
    float t1 = (w.min[axis] - from[axis]) / dir[axis];
    float t2 = (w.max[axis] - from[axis]) / dir[axis];
    if (t1 > t2) std::swap(t1, t2);
    tMin = std::max(tMin, t1);
    tMax = std::min(tMax, t2);
    if (tMin > tMax) return -1.0f;
  }
  return tMin;
}

// Pushes a circle out of a box. Returns the push direction (zero when not touching).
glm::vec2 pushOut(glm::vec2& pos, float radius, const Wall& w) {
  const glm::vec2 q = glm::clamp(pos, w.min, w.max);
  const glm::vec2 d = pos - q;
  const float dist = glm::length(d);
  if (dist >= radius) return glm::vec2{0.0f};
  if (dist > 1e-5f) {
    const glm::vec2 n = d / dist;
    pos = q + n * radius;
    return n;
  }
  // the center is inside the box: leave by the nearest side
  const float left = pos.x - w.min.x, right = w.max.x - pos.x, top = pos.y - w.min.y, bottom = w.max.y - pos.y;
  const float m = std::min({left, right, top, bottom});
  if (m == left) { pos.x = w.min.x - radius; return {-1.0f, 0.0f}; }
  if (m == right) { pos.x = w.max.x + radius; return {1.0f, 0.0f}; }
  if (m == top) { pos.y = w.min.y - radius; return {0.0f, -1.0f}; }
  pos.y = w.max.y + radius;
  return {0.0f, 1.0f};
}

Wall box(float x, float y, float w, float h) { return Wall{{x, y}, {x + w, y + h}}; }

std::uint32_t xorshift(std::uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}
float random01(std::uint32_t& s) { return static_cast<float>(xorshift(s) & 0xFFFFFF) / static_cast<float>(0x1000000); }
}  // namespace

void stepAgent(Agent& a, glm::vec2 dir, const Field& field, float dt) {
  const glm::vec2 wanted = clampLength(dir, 1.0f) * a.maxSpeed;
  a.vel += clampLength(wanted - a.vel, a.accel * dt);
  a.pos += a.vel * dt;
  for (int pass = 0; pass < 2; ++pass) {  // twice, so corners between two walls settle
    for (const Wall& w : field.walls) {
      const glm::vec2 n = pushOut(a.pos, a.radius, w);
      const float into = glm::dot(a.vel, n);
      if (into < 0.0f) a.vel -= n * into;
    }
  }
  for (int axis = 0; axis < 2; ++axis) {
    const float lo = a.radius, hi = field.size[axis] - a.radius;
    if (a.pos[axis] < lo) { a.pos[axis] = lo; a.vel[axis] = std::max(a.vel[axis], 0.0f); }
    if (a.pos[axis] > hi) { a.pos[axis] = hi; a.vel[axis] = std::min(a.vel[axis], 0.0f); }
  }
}

float castRay(const Field& field, glm::vec2 from, glm::vec2 dir, float maxLen) {
  float best = maxLen;
  for (int axis = 0; axis < 2; ++axis) {  // the border (from inside)
    if (dir[axis] > 1e-8f) best = std::min(best, (field.size[axis] - from[axis]) / dir[axis]);
    else if (dir[axis] < -1e-8f) best = std::min(best, -from[axis] / dir[axis]);
  }
  for (const Wall& w : field.walls) {
    const float t = rayBox(from, dir, w);
    if (t >= 0.0f) best = std::min(best, t);
  }
  return std::max(best, 0.0f);
}

bool lineOfSight(const Field& field, glm::vec2 a, glm::vec2 b) {
  const glm::vec2 d = b - a;
  const float len = glm::length(d);
  if (len < 1e-5f) return true;
  const glm::vec2 dir = d / len;
  for (const Wall& w : field.walls) {
    const float t = rayBox(a, dir, w);
    if (t >= 0.0f && t < len) return false;
  }
  return true;
}

bool blocked(const Field& field, glm::vec2 p, float margin) {
  if (p.x < margin || p.y < margin || p.x > field.size.x - margin || p.y > field.size.y - margin) return true;
  for (const Wall& w : field.walls)
    if (p.x > w.min.x - margin && p.x < w.max.x + margin && p.y > w.min.y - margin && p.y < w.max.y + margin) return true;
  return false;
}

float RunnerBot::random01() { return chase::random01(rng_); }

glm::vec2 RunnerBot::decide(const Agent& self, const Agent& chaser, const Field& field, float skill, float dt) {
  skill = std::clamp(skill, 0.0f, 1.0f);
  wanderTime_ -= dt;
  if (wanderTime_ <= 0.0f) {  // a new idea of where to go now and then
    const float a = random01() * 2.0f * kPi;
    wander_ = {std::cos(a), std::sin(a)};
    wanderTime_ = 0.6f + random01() * 1.8f;
  }
  const glm::vec2 away = normalizedOrZero(self.pos - chaser.pos);
  const float dist = glm::length(self.pos - chaser.pos);
  // fleeing matters more when the chaser is near
  const float danger = std::clamp(1.0f - dist / 500.0f, 0.0f, 1.0f);
  const float fleeWeight = skill * (0.6f + 1.4f * danger);
  const float wanderWeight = 0.25f + (1.0f - skill);
  const glm::vec2 heading = normalizedOrZero(self.vel);
  // near the border, pull back toward the middle before a corner traps it (the chaser only has to
  // walk into a corner after it)
  const float border = std::min({self.pos.x, self.pos.y, field.size.x - self.pos.x, field.size.y - self.pos.y});
  const float edge = std::clamp(1.0f - (border - self.radius) / 220.0f, 0.0f, 1.0f);
  const glm::vec2 toCenter = normalizedOrZero(field.size * 0.5f - self.pos);
  constexpr int kDirs = 16;
  constexpr float kLook = 160.0f;
  glm::vec2 best{0.0f};
  float bestScore = -std::numeric_limits<float>::max();
  for (int i = 0; i < kDirs; ++i) {
    const float a = 2.0f * kPi * static_cast<float>(i) / kDirs;
    const glm::vec2 c{std::cos(a), std::sin(a)};
    const float clear = castRay(field, self.pos, c, kLook) / kLook;  // 1 = open, 0 = a wall right here
    float score = fleeWeight * glm::dot(c, away) + wanderWeight * glm::dot(c, wander_) + 0.3f * glm::dot(c, heading);
    score += 1.2f * clear - (clear < 0.25f ? 2.0f : 0.0f);
    score += skill * 1.6f * edge * edge * glm::dot(c, toCenter);
    if (score > bestScore) { bestScore = score; best = c; }
  }
  return best;
}

void randomStart(ChaseState& s, std::uint32_t& seed, float minDistance) {
  if (seed == 0) seed = 1;
  auto freeSpot = [&](float radius) {
    for (int tries = 0; tries < 200; ++tries) {
      const glm::vec2 p{radius + random01(seed) * (s.field.size.x - 2.0f * radius),
                        radius + random01(seed) * (s.field.size.y - 2.0f * radius)};
      if (!blocked(s.field, p, radius + 4.0f)) return p;
    }
    return s.field.size * 0.5f;
  };
  s.runner.pos = freeSpot(s.runner.radius);
  glm::vec2 c = freeSpot(s.chaser.radius);
  for (int tries = 0; tries < 50 && glm::length(c - s.runner.pos) < minDistance; ++tries) c = freeSpot(s.chaser.radius);
  s.chaser.pos = c;
  s.runner.vel = s.chaser.vel = glm::vec2{0.0f};
  s.prevAction = glm::vec2{0.0f};
  s.time = 0.0f;
  s.caught = false;
}

void stepPhysics(ChaseState& s, glm::vec2 runnerDir, glm::vec2 chaserAction) {
  stepAgent(s.runner, runnerDir, s.field, kPhysicsDt);
  stepAgent(s.chaser, chaserAction, s.field, kPhysicsDt);
  s.time += kPhysicsDt;
  if (glm::length(s.runner.pos - s.chaser.pos) < s.runner.radius + s.chaser.radius) s.caught = true;
}

Field presetField(int index) {
  Field f;
  const int n = presetFieldCount();
  switch (((index % n) + n) % n) {
    case 0:  // four pillars
      f.walls = {box(280, 160, 120, 120), box(880, 160, 120, 120), box(280, 440, 120, 120), box(880, 440, 120, 120)};
      break;
    case 1:  // a cross in the middle and two side blocks
      f.walls = {box(600, 180, 80, 360), box(420, 320, 440, 80), box(140, 300, 120, 120), box(1020, 300, 120, 120)};
      break;
    case 2:  // long walls with gaps (rooms)
      f.walls = {box(400, 0, 40, 260), box(400, 400, 40, 320), box(840, 0, 40, 420), box(840, 560, 40, 160),
                 box(560, 340, 160, 40)};
      break;
    default:  // open field
      break;
  }
  return f;
}

int presetFieldCount() { return 4; }

glm::vec2 directChase(const ChaseState& s) { return normalizedOrZero(s.runner.pos - s.chaser.pos); }

}  // namespace devibe::chase
