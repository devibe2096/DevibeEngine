#pragma once
// What the chaser sees (the policy's input). The same order and scaling as the Godot version
// (rl_chase_obs.gd), so the two can share the idea and the JSON format:
//
//   0-1  direction to the runner (unit vector)       2    distance / kDistNorm (max 1)
//   3-4  runner velocity / own top speed (len <= 2, then / 2)
//   5-6  own velocity, scaled the same way            7    1 when no wall is in between
//   8-9  own previous action                          10.. kRayCount wall rays (near = 1, none = 0)
//
// Change anything here and the policy must be trained again (an old JSON is refused by its obs_size
// only when the size changes, so bump kObsVersion when the meaning changes too).

#include <array>

#include "devibe/chase/chase_sim.h"

namespace devibe::chase {

inline constexpr int kRayCount = 16;
inline constexpr float kRayLength = 200.0f;
inline constexpr float kDistNorm = 600.0f;
inline constexpr float kVelClamp = 2.0f;
inline constexpr int kObsSize = 10 + kRayCount;
inline constexpr int kActionSize = 2;
inline constexpr int kObsVersion = 1;

using Observation = std::array<float, kObsSize>;

Observation buildObservation(const ChaseState& s);
// The wall rays alone (for drawing them): distance along ray i, at angle i * 360 / kRayCount.
std::array<float, kRayCount> rayDistances(const ChaseState& s);

}  // namespace devibe::chase
