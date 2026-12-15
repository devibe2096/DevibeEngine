#include "devibe/companion/defs.h"

#include <chrono>

namespace devibe::companion {

const std::array<const char*, kActionCount> kActionKeys = {"cuddle", "play", "study", "help", "prank", "explore", "rest"};
const std::array<const char*, kActionCount> kActionLabels = {"あまえる", "あそぶ",   "べんきょう", "おてつだい",
                                                             "いたずら", "たんけん", "ひとやすみ"};
const std::array<const char*, kTraitCount> kTraitKeys = {"affection", "curiosity", "diligence", "mischief", "calm"};
const std::array<const char*, kTraitCount> kTraitLabels = {"あまえんぼ", "こうきしん", "まじめ", "やんちゃ", "おだやか"};

// columns: affection, curiosity, diligence, mischief, calm
const float kActionTrait[kActionCount][kTraitCount] = {
    {1.0f, 0.0f, 0.0f, 0.0f, 0.2f},   // cuddle
    {0.1f, 0.4f, 0.0f, 0.4f, 0.0f},   // play
    {0.0f, 0.3f, 1.0f, 0.0f, 0.1f},   // study
    {0.4f, 0.0f, 0.7f, 0.0f, 0.2f},   // help
    {0.0f, 0.2f, 0.0f, 1.0f, -0.3f},  // prank
    {0.0f, 1.0f, 0.0f, 0.2f, 0.0f},   // explore
    {0.0f, 0.0f, 0.0f, 0.0f, 1.0f},   // rest
};

// columns: energy, mood, loneliness
const float kActionEffect[kActionCount][3] = {
    {-0.03f, 0.05f, -0.35f},  // cuddle
    {-0.15f, 0.10f, 0.05f},   // play
    {-0.18f, -0.05f, 0.08f},  // study
    {-0.14f, 0.02f, -0.05f},  // help
    {-0.10f, 0.12f, -0.05f},  // prank
    {-0.20f, 0.08f, 0.10f},   // explore
    {0.40f, 0.03f, 0.08f},    // rest
};

Rng::Rng(std::uint64_t seed) { reseed(seed); }

void Rng::reseed(std::uint64_t seed) {
  if (seed == 0) seed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
  state_ = seed;
  for (int i = 0; i < 4; ++i) next01();  // close seeds give far results
}

// splitmix64
float Rng::next01() {
  state_ += 0x9E3779B97F4A7C15ull;
  std::uint64_t z = state_;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  z ^= z >> 31;
  return static_cast<float>(z >> 40) / 16777216.0f;  // 24 bits: exact in a float
}

int Rng::below(int n) {
  if (n <= 1) return 0;
  const int v = static_cast<int>(next01() * static_cast<float>(n));
  return v >= n ? n - 1 : v;
}

}  // namespace devibe::companion
