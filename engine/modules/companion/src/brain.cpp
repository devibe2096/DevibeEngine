#include "devibe/companion/brain.h"

#include <algorithm>
#include <cmath>

namespace devibe::companion {

Brain::Brain(std::uint64_t seed) : rng(seed) {}

int Brain::bucket(float value, int count) {
  const float v = std::clamp(value, 0.0f, 0.9999f);
  return std::clamp(static_cast<int>(std::floor(v * static_cast<float>(count))), 0, count - 1);
}

int Brain::stateIndex(float mood, float energy, float loneliness) {
  const int m = bucket(mood, kMoodBuckets);
  const int e = bucket(energy, kEnergyBuckets);
  const int l = bucket(loneliness, kLonelyBuckets);
  return (m * kEnergyBuckets + e) * kLonelyBuckets + l;
}

float Brain::temperature(float curiosity) {
  const float c = std::clamp(curiosity, 0.0f, 1.0f);
  return 0.25f + (0.6f - 0.25f) * c;
}

float Brain::value(int state, int action) const {
  return q[static_cast<std::size_t>(state * kActionCount + action)] + habit[static_cast<std::size_t>(action)];
}

float Brain::bestValue(int state) const {
  float best = value(state, 0);
  for (int a = 1; a < kActionCount; ++a) best = std::max(best, value(state, a));
  return best;
}

ActionProbs Brain::actionProbs(int state, const Traits& traits, const std::vector<int>& recent) const {
  const float temp = temperature(traits[Curiosity]);
  ActionProbs logits{};
  float top = -1.0e30f;
  for (int a = 0; a < kActionCount; ++a) {
    float lean = 0.0f;
    for (int t = 0; t < kTraitCount; ++t) lean += (traits[static_cast<std::size_t>(t)] - 0.5f) * kActionTrait[a][t];
    float logit = (value(state, a) + traitBias * lean) / temp;
    logit -= repeatPenalty * static_cast<float>(std::count(recent.begin(), recent.end(), a));
    logits[static_cast<std::size_t>(a)] = logit;
    top = std::max(top, logit);
  }
  float total = 0.0f;
  for (float& l : logits) {
    l = std::exp(l - top);
    total += l;
  }
  for (float& l : logits) l /= total;
  return logits;
}

int Brain::choose(int state, const Traits& traits, const std::vector<int>& recent) {
  const ActionProbs probs = actionProbs(state, traits, recent);
  const float roll = rng.next01();
  float acc = 0.0f;
  for (int a = 0; a < kActionCount; ++a) {
    acc += probs[static_cast<std::size_t>(a)];
    if (roll < acc) return a;
  }
  return kActionCount - 1;
}

float Brain::learn(int state, int action, float reward, int nextState) {
  const float error = reward + gamma * bestValue(nextState) - value(state, action);
  q[static_cast<std::size_t>(state * kActionCount + action)] += alpha * error;
  habit[static_cast<std::size_t>(action)] += habitAlpha * error;
  return error;
}

}  // namespace devibe::companion
