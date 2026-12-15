#pragma once
// Module "companion": a character that talks through an LLM and whose behavior grows by
// reinforcement learning (a small part for raising sims).
//
// This file: the actions and personality traits, with their numbers. The Godot version
// (KokoroCompanion, addons/kokoro_companion/kokoro_defs.gd) uses the same order and the same
// numbers, so a save file made by one is read by the other. Add new entries at the end only.

#include <array>
#include <cstdint>

namespace devibe::companion {

inline constexpr int kActionCount = 7;
inline constexpr int kTraitCount = 5;

enum Action : int { Cuddle = 0, Play, Study, Help, Prank, Explore, Rest };
enum Trait : int { Affection = 0, Curiosity, Diligence, Mischief, Calm };

extern const std::array<const char*, kActionCount> kActionKeys;
extern const std::array<const char*, kActionCount> kActionLabels;  // Japanese, shown in the game
extern const std::array<const char*, kTraitCount> kTraitKeys;
extern const std::array<const char*, kTraitCount> kTraitLabels;

// Which traits an action belongs to: a praised action makes these traits grow.
extern const float kActionTrait[kActionCount][kTraitCount];
// What an action does to the body and mood: energy, mood, loneliness.
extern const float kActionEffect[kActionCount][3];

// The player's reaction buttons. The value is the reward as it is.
inline constexpr float kPraise = 1.0f;
inline constexpr float kWatch = 0.0f;
inline constexpr float kScold = -1.0f;
// A tone (-1..1) smaller than this counts as "neither".
inline constexpr float kToneDeadzone = 0.15f;

// Random numbers that are the same on every platform (the standard distributions are not).
class Rng {
 public:
  explicit Rng(std::uint64_t seed = 0);
  void reseed(std::uint64_t seed);
  float next01();     // 0 <= x < 1
  int below(int n);   // 0 <= x < n
 private:
  std::uint64_t state_ = 0;
};

}  // namespace devibe::companion
