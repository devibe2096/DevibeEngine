#include "devibe/evo/evo_genome.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace devibe::evo {

std::uint64_t Rng::next() {
  state_ += 0x9E3779B97F4A7C15ull;
  std::uint64_t z = state_;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

float Rng::uniform() { return static_cast<float>(next() >> 40) / static_cast<float>(1ull << 24); }

float Rng::range(float lo, float hi) { return lo + (hi - lo) * uniform(); }

int Rng::below(int count) { return count <= 1 ? 0 : static_cast<int>(next() % static_cast<std::uint64_t>(count)); }

float Rng::normal(float mean, float deviation) {
  if (hasSpare_) {
    hasSpare_ = false;
    return mean + deviation * spare_;
  }
  // Box-Muller: two uniform numbers give two normal ones (the second is kept for the next call)
  const float u = std::max(uniform(), 1e-7f), v = uniform();
  const float r = std::sqrt(-2.0f * std::log(u));
  const float a = 6.28318530718f * v;
  spare_ = r * std::sin(a);
  hasSpare_ = true;
  return mean + deviation * r * std::cos(a);
}

float Gene::express(float t) const {
  const float v = std::clamp(t, 0.0f, 1.0f);
  if (steps >= 2) {
    // equal slices of 0..1 per step, so the end steps are as likely as the middle ones
    const int index = std::min(static_cast<int>(v * static_cast<float>(steps)), steps - 1);
    return low + (high - low) * static_cast<float>(index) / static_cast<float>(steps - 1);
  }
  return low + (high - low) * v;
}

Population::Population(std::vector<Gene> geneList, int populationSize, std::uint64_t seed)
    : genes(std::move(geneList)), size(std::max(populationSize, 4)) {
  reset(seed);
}

void Population::reset(std::uint64_t seed) {
  rng_.reseed(seed);
  nextId_ = 1;
  generation = 1;
  history.clear();
  individuals.clear();
  for (int i = 0; i < size; ++i) {
    Genome g;
    g.id = nextId_++;
    g.founder = g.id;
    g.values.resize(genes.size());
    for (float& v : g.values) v = rng_.uniform();
    individuals.push_back(std::move(g));
  }
  firstMeans = geneMeans();
}

int Population::geneIndex(const std::string& key) const {
  for (std::size_t i = 0; i < genes.size(); ++i)
    if (genes[i].key == key) return static_cast<int>(i);
  return -1;
}

std::vector<float> Population::geneMeans() const {
  std::vector<float> means(genes.size(), 0.0f);
  if (individuals.empty()) return means;
  for (const Genome& g : individuals)
    for (std::size_t k = 0; k < genes.size(); ++k) means[k] += g.values[k];
  for (float& m : means) m /= static_cast<float>(individuals.size());
  return means;
}

std::vector<int> Population::ranked() const {
  std::vector<int> order(individuals.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
  std::sort(order.begin(), order.end(), [this](int a, int b) {
    const Genome& x = individuals[static_cast<std::size_t>(a)];
    const Genome& y = individuals[static_cast<std::size_t>(b)];
    if (x.fitness != y.fitness) return x.fitness > y.fitness;
    return x.id < y.id;
  });
  return order;
}

int Population::families() const {
  std::set<int> founders;
  for (const Genome& g : individuals) founders.insert(g.founder);
  return static_cast<int>(founders.size());
}

Genome* Population::find(int id) {
  for (Genome& g : individuals)
    if (g.id == id) return &g;
  return nullptr;
}

const Genome* Population::find(int id) const {
  for (const Genome& g : individuals)
    if (g.id == id) return &g;
  return nullptr;
}

const Record& Population::finishGeneration() {
  const std::vector<int> order = ranked();
  float total = 0.0f;
  for (std::size_t i = 0; i < order.size(); ++i) {
    Genome& g = individuals[static_cast<std::size_t>(order[i])];
    g.rank = static_cast<int>(i);
    total += g.fitness;
  }
  Record r;
  r.generation = generation;
  const Genome& top = individuals[static_cast<std::size_t>(order[0])];
  r.best = top.fitness;
  r.mean = total / static_cast<float>(order.size());
  r.champion = top;
  r.geneMeans = geneMeans();
  const int limit = std::clamp(parentCount, 2, static_cast<int>(order.size()));
  for (std::size_t i = 0; i < order.size(); ++i) {
    const Genome& g = individuals[static_cast<std::size_t>(order[i])];
    if (static_cast<int>(i) < limit || g.favorite) r.parents.push_back(g.id);
  }
  r.families = families();
  history.push_back(std::move(r));
  return history.back();
}

void Population::breedNext() {
  if (history.empty() || history.back().generation != generation) return;  // finishGeneration() first
  std::vector<const Genome*> parents;
  for (int id : history.back().parents)
    if (const Genome* g = find(id)) parents.push_back(g);
  if (parents.size() < 2) return;

  std::vector<Genome> next;
  // stay as they are: the best eliteCount and the favorites (at most half, so children have room)
  const std::size_t carryLimit = static_cast<std::size_t>(size / 2);
  for (const Genome* p : parents) {
    if (next.size() >= carryLimit) break;
    if (p->rank < eliteCount || p->favorite) {
      Genome keep = *p;
      keep.carried = true;
      keep.fitness = 0.0f;
      keep.rank = -1;
      next.push_back(std::move(keep));
    }
  }
  ++generation;
  while (static_cast<int>(next.size()) < size) next.push_back(makeChild(parents));
  individuals = std::move(next);
}

Genome Population::makeChild(const std::vector<const Genome*>& parents) {
  const int count = static_cast<int>(parents.size());
  const int ai = pickParent(count, -1);
  const int bi = pickParent(count, ai);
  const Genome& a = *parents[static_cast<std::size_t>(ai)];
  const Genome& b = *parents[static_cast<std::size_t>(bi)];
  Genome child;
  child.id = nextId_++;
  child.born = generation;
  child.parentA = a.id;
  child.parentB = b.id;
  child.founder = a.founder;
  child.values.resize(genes.size());
  for (std::size_t k = 0; k < genes.size(); ++k) {
    // each gene comes whole from one of the two parents
    float v = rng_.uniform() < 0.5f ? a.values[k] : b.values[k];
    if (rng_.uniform() < mutationRate) {
      v += rng_.normal(0.0f, mutationStrength);
      if (genes[k].circular) {
        v -= std::floor(v);
      } else {
        v = std::clamp(v, 0.0f, 1.0f);
      }
      ++child.mutations;
    }
    child.values[k] = v;
  }
  return child;
}

// Picks one parent: the higher the rank, the more likely (the best is `count` times the last).
int Population::pickParent(int count, int skip) {
  float total = 0.0f;
  for (int i = 0; i < count; ++i)
    if (i != skip) total += static_cast<float>(count - i);
  float roll = rng_.uniform() * total;
  for (int i = 0; i < count; ++i) {
    if (i == skip) continue;
    roll -= static_cast<float>(count - i);
    if (roll <= 0.0f) return i;
  }
  return skip != count - 1 ? count - 1 : count - 2;
}

}  // namespace devibe::evo
