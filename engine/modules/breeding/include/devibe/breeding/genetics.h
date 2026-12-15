#pragma once
// Module "breeding": genes, breeding (crossover + mutation), trials, selection and the family tree.
// Pure logic: no drawing, no nodes. The same rules as the Godot version (BreedLab, addons/breed_core):
// with the same seed and the same steps both give the same creatures, bit for bit. For that the
// random numbers are our own (xorshift32, only + and *), genes are doubles snapped to 1/1048576,
// and the order of every calculation matches the GDScript.
//
//   Evolution evo;
//   evo.reset(1234);                       // 12 founders
//   int child = evo.breedPair(a, b, true); // pair two: a child goes into the nest (next generation)
//   evo.runTrial();                        // rank the generation, mark the top half "selected"
//   evo.fillNest();                        // fill the nest from pairs of selected creatures
//   evo.advance();                         // the nest becomes the next generation
//
// Genes are 0..1. Add new ones at the end only (saved data and the Godot version use the order).

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace devibe::breeding {

inline constexpr int kGeneCount = 16;
enum Gene : int {
  kSize, kRound, kLeg, kEar, kTail, kHue, kPattern,  // looks
  kPower, kAgility, kStamina, kSense,                // ability
  kBold, kSocial, kEnergy,                           // personality
  kHop, kSway,                                       // movement
};
using Genes = std::array<double, kGeneCount>;

inline constexpr int kGroupCount = 4;  // 見た目・能力・性格・動き
inline constexpr int kStatCount = 4;
enum Stat : int { kSpeed, kJump, kTough, kPerception };
inline constexpr int kTrialCount = 4;  // trial index = the stat it measures

const char* geneLabel(int gene);    // "体の大きさ" ...
int geneGroup(int gene);            // 0..3
const char* groupLabel(int group);  // "見た目" ...
const char* statLabel(int stat);    // "走力" ...
const char* trialLabel(int trial);  // "草原レース" ...
const char* trialHint(int trial);

// Snaps a gene to 1/1048576 steps (so saving as JSON and loading never shifts a bit).
double snapGene(double v);
// Ability 0..100. Every gene helps one ability and hurts another (long legs: fast, but cold).
double stat(const Genes& g, int which);
// Words like "大胆・元気" from the three personality genes (the two furthest from the middle).
std::string personality(const Genes& g);

class Rng {
 public:
  explicit Rng(std::int64_t seed = 1) { reseed(seed); }
  void reseed(std::int64_t seed);
  std::uint32_t nextU32();
  double f();           // [0, 1)
  int rangeI(int n);    // 0 .. n-1
  double gauss();       // mean 0, variance 1 (sum of four uniforms)
  std::uint32_t state() const { return state_; }
  void setState(std::uint32_t s) { state_ = s == 0 ? 1 : s; }

 private:
  std::uint32_t state_ = 1;
};

enum class Origin : std::uint8_t { None, A, B, Blend };
enum class Mutation : std::uint8_t { None, Small, Big };

struct Creature {
  int id = 0;
  std::string name;
  int generation = 1;          // founders are 1
  int parentA = 0, parentB = 0;  // 0 = founder
  Genes genes{};
  std::array<Origin, kGeneCount> origin{};      // per gene: which parent it came from
  std::array<Mutation, kGeneCount> mutation{};  // per gene: mutated?
  double score = -1.0;  // trial score (-1 = not yet)
  int rank = -1;        // 0 = first
  bool selected = false;
  bool byPlayer = false;  // bred by the player's pairing

  double stat(int which) const { return breeding::stat(genes, which); }
  int mutationCount() const;
};

struct HistoryEntry {
  int generation = 1;
  int trial = 0;
  double best = 0.0, avg = 0.0;
  int champion = 0;
  Genes geneAvg{};
};

class Evolution {
 public:
  static constexpr double kBigMutationRate = 0.02;
  static constexpr double kBigMutationStrength = 0.30;
  static constexpr double kTrialNoise = 0.04;

  int populationSize = 12;
  double mutationRate = 0.15;      // chance per gene of a small mutation
  double mutationStrength = 0.08;  // its size
  int trial = 0;

  int generation = 1;
  std::vector<int> population;  // ids of the current generation
  std::vector<int> nest;        // ids of the children for the next one
  bool trialDone = false;
  std::vector<HistoryEntry> history;

  void reset(std::int64_t seed);
  const Creature* get(int id) const;
  std::size_t creatureCount() const { return registry_.size(); }
  bool nestFull() const { return static_cast<int>(nest.size()) >= populationSize; }
  bool inPopulation(int id) const;

  // Pairs two creatures: one child into the nest. 0 when the nest is full, the ids are the same or unknown.
  int breedPair(int idA, int idB, bool byPlayer = false);
  // Ranks the generation (once per generation; a second call returns the same order).
  std::vector<int> runTrial();
  std::vector<int> selectedIds() const;  // in rank order
  // Fills the empty nest slots with children of selected pairs. Returns the new ids.
  std::vector<int> fillNest();
  // The nest becomes the next generation (only after the trial, with a full nest).
  bool advance();
  void stepGeneration();  // trial + fill + advance

  Genes geneAverage(const std::vector<int>& ids) const;
  std::vector<int> childrenOf(int id) const;
  // [0] = {id}, [1] = {parentA, parentB}, [2] = the four grandparents ... (0 where unknown)
  std::vector<std::vector<int>> ancestors(int id, int depth) const;

  // The same JSON shape as the Godot version's to_dict().
  std::string toJson() const;
  bool fromJson(const std::string& text);

 private:
  Creature& newCreature();
  std::string makeName();
  std::vector<int> rankedOrder() const;

  Rng rng_;
  std::map<int, Creature> registry_;  // everyone ever born (the family tree needs them)
  int nextId_ = 1;
};

}  // namespace devibe::breeding
