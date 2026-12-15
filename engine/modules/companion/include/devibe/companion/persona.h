#pragma once
// Personality (changes slowly) and body / mood (change quickly).
// The personality moves only by the player's reactions, not by the body's own rewards (being
// tired and so on): otherwise it would settle by itself and would not feel "raised".

#include <string>

#include "devibe/companion/brain.h"

namespace devibe::companion {

class Persona {
 public:
  // How strongly one reaction moves a trait (reaction 1.0, link 1.0). Harder near 0 and 1.
  static constexpr float kTraitRate = 0.08f;
  // The pull back to "ordinary" on every turn: only traits that keep being fed stay strong.
  // Without it every trait with a small link ends at 100 and the upbringing no longer shows.
  static constexpr float kTraitDecay = 0.015f;
  static constexpr float kTraitBaseline = 0.4f;
  // Loneliness grows by this on every turn.
  static constexpr float kLonelyDrift = 0.04f;

  Traits traits{0.4f, 0.4f, 0.4f, 0.4f, 0.4f};
  float mood = 0.6f;
  float energy = 0.8f;
  float loneliness = 0.3f;
  float bond = 0.2f;  // 0 = not used to the player yet, 1 = loves the player

  int state() const { return Brain::stateIndex(mood, energy, loneliness); }
  // Too tired to move: no choice is made, the character just sleeps. Without this a praised
  // action would be repeated forever at energy 0.
  bool exhausted() const { return energy <= 0.05f; }

  // Puts the result of an action into body and mood; returns the body's own reward (about -0.3..0.3).
  float applyAction(int action);
  // Puts the player's reaction (-1..1) into traits, mood and bond; returns how each trait moved.
  Traits applyFeedback(int action, float playerReward);
  // The tone (-1..1) of plain talk (not a reaction to an action): mood and bond only.
  void applyAttention(float tone);

  // The strongest trait, or -1 when none is above 0.5.
  int dominantTrait() const;
  static const char* levelWord(float value);
  const char* moodWord() const;
  const char* energyWord() const;
  const char* bondWord() const;
};

}  // namespace devibe::companion
