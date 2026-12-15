#include "devibe/evo/evo_pond.h"

#include <algorithm>
#include <cmath>

namespace devibe::evo {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTau = 6.28318530717959f;
constexpr float kThrust = 2.4f;
constexpr float kRhythmBonus = 1.3f;  // 1.0 = twice the push when rate and fin length fit
constexpr float kDrag = 1.2f;
constexpr float kWobble = 0.011f;
constexpr float kTiredThrust = 9.0f;  // the most one fin can push on an empty tank
constexpr float kFoodEnergy = 3.0f;
constexpr int kSenseEvery = 4;        // look for food again every 4 steps (not all food every step)
constexpr int kPatchMoveEvery = 75;   // "patches": one clump moves every 2.5 s

float mix(float a, float b, float t) { return a + (b - a) * t; }

float wrapAngle(float a) {
  a = std::fmod(a + kPi, kTau);
  if (a < 0.0f) a += kTau;
  return a - kPi;
}

Gene gene(const char* key, const char* label, const char* group, float low, float high, const char* lowJa,
          const char* highJa) {
  Gene g;
  g.key = key;
  g.labelJa = label;
  g.group = group;
  g.low = low;
  g.high = high;
  g.lowJa = lowJa;
  g.highJa = highJa;
  return g;
}

}  // namespace

std::vector<Gene> pondGenes() {
  std::vector<Gene> list;
  list.push_back(gene("size", "大きさ", "body", 9.0f, 22.0f, "小さい", "大きい"));
  list.push_back(gene("slim", "細長さ", "body", 1.0f, 2.6f, "まるい", "細長い"));
  list.push_back(gene("fin_pairs", "ひれの数", "body", 1.0f, 3.0f, "1対", "3対"));
  list.back().steps = 3;
  list.push_back(gene("fin_length", "ひれの長さ", "body", 0.45f, 1.8f, "短い", "長い"));
  list.push_back(gene("tail", "尾の長さ", "body", 0.0f, 1.6f, "短い", "長い"));
  list.push_back(gene("hue", "色", "body", 0.0f, 1.0f, "", ""));
  list.back().neutral = true;
  list.back().circular = true;
  list.push_back(gene("rate", "こぐ速さ", "move", 0.6f, 3.2f, "ゆっくり", "せかせか"));
  list.push_back(gene("power", "こぐ強さ", "move", 0.15f, 1.0f, "そっと", "力いっぱい"));
  list.push_back(gene("gait", "左右のひれ", "move", 0.0f, 1.0f, "そろえる", "かわりばんこ"));
  list.push_back(gene("agility", "曲がるうまさ", "move", 0.0f, 1.0f, "にぶい", "するどい"));
  list.push_back(gene("sense", "えさを見つける距離", "move", 25.0f, 380.0f, "近く", "遠く"));
  list.push_back(gene("roam", "うろつき方", "move", 0.0f, 1.0f, "まっすぐ", "くねくね"));
  return list;
}

void setupCreature(Creature& c, const Genome& g, const Population& pop) {
  c.id = g.id;
  c.radius = pop.value(g, PondGene::Size);
  const float slim = pop.value(g, PondGene::Slim);
  c.halfLen = c.radius * std::sqrt(slim);
  c.halfWid = c.radius / std::sqrt(slim);
  c.finPairs = static_cast<int>(std::lround(pop.value(g, PondGene::FinPairs)));
  const float finRatio = pop.value(g, PondGene::FinLength);
  c.finLen = finRatio * c.radius;
  const float tailRatio = pop.value(g, PondGene::Tail);
  c.tailLen = tailRatio * c.radius;
  c.hue = pop.value(g, PondGene::Hue);
  c.rate = pop.value(g, PondGene::Rate);
  c.power = pop.value(g, PondGene::Power);
  c.gait = pop.value(g, PondGene::Gait);
  c.agility = pop.value(g, PondGene::Agility);
  c.sense = pop.value(g, PondGene::Sense);
  c.roam = pop.value(g, PondGene::Roam);

  c.mass = std::pow(c.radius / Creature::kBaseRadius, 2.0f);
  const float bestRate = mix(3.0f, 0.9f, (finRatio - 0.45f) / 1.35f);
  c.rhythm = std::exp(-std::pow((c.rate - bestRate) / 0.5f, 2.0f));
  // a slim body has less drag; fins and a tail drag more water the longer they are
  c.dragShape = (c.halfWid / Creature::kBaseRadius) * (1.0f + 0.10f * static_cast<float>(c.finPairs) * finRatio + 0.12f * tailRatio);
  // the tail is a rudder; a long body is slow to turn
  c.maxTurn = mix(0.35f, 4.0f, c.agility) * (1.0f + 0.45f * tailRatio) / std::sqrt(slim);
  c.eatRadius = c.halfWid * 0.5f + 2.0f;
  // a big body, far-seeing eyes and quick turning cost stamina even when resting
  const float senseN = (c.sense - 25.0f) / 355.0f;
  c.upkeep = 1.4f * c.mass + 1.6f * senseN * senseN + 0.5f * c.agility + 0.15f * tailRatio;
  // long fins swung hard and fast cost more than the push they give (power 1.5)
  c.strokeCost = 0.95f * static_cast<float>(c.finPairs) * std::pow(finRatio * c.power * c.rate, 1.5f) * std::sqrt(c.mass);
}

PondSim::PondSim(Population& pop, std::uint64_t seed, glm::vec2 pondSize) : size(pondSize), pop_(&pop), seed_(seed) {
  startGeneration();
}

void PondSim::startGeneration() {
  // one seed per generation: the same seed gives the same evolution every time
  rng_.reseed(seed_ * 1000003ull + static_cast<std::uint64_t>(pop_->generation));
  time = 0.0f;
  tick_ = 0;
  creatures.clear();
  creatures.reserve(pop_->individuals.size());
  for (const Genome& g : pop_->individuals) {
    Creature c;
    setupCreature(c, g, *pop_);
    c.pos = randomSpot(40.0f);
    c.heading = rng_.range(-kPi, kPi);
    c.wanderHeading = c.heading;
    c.phase = rng_.range(0.0f, kTau);
    c.energy = Creature::kStartEnergy;
    creatures.push_back(c);
  }
  scatterFood();
}

void PondSim::setEnvironment(int env) {
  environment = std::clamp(env, 0, static_cast<int>(EnvCount) - 1);
  scatterFood();
}

void PondSim::step() {
  if (finished()) return;
  time += kTick;
  ++tick_;
  if (environment == Patches && tick_ % kPatchMoveEvery == 0 && !patches_.empty()) {
    // the clumps move one at a time (camping in one place does not win)
    patches_[static_cast<std::size_t>(tick_ / kPatchMoveEvery) % patches_.size()] = randomSpot(110.0f);
  }
  for (std::size_t i = 0; i < foodWait.size(); ++i) {
    if (foodWait[i] > 0.0f) {
      foodWait[i] -= kTick;
      if (foodWait[i] <= 0.0f) foodPos[i] = foodSpot();
    }
  }
  for (std::size_t i = 0; i < creatures.size(); ++i) stepCreature(creatures[i], static_cast<int>(i));
}

void PondSim::runToEnd() {
  while (!finished()) step();
}

void PondSim::scoreGeneration() {
  const float diagonal = glm::length(size);
  for (std::size_t i = 0; i < creatures.size() && i < pop_->individuals.size(); ++i) {
    const Creature& c = creatures[i];
    float near = diagonal;
    for (std::size_t f = 0; f < foodPos.size(); ++f)
      if (foodWait[f] <= 0.0f) near = std::min(near, glm::distance(c.pos, foodPos[f]));
    pop_->individuals[i].fitness = static_cast<float>(c.eaten) + 0.3f * (1.0f - near / diagonal);
  }
}

void PondSim::stepCreature(Creature& c, int index) {
  const float dt = kTick;
  if (c.eatFlash > 0.0f) c.eatFlash -= dt;

  // ---- stroke: only the half where a fin pushes backwards moves the body
  c.phase += kTau * c.rate * dt;
  if (c.phase > 1000.0f * kTau) c.phase -= 1000.0f * kTau;  // keep sin() exact over long runs
  float push = 0.0f, sideDiff = 0.0f;
  for (int p = 0; p < c.finPairs; ++p) {
    const float base = c.phase + static_cast<float>(p) * 0.9f;
    const float left = std::max(0.0f, std::sin(base));
    const float right = std::max(0.0f, std::sin(base + c.gait * kPi));
    push += left + right;
    sideDiff += right - left;
  }
  const float stroke = c.finLen * c.power * c.rate;
  // With little stamina left the force drops, and on an empty tank any body only crawls.
  // (Scaling by a share alone would leave a strong body fast when tired: "everything at max" would win.)
  const float full = kThrust * stroke * push * (1.0f + kRhythmBonus * c.rhythm);
  const float thrust = mix(std::min(full, kTiredThrust * push), full, c.stamina());

  // ---- heading: towards food in sight, else wander
  const bool targetGone = c.target >= 0 && foodWait[static_cast<std::size_t>(c.target)] > 0.0f;
  if ((tick_ + index) % kSenseEvery == 0 || targetGone) c.target = nearestFood(c);
  float want = c.heading;
  if (c.target >= 0) {
    const glm::vec2 d = foodPos[static_cast<std::size_t>(c.target)] - c.pos;
    want = std::atan2(d.y, d.x);
  } else {
    c.wanderTimer -= dt;
    if (c.wanderTimer <= 0.0f) {
      c.wanderTimer = rng_.range(0.8f, 2.2f);
      c.wanderHeading = c.heading + rng_.range(-1.0f, 1.0f) * mix(0.15f, 2.4f, c.roam);
    }
    want = c.wanderHeading;
  }
  const float error = wrapAngle(want - c.heading);
  const float grip = std::clamp(c.speed / 30.0f, 0.3f, 1.0f);  // a rudder needs speed
  float turn = std::clamp(error * 4.0f, -c.maxTurn, c.maxTurn) * grip;
  // alternate fins make the head swing; a long tail and a heavy, long body swing less
  const float tailRatio = c.tailLen / c.radius;
  turn += sideDiff * kWobble * stroke * kThrust / (c.mass * (c.halfLen / c.halfWid) * (1.0f + 1.2f * tailRatio));
  c.heading = wrapAngle(c.heading + turn * dt);

  // ---- move: drag grows quickly with speed
  const float drag = kDrag * c.dragShape * c.speed * (1.0f + c.speed / 90.0f);
  c.speed = std::max(0.0f, c.speed + (thrust - drag) / c.mass * dt);
  c.pos += glm::vec2{std::cos(c.heading), std::sin(c.heading)} * (c.speed * dt);
  keepInside(c);

  // ---- eat. Eaten food shows up somewhere else right away: what counts is finding and reaching
  // it, not how much there is (a fixed amount would cap the score however good they get).
  if (c.target >= 0 && foodWait[static_cast<std::size_t>(c.target)] <= 0.0f) {
    if (glm::distance(c.mouth(), foodPos[static_cast<std::size_t>(c.target)]) <= c.eatRadius) {
      foodWait[static_cast<std::size_t>(c.target)] = rng_.range(0.5f, 1.0f);
      ++c.eaten;
      c.energy = std::min(Creature::kStartEnergy, c.energy + kFoodEnergy);
      c.eatFlash = 0.35f;
      c.target = -1;
    }
  }

  // ---- tire: stroking costs what it could really push
  c.energy = std::max(0.0f, c.energy - (c.upkeep + c.strokeCost * std::max(c.stamina(), 0.1f)) * dt);
}

int PondSim::nearestFood(const Creature& c) const {
  int best = -1;
  float bestD2 = c.sense * c.sense;
  for (std::size_t i = 0; i < foodPos.size(); ++i) {
    if (foodWait[i] > 0.0f) continue;
    const glm::vec2 d = foodPos[i] - c.pos;
    const float d2 = glm::dot(d, d);
    if (d2 < bestD2) {
      bestD2 = d2;
      best = static_cast<int>(i);
    }
  }
  return best;
}

void PondSim::keepInside(Creature& c) {
  const float margin = c.halfWid + 4.0f;
  const glm::vec2 lo{margin}, hi = size - glm::vec2{margin};
  bool bounced = false;
  if (c.pos.x < lo.x || c.pos.x > hi.x) {
    c.pos.x = std::clamp(c.pos.x, lo.x, hi.x);
    c.heading = wrapAngle(kPi - c.heading);
    bounced = true;
  }
  if (c.pos.y < lo.y || c.pos.y > hi.y) {
    c.pos.y = std::clamp(c.pos.y, lo.y, hi.y);
    c.heading = -c.heading;
    bounced = true;
  }
  if (bounced) {
    c.speed *= 0.6f;
    const glm::vec2 d = size * 0.5f - c.pos;
    c.wanderHeading = std::atan2(d.y, d.x);
    c.wanderTimer = 1.0f;
  }
}

void PondSim::scatterFood() {
  int count = 54;
  if (environment == Sparse) count = 14;
  if (environment == Patches) count = 32;
  // the same density in a pond of another size
  count = std::max(4, static_cast<int>(std::lround(static_cast<float>(count) * size.x * size.y / (1200.0f * 640.0f))));
  patches_.clear();
  for (int i = 0; i < 3; ++i) patches_.push_back(randomSpot(110.0f));
  for (Creature& c : creatures) c.target = -1;  // the food numbers change
  foodPos.assign(static_cast<std::size_t>(count), glm::vec2{0.0f});
  foodWait.assign(static_cast<std::size_t>(count), 0.0f);
  for (glm::vec2& p : foodPos) p = foodSpot();
}

glm::vec2 PondSim::foodSpot() {
  if (environment == Patches && !patches_.empty()) {
    const glm::vec2 center = patches_[static_cast<std::size_t>(rng_.below(static_cast<int>(patches_.size())))];
    const float a = rng_.range(0.0f, kTau);
    const float r = std::sqrt(rng_.uniform()) * 85.0f;
    const glm::vec2 spot = center + glm::vec2{std::cos(a), std::sin(a)} * r;
    return glm::clamp(spot, glm::vec2{20.0f}, size - glm::vec2{20.0f});
  }
  return randomSpot(24.0f);
}

glm::vec2 PondSim::randomSpot(float margin) {
  const float x = rng_.range(margin, size.x - margin);
  const float y = rng_.range(margin, size.y - margin);
  return {x, y};
}

}  // namespace devibe::evo
