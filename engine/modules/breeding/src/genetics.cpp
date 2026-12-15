#include "devibe/breeding/genetics.h"

#include <algorithm>
#include <cmath>

#include <nlohmann/json.hpp>

namespace devibe::breeding {

namespace {

const char* const kGeneLabels[kGeneCount] = {
    "体の大きさ", "丸さ", "足の長さ", "耳の長さ", "しっぽ", "色あい", "もよう",
    "力", "すばやさ", "スタミナ", "感覚",
    "大胆さ", "人なつこさ", "元気さ",
    "はね方", "ゆれ方",
};
const char* const kGeneKeys[kGeneCount] = {
    "size", "round", "leg", "ear", "tail", "hue", "pattern", "power", "agility", "stamina", "sense",
    "bold", "social", "energy", "hop", "sway",
};
const int kGeneGroups[kGeneCount] = {0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 3, 3};
const char* const kGroupLabels[kGroupCount] = {"見た目", "能力", "性格", "動き"};
const char* const kStatLabels[kStatCount] = {"走力", "跳躍", "体力", "知覚"};
const char* const kTrialLabels[kTrialCount] = {"草原レース", "高い木の実", "寒い冬", "夜の森"};
const char* const kTrialHints[kTrialCount] = {
    "走力で競う。足が長く、身軽で、すばやい子が勝つ",
    "跳躍で競う。足が長く、力があり、高くはねる子が勝つ",
    "体力で競う。大きく丸く、足と耳の短い子が寒さに強い",
    "知覚で競う。耳が長く、慎重でのんびりした子がよく気づく",
};
const char* const kSyllables[20] = {"ポ", "ル", "ミ", "ト", "ラ", "ピ", "コ", "モ", "ナ", "リ",
                                    "ク", "ノ", "チ", "マ", "ロ", "テ", "ユ", "キ", "ハ", "ム"};

int clampIndex(int i, int count) { return std::clamp(i, 0, count - 1); }

}  // namespace

const char* geneLabel(int gene) { return kGeneLabels[clampIndex(gene, kGeneCount)]; }
int geneGroup(int gene) { return kGeneGroups[clampIndex(gene, kGeneCount)]; }
const char* groupLabel(int group) { return kGroupLabels[clampIndex(group, kGroupCount)]; }
const char* statLabel(int s) { return kStatLabels[clampIndex(s, kStatCount)]; }
const char* trialLabel(int t) { return kTrialLabels[clampIndex(t, kTrialCount)]; }
const char* trialHint(int t) { return kTrialHints[clampIndex(t, kTrialCount)]; }

double snapGene(double v) { return std::round(std::clamp(v, 0.0, 1.0) * 1048576.0) / 1048576.0; }

double stat(const Genes& g, int which) {
  double v = 0.0;
  switch (which) {
    case kSpeed:
      v = 0.30 * g[kLeg] + 0.34 * g[kAgility] + 0.14 * g[kEnergy] + 0.12 * (1.0 - g[kSize]) + 0.10 * (1.0 - g[kHop]);
      break;
    case kJump:
      v = 0.30 * g[kLeg] + 0.30 * g[kPower] + 0.22 * g[kHop] + 0.18 * (1.0 - g[kSize]);
      break;
    case kTough:
      v = 0.28 * g[kSize] + 0.22 * g[kRound] + 0.26 * g[kStamina] + 0.14 * (1.0 - g[kLeg]) + 0.10 * (1.0 - g[kEar]);
      break;
    case kPerception:
      v = 0.34 * g[kEar] + 0.36 * g[kSense] + 0.16 * (1.0 - g[kBold]) + 0.14 * (1.0 - g[kEnergy]);
      break;
    default:
      break;
  }
  return v * 100.0;
}

std::string personality(const Genes& g) {
  const int idx[3] = {kBold, kSocial, kEnergy};
  const char* const high[3] = {"大胆", "人なつこい", "元気"};
  const char* const low[3] = {"慎重", "マイペース", "のんびり"};
  bool used[3] = {false, false, false};
  std::string words;
  for (int n = 0; n < 2; ++n) {
    int best = -1;
    double bestD = 0.1;  // closer to the middle than this: no word
    for (int k = 0; k < 3; ++k) {
      const double d = std::fabs(g[static_cast<std::size_t>(idx[k])] - 0.5);
      if (!used[k] && d > bestD) {
        best = k;
        bestD = d;
      }
    }
    if (best < 0) break;
    used[best] = true;
    if (!words.empty()) words += "・";
    words += g[static_cast<std::size_t>(idx[best])] > 0.5 ? high[best] : low[best];
  }
  return words.empty() ? std::string("おだやか") : words;
}

// ---------------------------------------------------------------- Rng

void Rng::reseed(std::int64_t seed) {
  state_ = static_cast<std::uint32_t>((static_cast<std::uint64_t>(seed) * 2654435761ULL + 1ULL) & 0xFFFFFFFFULL);
  if (state_ == 0) state_ = 1;
}

std::uint32_t Rng::nextU32() {
  std::uint32_t x = state_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state_ = x;
  return x;
}

double Rng::f() { return static_cast<double>(nextU32() >> 8) / 16777216.0; }

int Rng::rangeI(int n) { return std::min(static_cast<int>(f() * static_cast<double>(n)), n - 1); }

double Rng::gauss() {
  // the four calls in a fixed order (an expression like f()+f() may be evaluated in any order)
  const double a = f();
  const double b = f();
  const double c = f();
  const double d = f();
  return (a + b + c + d - 2.0) * 1.7320508075688772;
}

// ---------------------------------------------------------------- Creature

int Creature::mutationCount() const {
  int n = 0;
  for (Mutation m : mutation)
    if (m != Mutation::None) ++n;
  return n;
}

// ---------------------------------------------------------------- Evolution

void Evolution::reset(std::int64_t seed) {
  rng_.reseed(seed);
  registry_.clear();
  nextId_ = 1;
  generation = 1;
  population.clear();
  nest.clear();
  history.clear();
  trialDone = false;
  for (int i = 0; i < populationSize; ++i) {
    Creature& c = newCreature();
    for (int g = 0; g < kGeneCount; ++g) c.genes[static_cast<std::size_t>(g)] = snapGene(0.2 + 0.6 * rng_.f());
    c.genes[kHue] = snapGene(rng_.f());
    population.push_back(c.id);
  }
}

const Creature* Evolution::get(int id) const {
  const auto it = registry_.find(id);
  return it == registry_.end() ? nullptr : &it->second;
}

bool Evolution::inPopulation(int id) const { return std::find(population.begin(), population.end(), id) != population.end(); }

int Evolution::breedPair(int idA, int idB, bool byPlayer) {
  if (idA == idB || nestFull() || !get(idA) || !get(idB)) return 0;
  Creature& c = newCreature();  // may move nothing: std::map keeps references valid
  const Creature& a = registry_.at(idA);
  const Creature& b = registry_.at(idB);
  c.generation = std::max(a.generation, b.generation) + 1;
  c.parentA = idA;
  c.parentB = idB;
  c.byPlayer = byPlayer;
  for (std::size_t g = 0; g < static_cast<std::size_t>(kGeneCount); ++g) {
    const double r = rng_.f();
    double v;
    if (r < 0.45) {
      v = a.genes[g];
      c.origin[g] = Origin::A;
    } else if (r < 0.90) {
      v = b.genes[g];
      c.origin[g] = Origin::B;
    } else {
      v = (a.genes[g] + b.genes[g]) * 0.5;
      c.origin[g] = Origin::Blend;
    }
    const double m = rng_.f();
    if (m < kBigMutationRate) {
      v += rng_.gauss() * kBigMutationStrength;
      c.mutation[g] = Mutation::Big;
    } else if (m < kBigMutationRate + mutationRate) {
      v += rng_.gauss() * mutationStrength;
      c.mutation[g] = Mutation::Small;
    }
    c.genes[g] = snapGene(v);
  }
  nest.push_back(c.id);
  return c.id;
}

std::vector<int> Evolution::rankedOrder() const {
  std::vector<int> order = population;
  std::sort(order.begin(), order.end(), [this](int x, int y) {
    const double sx = registry_.at(x).score, sy = registry_.at(y).score;
    if (sx != sy) return sx > sy;
    return x < y;
  });
  return order;
}

std::vector<int> Evolution::runTrial() {
  if (trialDone) return rankedOrder();
  for (int id : population) {
    Creature& c = registry_.at(id);
    const double noise = (rng_.f() * 2.0 - 1.0) * kTrialNoise;
    c.score = c.stat(trial) * (1.0 + noise);
  }
  const std::vector<int> order = rankedOrder();
  const int keep = std::max(2, populationSize / 2);
  double total = 0.0;
  for (std::size_t i = 0; i < order.size(); ++i) {
    Creature& c = registry_.at(order[i]);
    c.rank = static_cast<int>(i);
    c.selected = static_cast<int>(i) < keep;
    total += c.score;
  }
  HistoryEntry e;
  e.generation = generation;
  e.trial = trial;
  e.best = registry_.at(order[0]).score;
  e.avg = total / static_cast<double>(order.size());
  e.champion = order[0];
  e.geneAvg = geneAverage(population);
  history.push_back(e);
  trialDone = true;
  return order;
}

std::vector<int> Evolution::selectedIds() const {
  std::vector<int> out;
  for (int id : trialDone ? rankedOrder() : population)
    if (registry_.at(id).selected) out.push_back(id);
  return out;
}

std::vector<int> Evolution::fillNest() {
  std::vector<int> born;
  if (!trialDone) return born;
  const std::vector<int> parents = selectedIds();
  if (parents.size() < 2) return born;
  const int n = static_cast<int>(parents.size());
  while (!nestFull()) {
    const int ia = rng_.rangeI(n);
    int ib = rng_.rangeI(n - 1);
    if (ib >= ia) ++ib;
    born.push_back(breedPair(parents[static_cast<std::size_t>(ia)], parents[static_cast<std::size_t>(ib)], false));
  }
  return born;
}

bool Evolution::advance() {
  if (!trialDone || !nestFull()) return false;
  population = nest;
  nest.clear();
  ++generation;
  trialDone = false;
  return true;
}

void Evolution::stepGeneration() {
  runTrial();
  fillNest();
  advance();
}

Genes Evolution::geneAverage(const std::vector<int>& ids) const {
  Genes avg{};
  if (ids.empty()) return avg;
  for (int id : ids) {
    const Creature& c = registry_.at(id);
    for (std::size_t g = 0; g < avg.size(); ++g) avg[g] += c.genes[g];
  }
  for (double& v : avg) v /= static_cast<double>(ids.size());
  return avg;
}

std::vector<int> Evolution::childrenOf(int id) const {
  std::vector<int> out;
  for (const auto& [cid, c] : registry_)
    if (c.parentA == id || c.parentB == id) out.push_back(cid);
  return out;  // std::map: already in id order
}

std::vector<std::vector<int>> Evolution::ancestors(int id, int depth) const {
  std::vector<std::vector<int>> rows{{id}};
  for (int d = 0; d < depth; ++d) {
    std::vector<int> row;
    for (int pid : rows.back()) {
      const Creature* c = get(pid);
      row.push_back(c ? c->parentA : 0);
      row.push_back(c ? c->parentB : 0);
    }
    rows.push_back(std::move(row));
  }
  return rows;
}

Creature& Evolution::newCreature() {
  Creature c;
  c.id = nextId_++;
  c.generation = generation;
  c.name = makeName();
  return registry_.emplace(c.id, std::move(c)).first->second;
}

std::string Evolution::makeName() {
  const int n = 2 + (rng_.f() < 0.5 ? 1 : 0);
  std::string s;
  for (int i = 0; i < n; ++i) s += kSyllables[rng_.rangeI(20)];
  const double e = rng_.f();
  if (e < 0.25) s += "ン";
  else if (e < 0.40) s += "ー";
  return s;
}

// ---------------------------------------------------------------- JSON

std::string Evolution::toJson() const {
  using nlohmann::json;
  json creatures = json::array();
  for (const auto& [id, c] : registry_) {
    json origin = json::array(), mutation = json::array();
    for (Origin o : c.origin) origin.push_back(static_cast<int>(o));
    for (Mutation m : c.mutation) mutation.push_back(static_cast<int>(m));
    creatures.push_back({{"id", c.id}, {"name", c.name}, {"generation", c.generation},
                         {"parent_a", c.parentA}, {"parent_b", c.parentB}, {"genes", c.genes},
                         {"origin", origin}, {"mutation", mutation}, {"score", c.score}, {"rank", c.rank},
                         {"selected", c.selected}, {"by_player", c.byPlayer}});
  }
  json hist = json::array();
  for (const HistoryEntry& e : history)
    hist.push_back({{"generation", e.generation}, {"trial", e.trial}, {"best", e.best}, {"avg", e.avg},
                    {"champion", e.champion}, {"gene_avg", e.geneAvg}});
  const json j = {{"format", "breed-lab"}, {"version", 1}, {"population_size", populationSize},
                  {"mutation_rate", mutationRate}, {"mutation_strength", mutationStrength}, {"trial", trial},
                  {"generation", generation}, {"population", population}, {"nest", nest},
                  {"trial_done", trialDone}, {"history", hist}, {"rng", rng_.state()}, {"next_id", nextId_},
                  {"creatures", creatures}};
  return j.dump();
}

bool Evolution::fromJson(const std::string& text) {
  using nlohmann::json;
  const json j = json::parse(text, nullptr, false);
  if (!j.is_object() || j.value("format", std::string{}) != "breed-lab") return false;
  // numbers may arrive as 12 or 12.0 (Godot writes both): read everything through double
  const auto num = [](const json& o, const char* key, double def) {
    const auto it = o.find(key);
    return it != o.end() && it->is_number() ? it->get<double>() : def;
  };
  const auto intList = [](const json& o, const char* key) {
    std::vector<int> out;
    const auto it = o.find(key);
    if (it != o.end() && it->is_array())
      for (const json& v : *it)
        if (v.is_number()) out.push_back(static_cast<int>(v.get<double>()));
    return out;
  };
  populationSize = static_cast<int>(num(j, "population_size", 12));
  mutationRate = num(j, "mutation_rate", 0.15);
  mutationStrength = num(j, "mutation_strength", 0.08);
  trial = static_cast<int>(num(j, "trial", 0));
  generation = static_cast<int>(num(j, "generation", 1));
  trialDone = j.value("trial_done", false);
  rng_.setState(static_cast<std::uint32_t>(num(j, "rng", 1)));
  nextId_ = static_cast<int>(num(j, "next_id", 1));
  population = intList(j, "population");
  nest = intList(j, "nest");
  history.clear();
  if (const auto it = j.find("history"); it != j.end() && it->is_array()) {
    for (const json& h : *it) {
      HistoryEntry e;
      e.generation = static_cast<int>(num(h, "generation", 1));
      e.trial = static_cast<int>(num(h, "trial", 0));
      e.best = num(h, "best", 0);
      e.avg = num(h, "avg", 0);
      e.champion = static_cast<int>(num(h, "champion", 0));
      if (const auto g = h.find("gene_avg"); g != h.end() && g->is_array())
        for (std::size_t i = 0; i < e.geneAvg.size() && i < g->size(); ++i) e.geneAvg[i] = (*g)[i].get<double>();
      history.push_back(e);
    }
  }
  registry_.clear();
  if (const auto it = j.find("creatures"); it != j.end() && it->is_array()) {
    for (const json& cj : *it) {
      Creature c;
      c.id = static_cast<int>(num(cj, "id", 0));
      c.name = cj.value("name", std::string{});
      c.generation = static_cast<int>(num(cj, "generation", 1));
      c.parentA = static_cast<int>(num(cj, "parent_a", 0));
      c.parentB = static_cast<int>(num(cj, "parent_b", 0));
      const std::vector<int> origin = intList(cj, "origin"), mutation = intList(cj, "mutation");
      const auto genes = cj.find("genes");
      for (std::size_t i = 0; i < c.genes.size(); ++i) {
        c.genes[i] = genes != cj.end() && genes->is_array() && i < genes->size() ? snapGene((*genes)[i].get<double>()) : 0.5;
        c.origin[i] = i < origin.size() ? static_cast<Origin>(std::clamp(origin[i], 0, 3)) : Origin::None;
        c.mutation[i] = i < mutation.size() ? static_cast<Mutation>(std::clamp(mutation[i], 0, 2)) : Mutation::None;
      }
      c.score = num(cj, "score", -1);
      c.rank = static_cast<int>(num(cj, "rank", -1));
      c.selected = cj.value("selected", false);
      c.byPlayer = cj.value("by_player", false);
      registry_[c.id] = std::move(c);
    }
  }
  (void)kGeneKeys;
  return true;
}

}  // namespace devibe::breeding
