#include "devibe/companion/persona.h"

#include <algorithm>
#include <cmath>

namespace devibe::companion {

namespace {
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
}  // namespace

float Persona::applyAction(int action) {
  const float* effect = kActionEffect[action];
  float reward = 0.0f;
  if (action == Rest) {
    if (energy < 0.34f) reward += 0.3f;         // resting when tired feels good
    else if (energy > 0.67f) reward -= 0.15f;   // resting when full of energy is boring
  } else if (energy + effect[0] < 0.12f) {
    reward -= 0.3f;                             // moved until worn out
  }
  if (action == Cuddle && loneliness >= 0.5f) reward += 0.2f;
  if (action == Play && energy > 0.67f) reward += 0.1f;
  energy = clamp01(energy + effect[0]);
  mood = clamp01(mood + effect[1]);
  loneliness = clamp01(loneliness + effect[2] + kLonelyDrift);
  return reward;
}

Traits Persona::applyFeedback(int action, float playerReward) {
  Traits deltas{};
  for (int t = 0; t < kTraitCount; ++t) {
    const auto i = static_cast<std::size_t>(t);
    const float before = traits[i];
    float value = before + kTraitDecay * (kTraitBaseline - before);
    const float push = kTraitRate * playerReward * kActionTrait[action][t];
    value += push > 0.0f ? push * (1.0f - value) : push * value;
    traits[i] = clamp01(value);
    deltas[i] = traits[i] - before;
  }
  applyAttention(playerReward);
  return deltas;
}

void Persona::applyAttention(float tone) {
  mood = clamp01(mood + 0.15f * tone);
  if (tone > kToneDeadzone) {
    bond = clamp01(bond + 0.03f);
    loneliness = clamp01(loneliness - 0.2f);
  } else if (tone < -kToneDeadzone) {
    bond = clamp01(bond - 0.02f);
    loneliness = clamp01(loneliness - 0.2f);
  } else {
    // just being watched is a little comforting
    bond = clamp01(bond + 0.005f);
    loneliness = clamp01(loneliness - 0.05f);
  }
}

int Persona::dominantTrait() const {
  int best = -1;
  float bestValue = 0.5f;
  for (int t = 0; t < kTraitCount; ++t) {
    if (traits[static_cast<std::size_t>(t)] > bestValue) {
      bestValue = traits[static_cast<std::size_t>(t)];
      best = t;
    }
  }
  return best;
}

const char* Persona::levelWord(float value) {
  if (value >= 0.8f) return "とても強い";
  if (value >= 0.6f) return "強い";
  if (value >= 0.4f) return "ふつう";
  if (value >= 0.2f) return "弱い";
  return "ほとんどない";
}

const char* Persona::moodWord() const { return mood >= 0.67f ? "ごきげん" : mood >= 0.34f ? "ふつう" : "しょんぼり"; }
const char* Persona::energyWord() const { return energy >= 0.67f ? "げんき" : energy >= 0.34f ? "ふつう" : "つかれた"; }
const char* Persona::bondWord() const {
  if (bond >= 0.75f) return "だいすき";
  if (bond >= 0.45f) return "なかよし";
  if (bond >= 0.2f) return "なれてきた";
  return "まだ なれていない";
}

}  // namespace devibe::companion
