#pragma once
// The pond: creatures whose bodies and swimming come from their genes compete for food for one
// generation, then their results are written into the genes (Genome::fitness).
// No drawing here, so it runs without a window (tests, fast-forward).
//
// Every gene has a gain and a cost, so no gene is simply "more is better":
//   big body      wide mouth                  | heavy, burns stamina just staying alive
//   slim body     less drag                   | small mouth, turns slowly
//   fins          more push                   | drag, each stroke costs stamina (power 1.5)
//   tail          a rudder, less wobble       | drag
//   stroke        speed                       | stamina runs out; an empty tank means crawling
//   gait          alternate = steady speed    | wobble, worse aim
//   agility/sense turns well / sees far       | stamina
// Stroking in the rhythm that fits the fin length (long fins slowly, short fins fast) gives more
// push for the same stamina: two genes must fit together, so getting fast takes generations.

#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/evo/evo_genome.h"

namespace devibe::evo {

// The order of the pond's genes in Genome::values.
namespace PondGene {
enum : int { Size, Slim, FinPairs, FinLength, Tail, Hue, Rate, Power, Gait, Agility, Sense, Roam, Count };
}
std::vector<Gene> pondGenes();

struct Creature {
  int id = 0;  // Genome::id

  // ---- the body, from the genes (drawing and swimming use the same numbers)
  float radius = 14.0f;                   // size as a circle (pond units)
  float halfLen = 14.0f, halfWid = 14.0f; // slim bodies keep the same area
  int finPairs = 2;
  float finLen = 14.0f, tailLen = 8.0f;
  float hue = 0.5f;
  // ---- the swimming, from the genes
  float rate = 1.5f;     // strokes per second
  float power = 0.5f;    // 0.15..1, also how far the fins swing
  float gait = 0.0f;     // 0 = both sides together, 1 = alternate
  float agility = 0.5f;
  float sense = 200.0f;  // how far it notices food
  float roam = 0.5f;     // wandering when no food is in sight: 0 straight, 1 winding
  // ---- worked out from the above
  float mass = 1.0f;
  float rhythm = 0.0f;   // 0..1: how well the stroke rate fits the fin length
  float dragShape = 1.0f;
  float maxTurn = 2.0f;  // rad / s
  float eatRadius = 12.0f;
  float upkeep = 2.0f;      // stamina per second just being alive
  float strokeCost = 2.0f;  // stamina per second for stroking at full force

  // ---- while swimming
  glm::vec2 pos{0.0f};
  float heading = 0.0f, speed = 0.0f;
  float phase = 0.0f;  // of the fin stroke (radians)
  float energy = 100.0f;
  int eaten = 0;
  int target = -1;  // the food it goes for
  float wanderHeading = 0.0f, wanderTimer = 0.0f;
  float eatFlash = 0.0f;  // seconds left of the "just ate" ring (drawing only)

  static constexpr float kBaseRadius = 14.0f;
  static constexpr float kStartEnergy = 100.0f;
  static constexpr float kTiredBelow = 25.0f;
  // 0..1: how much of its force it can use. Drops below kTiredBelow, 0 when the tank is empty.
  float stamina() const { return glm::clamp(energy / kTiredBelow, 0.0f, 1.0f); }
  bool tired() const { return energy < kTiredBelow * 0.5f; }
  glm::vec2 mouth() const { return pos + glm::vec2{std::cos(heading), std::sin(heading)} * (halfLen * 0.7f); }
};

// Body and swimming numbers from the genes (the state is left alone).
void setupCreature(Creature& c, const Genome& g, const Population& pop);

class PondSim {
 public:
  static constexpr float kTick = 1.0f / 30.0f;  // fast-forward uses the same step, so results match
  enum Env : int { Open = 0, Sparse = 1, Patches = 2, EnvCount = 3 };

  // pondSize: pond units. The amount of food follows the area (the default size has 54 pieces).
  PondSim(Population& pop, std::uint64_t seed, glm::vec2 pondSize = {1200.0f, 640.0f});

  // Puts the population's current individuals into the pond.
  void startGeneration();
  void setEnvironment(int env);  // scatters the food again
  bool finished() const { return time >= duration; }
  float progress() const { return glm::clamp(time / duration, 0.0f, 1.0f); }
  void step();
  void runToEnd();
  // Writes the results: food eaten + up to 0.3 for ending near food (so a first generation
  // that eats nothing can still be ranked).
  void scoreGeneration();

  glm::vec2 size{1200.0f, 640.0f};  // pond units
  float duration = 24.0f;           // seconds per generation
  int environment = Open;
  std::vector<Creature> creatures;  // same order as Population::individuals
  std::vector<glm::vec2> foodPos;
  std::vector<float> foodWait;      // > 0: eaten, seconds until it shows up again
  float time = 0.0f;

 private:
  void stepCreature(Creature& c, int index);
  int nearestFood(const Creature& c) const;
  void keepInside(Creature& c);
  void scatterFood();
  glm::vec2 foodSpot();
  glm::vec2 randomSpot(float margin);

  Population* pop_;
  Rng rng_;
  std::uint64_t seed_ = 1;
  int tick_ = 0;
  std::vector<glm::vec2> patches_;
};

}  // namespace devibe::evo
