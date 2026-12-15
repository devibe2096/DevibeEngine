#pragma once
// Module "evolution": the evolutionary algorithm itself (select -> cross over -> mutate).
// It knows nothing about drawing or about the pond: a raising sim gives it its own list of genes,
// writes each individual's result into Genome::fitness, and asks for the next generation.
//
//   Population pop(genes, 24, seed);
//   ... evaluate, write pop.individuals[i].fitness ...
//   const Record& r = pop.finishGeneration();  // ranks, picks the parents, keeps a record
//   pop.breedNext();                           // replaces the individuals with the next generation
//
// The same seed always gives the same evolution (on every machine: no std:: distributions).

#include <cstdint>
#include <string>
#include <vector>

namespace devibe::evo {

// Small repeatable random numbers (splitmix64).
class Rng {
 public:
  explicit Rng(std::uint64_t seed = 1) { reseed(seed); }
  void reseed(std::uint64_t seed) { state_ = seed * 0x9E3779B97F4A7C15ull + 0x1234567ull; hasSpare_ = false; }
  std::uint64_t next();
  float uniform();                    // [0, 1)
  float range(float lo, float hi);    // [lo, hi)
  int below(int count);               // 0 .. count-1
  float normal(float mean, float deviation);

 private:
  std::uint64_t state_ = 0;
  bool hasSpare_ = false;
  float spare_ = 0.0f;
};

// One gene: its name and how its 0..1 value becomes a real number.
struct Gene {
  std::string key;      // for code: "size"
  std::string labelJa;  // shown on screen
  std::string group;    // "body" / "move"
  float low = 0.0f, high = 1.0f;  // the real value at 0 and at 1
  std::string lowJa, highJa;      // what the two ends mean (shown under the bar)
  int steps = 0;         // >= 2: whole steps (number of fin pairs), 0: continuous
  bool neutral = false;  // does not change the result (color: shows the family)
  bool circular = false; // 0 and 1 are the same place (hue): a mutation past the end wraps around

  float express(float t) const;
};

// One individual: its genes (all 0..1, in the order of Population::genes) and its family record.
struct Genome {
  int id = 0;
  std::vector<float> values;
  int born = 1;                 // generation it was born in (1 = first)
  int parentA = -1, parentB = -1;
  int founder = 0;              // the first-generation ancestor (through parent A)
  float fitness = 0.0f;         // written by whoever evaluates it
  int rank = -1;                // 0 = best, -1 = not ranked yet
  bool favorite = false;        // picked by the player: always a parent, and stays in the next generation
  bool carried = false;         // stayed from the generation before
  int mutations = 0;            // genes changed at birth
};

// A finished generation (for the chart and the champion gallery).
struct Record {
  int generation = 1;
  float best = 0.0f, mean = 0.0f;
  Genome champion;
  std::vector<float> geneMeans;  // 0..1 per gene
  std::vector<int> parents;      // ids, best first
  int families = 0;              // how many first-generation ancestors still have descendants
};

class Population {
 public:
  Population(std::vector<Gene> geneList, int populationSize, std::uint64_t seed);

  // Starts over from a random first generation.
  void reset(std::uint64_t seed);
  int geneIndex(const std::string& key) const;  // -1 when there is no such gene
  // The gene as the real number it stands for.
  float value(const Genome& g, int gene) const { return genes[static_cast<std::size_t>(gene)].express(g.values[static_cast<std::size_t>(gene)]); }
  std::vector<float> geneMeans() const;
  // Indices into `individuals`, best first (ties: lower id first, so the order never depends on chance).
  std::vector<int> ranked() const;
  int families() const;
  Genome* find(int id);
  const Genome* find(int id) const;

  // Closes the generation: ranks, picks the parents (the best parentCount + the favorites), records it.
  const Record& finishGeneration();
  // Replaces the individuals with the next generation. Call after finishGeneration().
  void breedNext();

  std::vector<Gene> genes;
  int size = 24;
  int parentCount = 6;
  int eliteCount = 2;            // the best ones stay as they are
  float mutationRate = 0.18f;    // chance per gene
  float mutationStrength = 0.12f;  // standard deviation added to the 0..1 value
  std::vector<Genome> individuals;
  int generation = 1;
  std::vector<Record> history;   // oldest first
  std::vector<float> firstMeans; // gene means of the first generation (the baseline shown in the bars)

 private:
  Genome makeChild(const std::vector<const Genome*>& parents);
  int pickParent(int count, int skip);
  Rng rng_;
  int nextId_ = 1;
};

}  // namespace devibe::evo
