#include "devibe/chase/chase_obs.h"

#include <algorithm>
#include <cmath>

namespace devibe::chase {

namespace {
glm::vec2 scaledVelocity(glm::vec2 v, float invSpeed) {
  glm::vec2 s = v * invSpeed;
  const float len = glm::length(s);
  if (len > kVelClamp) s *= kVelClamp / len;
  return s / kVelClamp;
}
}  // namespace

std::array<float, kRayCount> rayDistances(const ChaseState& s) {
  std::array<float, kRayCount> out{};
  for (int i = 0; i < kRayCount; ++i) {
    const float a = 2.0f * 3.14159265358979f * static_cast<float>(i) / kRayCount;
    out[static_cast<std::size_t>(i)] = castRay(s.field, s.chaser.pos, {std::cos(a), std::sin(a)}, kRayLength);
  }
  return out;
}

Observation buildObservation(const ChaseState& s) {
  Observation o{};
  const glm::vec2 to = s.runner.pos - s.chaser.pos;
  const float dist = glm::length(to);
  const glm::vec2 dir = dist > 0.001f ? to / dist : glm::vec2{0.0f};
  const float invSpeed = 1.0f / std::max(s.chaser.maxSpeed, 1.0f);
  const glm::vec2 tv = scaledVelocity(s.runner.vel, invSpeed);
  const glm::vec2 sv = scaledVelocity(s.chaser.vel, invSpeed);
  o[0] = dir.x;
  o[1] = dir.y;
  o[2] = std::min(dist / kDistNorm, 1.0f);
  o[3] = tv.x;
  o[4] = tv.y;
  o[5] = sv.x;
  o[6] = sv.y;
  o[7] = lineOfSight(s.field, s.chaser.pos, s.runner.pos) ? 1.0f : 0.0f;
  o[8] = std::clamp(s.prevAction.x, -1.0f, 1.0f);
  o[9] = std::clamp(s.prevAction.y, -1.0f, 1.0f);
  const auto rays = rayDistances(s);
  for (int i = 0; i < kRayCount; ++i) {
    const float d = rays[static_cast<std::size_t>(i)];
    o[static_cast<std::size_t>(10 + i)] = d < kRayLength ? 1.0f - d / kRayLength : 0.0f;
  }
  return o;
}

}  // namespace devibe::chase
