#pragma once
// The brain: picks an action and learns from the reaction (reinforcement learning).
//
// Q-learning that learns a little on every turn, in the game. The value is a sum of two parts:
//   q[state][action]  how good the action is in that situation (mood x energy x loneliness: 18)
//   habit[action]     a habit that does not depend on the situation
// The habit is there because a table alone does not carry "I was praised for this" over to other
// situations, and the upbringing would only show after hundreds of turns.

#include <array>
#include <string>
#include <vector>

#include "devibe/companion/defs.h"

namespace devibe::companion {

inline constexpr int kMoodBuckets = 3;
inline constexpr int kEnergyBuckets = 3;
inline constexpr int kLonelyBuckets = 2;
inline constexpr int kStateCount = kMoodBuckets * kEnergyBuckets * kLonelyBuckets;

using Traits = std::array<float, kTraitCount>;
using ActionProbs = std::array<float, kActionCount>;

class Brain {
 public:
  explicit Brain(std::uint64_t seed = 0);

  float alpha = 0.3f;          // how fast the table learns
  float habitAlpha = 0.15f;    // how fast the habits learn
  float gamma = 0.5f;          // how much the future counts
  float traitBias = 0.8f;      // how strongly the personality leans the choice
  float repeatPenalty = 0.35f; // makes the same action in a row less likely

  static int bucket(float value, int count);
  static int stateIndex(float mood, float energy, float loneliness);
  // A curious character tries more things (a higher temperature).
  static float temperature(float curiosity);

  float value(int state, int action) const;
  float bestValue(int state) const;
  // The chance of each action now. recent: the last few actions.
  ActionProbs actionProbs(int state, const Traits& traits, const std::vector<int>& recent) const;
  int choose(int state, const Traits& traits, const std::vector<int>& recent);
  // Learns from a reward. Returns how far the result was from what it expected (the TD error).
  float learn(int state, int action, float reward, int nextState);

  std::array<float, kStateCount * kActionCount> q{};
  std::array<float, kActionCount> habit{};
  Rng rng;
};

}  // namespace devibe::companion
