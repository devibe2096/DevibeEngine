#include "devibe/breeding/breeding_lab.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "devibe/breeding/creature_art.h"
#include "devibe/nodes/class_db.h"
#include "devibe/nodes/transform.h"
#include "lab_layout.h"

namespace devibe::breeding {

using layout::Rect;
using nodes::Node;

namespace {

// The lab that is playing, so the node's drawer can show it (the drawer only gets the node).
const BreedingLab* g_live = nullptr;
nodes::NodeId g_liveNode = nodes::kNoNode;

float moveToward(float v, float to, float step) { return v < to ? std::min(v + step, to) : std::max(v - step, to); }

std::string text(const char* format, ...) {
  char buf[512];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buf, sizeof(buf), format, args);
  va_end(args);
  return buf;
}

}  // namespace

// ---------------------------------------------------------------- layout

namespace layout {

float depthScale(float y) {
  const float k = std::clamp((y - kField.h * kGroundTop) / (kField.h * (kGroundBottom - kGroundTop)), 0.0f, 1.0f);
  return 0.78f + 0.34f * k;
}

int nestSlotAt(glm::vec2 p, int slots) {
  if (p.y < kNestTop || p.y > kNestTop + kNestSlot.y || p.x < 0.0f) return -1;
  const int i = static_cast<int>(p.x / (kNestSlot.x + kNestGap));
  if (i < 0 || i >= slots || p.x - static_cast<float>(i) * (kNestSlot.x + kNestGap) > kNestSlot.x) return -1;
  return i;
}

int gallerySlotAt(glm::vec2 p) {
  if (p.y < kGalleryTop || p.y > kGallery.h || p.x < 0.0f) return -1;
  const int i = static_cast<int>(p.x / (kGallerySlotW + 4.0f));
  return i < kGalleryMax ? i : -1;
}

const std::vector<ButtonDef>& buttons() {
  static const std::vector<ButtonDef> list = {
      {"trial0", {668, 11, 116, 34}},  {"trial1", {790, 11, 116, 34}},  {"trial2", {912, 11, 116, 34}},
      {"trial3", {1034, 11, 116, 34}}, {"reset", {1172, 11, 92, 34}},   {"next", {580, 476, 224, 34}},
      {"auto", {580, 514, 142, 30}},   {"speed", {726, 514, 78, 30}},   {"tab0", {840, 78, 132, 34}},
      {"tab1", {980, 78, 132, 34}},    {"tab2", {1120, 78, 132, 34}},   {"breed", {840, 626, 262, 38}},
      {"clear", {1110, 626, 142, 38}}, {"family", {840, 626, 412, 38}},
  };
  return list;
}

ButtonState buttonState(const BreedingLab& lab, const std::string& id) {
  ButtonState s;
  if (id.rfind("trial", 0) == 0) {
    const int i = id[5] - '0';
    s.label = trialLabel(i);
    s.pressed = lab.evo.trial == i;
  } else if (id == "reset") {
    s.label = "リセット";
  } else if (id == "next") {
    s.label = "次の世代へ";
    s.style = 2;
    s.fontSize = 15.0f;
    s.disabled = lab.busy() || lab.autoEvolve;
  } else if (id == "auto") {
    s.label = lab.autoEvolve ? "自動を止める" : "自動で進化";
    s.pressed = lab.autoEvolve;
    s.fontSize = 12.0f;
  } else if (id == "speed") {
    s.label = text("速さ ×%d", static_cast<int>(BreedingLab::speedOf(lab.speedIndex)));
    s.fontSize = 12.0f;
  } else if (id.rfind("tab", 0) == 0) {
    const int i = id[3] - '0';
    static const char* const names[3] = {"ペア", "家系図", "進化"};
    s.label = names[std::clamp(i, 0, 2)];
    s.pressed = static_cast<int>(lab.tab) == i;
  } else if (id == "breed") {
    s.label = "子を産む";
    s.style = 1;
    s.fontSize = 15.0f;
    s.visible = lab.tab == BreedingLab::Tab::Pair;
    s.disabled = !lab.canBreed();
  } else if (id == "clear") {
    s.label = "えらび直す";
    s.visible = lab.tab == BreedingLab::Tab::Pair;
    s.disabled = lab.cmpA == 0 && lab.cmpB == 0;
  } else if (id == "family") {
    s.label = "この子と両親をくらべる";
    s.visible = lab.tab == BreedingLab::Tab::Tree;
    const Creature* f = lab.evo.get(lab.focus);
    s.disabled = !f || f->parentA == 0;
  }
  return s;
}

std::vector<TreeNode> treeLayout(const BreedingLab& lab) {
  std::vector<TreeNode> out;
  const Creature* me = lab.evo.get(lab.focus);
  if (!me) return out;
  const auto rows = lab.evo.ancestors(me->id, 2);
  const float parentX[2] = {103.0f, 309.0f};
  for (int i = 0; i < 4; ++i) {
    const float gx = parentX[i / 2] + (i % 2 == 0 ? -51.0f : 51.0f);
    out.push_back({{gx - 48.0f, 34.0f, 96.0f, 104.0f}, rows[2][static_cast<std::size_t>(i)], 0});
  }
  out.push_back({{parentX[0] - 75.0f, 164.0f, 150.0f, 118.0f}, rows[1][0], 1});
  out.push_back({{parentX[1] - 75.0f, 164.0f, 150.0f, 118.0f}, rows[1][1], 2});
  out.push_back({{kPage.w * 0.5f - 98.0f, 308.0f, 196.0f, 134.0f}, me->id, 3});
  const std::vector<int> kids = lab.evo.childrenOf(me->id);
  for (int i = 0; i < std::min(static_cast<int>(kids.size()), kTreeKidsShown); ++i)
    out.push_back({{70.0f + static_cast<float>(i) * 40.0f, kTreeKidsY, 36.0f, 38.0f}, kids[static_cast<std::size_t>(i)], 4});
  return out;
}

}  // namespace layout

// ---------------------------------------------------------------- BreedingLab

float BreedingLab::speedOf(int index) {
  static const float speeds[kSpeedCount] = {1.0f, 3.0f, 10.0f, 40.0f};
  return speeds[std::clamp(index, 0, kSpeedCount - 1)];
}

float BreedingLab::phaseSeconds(Phase p) {
  static const float seconds[5] = {0.0f, 3.2f, 1.5f, 1.7f, 1.0f};
  return seconds[static_cast<int>(p)];
}

const char* BreedingLab::phaseLabel(Phase p) {
  static const char* const labels[5] = {"", "試練", "選抜", "繁殖", "誕生"};
  return labels[static_cast<int>(p)];
}

BreedingLab::BreedingLab() { reset(); }

void BreedingLab::reset() {
  evo.populationSize = 12;
  const int keepTrial = evo.trial;
  evo.reset(seed);
  evo.trial = keepTrial;
  firstAvg = evo.geneAverage(evo.population);
  phase = Phase::Idle;
  phaseT_ = 0.0f;
  phaseProgress = 0.0f;
  busyElapsed = 0.0f;
  autoEvolve = false;
  pairA = pairB = cmpA = cmpB = cmpChild = 0;
  focus = evo.population.empty() ? 0 : evo.population[0];
  nestShown = 0;
  syncPopulation();
}

void BreedingLab::onCreatureClicked(int id) {
  focus = id;
  if (phase != Phase::Idle || !evo.inPopulation(id)) return;
  if (id == pairA) {
    pairA = pairB;
    pairB = 0;
  } else if (id == pairB) {
    pairB = 0;
  } else if (pairA == 0) {
    pairA = id;
  } else if (pairB == 0) {
    pairB = id;
  } else {
    pairA = pairB;
    pairB = id;
  }
  cmpA = pairA;
  cmpB = pairB;
  cmpChild = 0;
  if (tab == Tab::Evo) tab = Tab::Pair;
}

bool BreedingLab::canBreed() const {
  return phase == Phase::Idle && pairA != 0 && pairB != 0 && !evo.nestFull() && evo.inPopulation(pairA) && evo.inPopulation(pairB);
}

int BreedingLab::breedSelected() {
  if (!canBreed()) return 0;
  const int child = evo.breedPair(pairA, pairB, true);
  if (child != 0) {
    cmpA = pairA;
    cmpB = pairB;
    cmpChild = child;
    focus = child;
    lastBornTime = time;
  }
  return child;
}

void BreedingLab::clearPair() { pairA = pairB = cmpA = cmpB = cmpChild = 0; }

void BreedingLab::focusCreature(int id) {
  if (evo.get(id)) focus = id;
}

void BreedingLab::compareFamily() {
  const Creature* c = evo.get(focus);
  if (!c || c->parentA == 0) return;
  cmpA = c->parentA;
  cmpB = c->parentB;
  cmpChild = c->id;
  tab = Tab::Pair;
}

void BreedingLab::setTrial(int index) { evo.trial = std::clamp(index, 0, kTrialCount - 1); }

void BreedingLab::startCycle() {
  if (phase != Phase::Idle) return;
  if (!autoEvolve) busyElapsed = 0.0f;
  evo.runTrial();
  enter(Phase::Trial);
}

void BreedingLab::toggleAuto() {
  autoEvolve = !autoEvolve;
  if (autoEvolve && phase == Phase::Idle) {
    busyElapsed = 0.0f;
    startCycle();
  }
}

void BreedingLab::cycleSpeed() { speedIndex = (speedIndex + 1) % kSpeedCount; }

void BreedingLab::skipGenerations(int n) {
  for (int i = 0; i < n; ++i) evo.stepGeneration();
  phase = Phase::Idle;
  phaseT_ = 0.0f;
  pairA = pairB = 0;
  syncPopulation();
}

std::string BreedingLab::statusText() const {
  const char* trialName = trialLabel(evo.trial);
  switch (phase) {
    case Phase::Trial: return text("試練「%s」で第 %d 世代の力をくらべています", trialName, evo.generation);
    case Phase::Select: return "上位 6 ひきをえらんでいます（えらばれた個体が次の世代の親になります）";
    case Phase::Breed: return "えらばれた個体どうしをペアにして、巣の空きを子で埋めています";
    case Phase::Born: return text("第 %d 世代が生まれました", evo.generation);
    default: break;
  }
  if (evo.nestFull()) return text("巣がいっぱいです。「次の世代へ」で、この子たちが第 %d 世代になります", evo.generation + 1);
  if (pairA != 0 && pairB != 0) return "「子を産む」で、2 体の遺伝子をまぜた子が巣に入ります（何度でも産めます）";
  if (pairA != 0) return "もう 1 体えらぶとペアになります";
  return text("牧場から 2 体えらんでペアにするか、「次の世代へ」で試練と選抜にまかせます ／ 試練「%s」: %s", trialName,
              trialHint(evo.trial));
}

void BreedingLab::enter(Phase next) {
  phase = next;
  switch (next) {
    case Phase::Breed:
      nestBefore_ = static_cast<int>(evo.nest.size());
      evo.fillNest();
      break;
    case Phase::Born:
      evo.advance();
      pairA = pairB = 0;
      syncPopulation();
      break;
    case Phase::Idle:
      phaseT_ = 0.0f;
      if (autoEvolve) startCycle();
      break;
    default:
      break;
  }
}

void BreedingLab::step(float dt) {
  time += dt;
  if (phase != Phase::Idle) {
    busyElapsed += dt;
    phaseT_ += dt * speedOf(speedIndex);
    // at high speed several phases pass in one frame
    for (int guard = 0; guard < 64 && phase != Phase::Idle && phaseT_ >= phaseSeconds(phase); ++guard) {
      phaseT_ -= phaseSeconds(phase);
      enter(phase == Phase::Born ? Phase::Idle : static_cast<Phase>(static_cast<int>(phase) + 1));
    }
    phaseProgress = phase != Phase::Idle ? std::clamp(phaseT_ / phaseSeconds(phase), 0.0f, 1.0f) : 0.0f;
  }
  const int nestSize = static_cast<int>(evo.nest.size());
  nestShown = phase == Phase::Breed
                  ? nestBefore_ + static_cast<int>(std::lround(static_cast<float>(nestSize - nestBefore_) * phaseProgress))
                  : nestSize;

  const bool racing = phase == Phase::Trial || phase == Phase::Select || phase == Phase::Breed;
  for (Actor& a : actors_) {
    const Creature* c = evo.get(a.id);
    if (!c) continue;
    if (racing) race(a, *c, dt);
    else wander(a, *c, dt);
  }
}

void BreedingLab::syncPopulation() {
  actors_.clear();
  for (std::size_t i = 0; i < evo.population.size(); ++i) {
    Actor a;
    a.id = evo.population[i];
    a.lane = static_cast<int>(i);
    a.pos = a.target = a.start = randomSpot();
    a.wait = 0.2f + 1.8f * static_cast<float>(visual_.f());
    a.facing = visual_.f() < 0.5 ? 1 : -1;
    a.born = time;
    actors_.push_back(a);
  }
}

glm::vec2 BreedingLab::randomSpot() {
  const float x = 60.0f + (layout::kField.w - 120.0f) * static_cast<float>(visual_.f());
  const float y = layout::kField.h * (layout::kGroundTop + (layout::kGroundBottom - layout::kGroundTop) * static_cast<float>(visual_.f()));
  return {x, y};
}

void BreedingLab::wander(Actor& a, const Creature& c, float dt) {
  const float energy = static_cast<float>(c.genes[kEnergy]);
  const glm::vec2 to = a.target - a.pos;
  const float dist = glm::length(to);
  bool walking = false;
  if (a.wait > 0.0f) {
    a.wait -= dt;
  } else if (dist < 3.0f) {
    a.wait = (0.4f + 2.8f * static_cast<float>(visual_.f())) * (1.3f - energy);  // lively ones rest less
    a.target = randomSpot();
  } else {
    const float speed = (26.0f + 60.0f * energy) * layout::depthScale(a.pos.y);
    a.pos += to / dist * std::min(speed * dt, dist);
    if (std::fabs(to.x) > 1.0f) a.facing = to.x > 0.0f ? 1 : -1;
    walking = true;
  }
  a.moving = moveToward(a.moving, walking ? 1.0f : 0.0f, dt * 5.0f);
  a.shrink = moveToward(a.shrink, 1.0f, dt * 2.0f);
  a.start = a.pos;
}

// A trial: each runs its own lane, as far as its score.
void BreedingLab::race(Actor& a, const Creature& c, float dt) {
  using namespace layout;
  a.shrink = moveToward(a.shrink, kRaceScale, dt * 3.0f * speedOf(speedIndex));
  const float n = static_cast<float>(std::max<std::size_t>(1, actors_.size() - 1));
  const float y = glm::mix(kField.h * kRaceTop, kField.h * kRaceBottom, static_cast<float>(a.lane) / n);
  // the lowest score stops at 45% of the track, the highest at the goal (so the gaps show)
  double best = 1.0, worst = 0.0;
  if (!evo.history.empty()) {
    best = std::max(1.0, evo.history.back().best);
    worst = best;
    for (const Actor& other : actors_)
      if (const Creature* oc = evo.get(other.id); oc && oc->score >= 0.0) worst = std::min(worst, oc->score);
  }
  const float rel = best - worst < 0.001 ? 1.0f : static_cast<float>((c.score - worst) / (best - worst));
  const float goal = glm::mix(70.0f, kGoalX, 0.45f + 0.55f * std::clamp(rel, 0.0f, 1.0f));
  float x = goal;
  if (phase == Phase::Trial) {
    const float p = phaseProgress;
    if (p < 0.15f) {  // first walk to the start line
      const float k = p / 0.15f;
      a.pos = glm::mix(a.start, glm::vec2{70.0f, y}, k * k * (3.0f - 2.0f * k));
      a.moving = 1.0f;
      a.facing = 1;
      return;
    }
    const float run = (p - 0.15f) / 0.85f;
    x = glm::mix(70.0f, goal, 1.0f - (1.0f - run) * (1.0f - run));
    a.moving = run < 0.97f ? 1.0f : moveToward(a.moving, 0.0f, dt * 6.0f);
  } else {
    a.moving = moveToward(a.moving, 0.0f, dt * 6.0f);
  }
  a.facing = 1;
  a.pos = a.target = {x, y};
  a.wait = 0.3f;
}

int BreedingLab::pickCreature(glm::vec2 p) const {
  int best = 0;
  float bestD = 1e9f;
  for (const Actor& a : actors_) {
    const Creature* c = evo.get(a.id);
    if (!c) continue;
    const float s = layout::depthScale(a.pos.y) * a.shrink;
    const float h = creatureHeight(c->genes) * s * layout::kFieldCreatureScale;
    const glm::vec2 d = p - glm::vec2{a.pos.x, a.pos.y - h * 0.5f};
    const float rx = 42.0f * s, ry = h * 0.5f + 8.0f;
    const float inside = d.x * d.x / (rx * rx) + d.y * d.y / (ry * ry);
    const float key = inside - a.pos.y * 0.0001f;  // overlapping: the one in front (lower) wins
    if (inside <= 1.0f && key < bestD) {
      bestD = key;
      best = a.id;
    }
  }
  return best;
}

void BreedingLab::pressButton(const std::string& id) {
  if (id.rfind("trial", 0) == 0) setTrial(id[5] - '0');
  else if (id == "reset") reset();
  else if (id == "next") startCycle();
  else if (id == "auto") toggleAuto();
  else if (id == "speed") cycleSpeed();
  else if (id.rfind("tab", 0) == 0) tab = static_cast<Tab>(std::clamp(id[3] - '0', 0, 2));
  else if (id == "breed") breedSelected();
  else if (id == "clear") clearPair();
  else if (id == "family") compareFamily();
}

void BreedingLab::pointer(const LabPointer& p) {
  using namespace layout;
  hoverButton_.clear();
  hoverCreature_ = 0;
  hoverNest_ = hoverGallery_ = -1;
  hoverTree_ = 0;
  for (const ButtonDef& b : buttons()) {
    if (!b.rect.has(p.position)) continue;
    const ButtonState s = buttonState(*this, b.id);
    if (!s.visible || s.disabled) continue;
    hoverButton_ = b.id;
    if (p.pressed) pressButton(b.id);
    return;
  }
  if (kField.has(p.position)) {
    hoverCreature_ = pickCreature(p.position - kField.pos());
    if (p.pressed && hoverCreature_ != 0) onCreatureClicked(hoverCreature_);
    return;
  }
  if (kNest.has(p.position)) {
    hoverNest_ = nestSlotAt(p.position - kNest.pos(), evo.populationSize);
    if (p.pressed && hoverNest_ >= 0 && hoverNest_ < nestShown && hoverNest_ < static_cast<int>(evo.nest.size())) {
      focusCreature(evo.nest[static_cast<std::size_t>(hoverNest_)]);
      tab = Tab::Tree;
    }
    return;
  }
  if (kGallery.has(p.position)) {
    hoverGallery_ = gallerySlotAt(p.position - kGallery.pos());
    const int from = std::max(0, static_cast<int>(evo.history.size()) - kGalleryMax);
    const int index = from + hoverGallery_;
    if (p.pressed && hoverGallery_ >= 0 && index < static_cast<int>(evo.history.size())) {
      focusCreature(evo.history[static_cast<std::size_t>(index)].champion);
      tab = Tab::Tree;
    }
    return;
  }
  if (tab == Tab::Tree && kPage.has(p.position)) {
    for (const TreeNode& n : treeLayout(*this)) {
      if (n.id == 0 || !n.rect.has(p.position - kPage.pos())) continue;
      hoverTree_ = n.id;
      if (p.pressed) focusCreature(n.id);
      break;
    }
  }
}

bool BreedingLab::command(const std::string& line, std::string& out) {
  std::istringstream in(line);
  std::string cmd, arg;
  in >> cmd >> arg;
  const auto number = [&arg](int def) { return arg.empty() ? def : std::atoi(arg.c_str()); };
  if (cmd == "status" || cmd.empty()) {
    out = text("第 %d 世代 / 巣 %d/%d / 段階 %s / 自動 %s / 速さ ×%d / 試練 %s / 親A %d 親B %d 子 %d / 生まれた数 %d", evo.generation,
               static_cast<int>(evo.nest.size()), evo.populationSize, phase == Phase::Idle ? "待ち" : phaseLabel(phase),
               autoEvolve ? "on" : "off", static_cast<int>(speedOf(speedIndex)), trialLabel(evo.trial), pairA, pairB, cmpChild,
               static_cast<int>(evo.creatureCount()));
    return true;
  }
  if (cmd == "pick") {
    const int i = number(-1);
    if (i < 0 || i >= static_cast<int>(evo.population.size())) return out = "使い方: lab pick 0〜11（牧場の何番目か）", false;
    if (busy()) return out = "世代交代の間はえらべません", false;
    onCreatureClicked(evo.population[static_cast<std::size_t>(i)]);
    out = text("えらびました: %s（親A %d / 親B %d）", evo.get(evo.population[static_cast<std::size_t>(i)])->name.c_str(), pairA, pairB);
    return true;
  }
  if (cmd == "breed") {
    const int child = breedSelected();
    if (child == 0) return out = "産めません（2 体えらんでいない・巣がいっぱい・世代交代の間）", false;
    const Creature* c = evo.get(child);
    out = text("生まれました: %s（第 %d 世代、突然変異 %d か所）", c->name.c_str(), c->generation, c->mutationCount());
    return true;
  }
  if (cmd == "next") {
    if (busy()) return out = "世代交代の途中です", false;
    startCycle();
    out = "試練を始めました";
    return true;
  }
  if (cmd == "auto") {
    const bool want = arg != "off";
    if (want != autoEvolve) toggleAuto();
    out = autoEvolve ? "自動で進化: on" : "自動で進化: off";
    return true;
  }
  if (cmd == "speed") {
    speedIndex = std::clamp(number(0), 0, kSpeedCount - 1);
    out = text("速さ ×%d", static_cast<int>(speedOf(speedIndex)));
    return true;
  }
  if (cmd == "trial") {
    setTrial(number(0));
    out = text("試練: %s", trialLabel(evo.trial));
    return true;
  }
  if (cmd == "tab") {
    if (arg == "pair") tab = Tab::Pair;
    else if (arg == "tree") tab = Tab::Tree;
    else if (arg == "evo") tab = Tab::Evo;
    else return out = "使い方: lab tab pair / tree / evo", false;
    out = "タブ: " + arg;
    return true;
  }
  if (cmd == "skip") {
    skipGenerations(std::max(1, number(1)));
    out = text("第 %d 世代まで進めました", evo.generation);
    return true;
  }
  if (cmd == "focus") {
    int id = 0;
    if (arg == "child") id = cmpChild;
    else if (arg == "champion") id = evo.history.empty() ? 0 : evo.history.back().champion;
    else id = number(0);
    if (!evo.get(id)) return out = "その個体はいません", false;
    focus = id;
    out = "家系図の中心: " + evo.get(id)->name;
    return true;
  }
  if (cmd == "family") {
    const Creature* c = evo.get(focus);
    if (!c || c->parentA == 0) return out = "はじまりの世代には両親がいません", false;
    compareFamily();
    out = text("%s と両親（%s・%s）をくらべます", c->name.c_str(), evo.get(c->parentA)->name.c_str(), evo.get(c->parentB)->name.c_str());
    return true;
  }
  if (cmd == "clear") {
    clearPair();
    out = "えらび直し";
    return true;
  }
  if (cmd == "reset") {
    reset();
    out = "はじめから";
    return true;
  }
  if (cmd == "click") {
    float x = 0.0f, y = 0.0f;
    std::istringstream again(line);
    again >> cmd >> x >> y;
    LabPointer p;
    p.position = {x, y};
    p.down = p.pressed = true;
    pointer(p);
    p.down = p.pressed = false;
    p.released = true;
    pointer(p);
    out = text("クリック %.0f %.0f", x, y);
    return true;
  }
  out = "lab のコマンド: status / pick N / breed / next / auto on|off / speed N / trial N / tab pair|tree|evo / skip N / focus child|champion|ID / family / clear / reset / click X Y";
  return false;
}

// ---------------------------------------------------------------- nodes

namespace {

void applyNode(BreedingLab& lab, const Node& n) {
  lab.seed = n.getInt("seed");
  lab.evo.mutationRate = n.getFloat("mutation_rate");
  lab.evo.mutationStrength = n.getFloat("mutation_strength");
  lab.evo.trial = std::clamp(n.getInt("trial"), 0, kTrialCount - 1);
  lab.speedIndex = std::clamp(n.getInt("speed"), 0, BreedingLab::kSpeedCount - 1);
  lab.reset();
}

// Not playing (the editor's 2D view): a still picture of generation 1 for the node's seed.
const BreedingLab& previewFor(const Node& n) {
  static BreedingLab preview;
  static nodes::NodeId id = nodes::kNoNode;
  static std::uint64_t revision = ~0ULL;
  if (id != n.id() || revision != n.revision()) {
    id = n.id();
    revision = n.revision();
    applyNode(preview, n);
    preview.step(1.0f);  // past the fade-in of a new generation, so the creatures show
  }
  return preview;
}

}  // namespace

void registerModule() {
  using nodes::ClassDB;
  using nodes::enumProp;
  using nodes::prop;
  using nodes::rangeProp;
  ClassDB& db = ClassDB::instance();
  if (db.exists("BreedingLab2D")) return;

  nodes::ClassInfo lab;
  lab.name = "BreedingLab2D";
  lab.parent = "Node2D";
  lab.labelJa = "ブリードラボ";
  lab.descriptionJa =
      "進化と繁殖の画面（1280×720）。2 体をペアにして子を産ませ、試練と選抜で世代を重ねる。家系図・親子の比較つき。位置は 0, 0 に置く";
  lab.module = "breeding";
  lab.properties = {
      prop("seed", 20261216, "はじまりの種（同じ数なら同じ生き物から始まる）", "はじまり"),
      rangeProp("mutation_rate", 0.15f, 0.0f, 0.6f, 0.01f, "小さな突然変異の確率（遺伝子 1 個あたり）", "遺伝"),
      rangeProp("mutation_strength", 0.08f, 0.0f, 0.3f, 0.01f, "小さな突然変異の幅", "遺伝"),
      enumProp("trial", 0, {"草原レース", "高い木の実", "寒い冬", "夜の森"}, "試練", "進み方"),
      enumProp("speed", 0, {"×1", "×3", "×10", "×40"}, "世代交代の速さ", "進み方"),
      prop("auto_evolve", false, "プレイを始めたら自動で進化", "進み方"),
      prop("generation", 1, "今の世代（プレイ中に増える）", "状態"),
      prop("nest_count", 0, "巣にいる子の数", "状態"),
      prop("creature_count", 12, "これまでに生まれた数", "状態"),
      prop("phase", 0, "段階（0 待ち・1 試練・2 選抜・3 繁殖・4 誕生）", "状態"),
      prop("best_score", 0.0f, "いちばん最近の試練の最高点", "状態"),
  };
  db.registerClass(lab);

  nodes::CanvasItems::instance().registerType(
      "BreedingLab2D",
      nodes::CanvasItemType{[](const Node& n, const glm::mat3& xf, nodes::CanvasPainter& p) {
                              if (g_live && g_liveNode == n.id()) g_live->draw(p, xf);
                              else previewFor(n).draw(p, xf);
                            },
                            [](const Node&) -> std::optional<nodes::CanvasRect> {
                              return nodes::CanvasRect{glm::vec2{0.0f}, layout::kScreen};
                            }});
}

void BreedingRunner::start(nodes::SceneTree& tree) {
  stop();
  const Node* found = nullptr;
  for (const Node* n : tree.all())
    if (n->type() == "BreedingLab2D" && nodes::isVisibleInTree(*n)) {
      found = n;
      break;
    }
  if (!found) return;
  node_ = found->id();
  lab_ = BreedingLab{};
  applyNode(lab_, *found);
  if (found->getBool("auto_evolve")) lab_.toggleAuto();
  lastGeneration_ = lab_.evo.generation;
  active_ = true;
  g_live = &lab_;
  g_liveNode = node_;
}

void BreedingRunner::stop() {
  if (g_live == &lab_) {
    g_live = nullptr;
    g_liveNode = nodes::kNoNode;
  }
  active_ = false;
  node_ = nodes::kNoNode;
}

void BreedingRunner::writeBack(Node& node) {
  node.set("generation", lab_.evo.generation);
  node.set("nest_count", static_cast<int>(lab_.evo.nest.size()));
  node.set("creature_count", static_cast<int>(lab_.evo.creatureCount()));
  node.set("phase", static_cast<int>(lab_.phase));
  node.set("trial", lab_.evo.trial);
  node.set("speed", lab_.speedIndex);
  node.set("best_score", lab_.evo.history.empty() ? 0.0f : static_cast<float>(lab_.evo.history.back().best));
}

std::vector<std::string> BreedingRunner::step(nodes::SceneTree& tree, float dt) {
  std::vector<std::string> events;
  if (!active_) return events;
  Node* node = tree.find(node_);
  if (!node) {
    stop();
    return events;
  }
  lab_.step(std::min(dt, 0.25f));  // after a long pause, do not jump whole generations
  writeBack(*node);
  if (lab_.evo.generation != lastGeneration_) {
    lastGeneration_ = lab_.evo.generation;
    const HistoryEntry* last = lab_.evo.history.empty() ? nullptr : &lab_.evo.history.back();
    events.push_back(text("generation %d (best %.1f, avg %.1f)", lab_.evo.generation, last ? last->best : 0.0, last ? last->avg : 0.0));
  }
  return events;
}

void BreedingRunner::pointer(nodes::SceneTree& tree, glm::vec2 canvasPosition, bool down, bool pressed, bool released) {
  if (!active_) return;
  const Node* node = tree.find(node_);
  if (!node) return;
  LabPointer p;
  p.position = nodes::apply2D(glm::inverse(nodes::CanvasItems::instance().transformOf(*node)), canvasPosition);
  p.down = down;
  p.pressed = pressed;
  p.released = released;
  lab_.pointer(p);
}

bool BreedingRunner::command(nodes::SceneTree& tree, const std::string& line, std::string& out) {
  if (!active_) {
    out = "ブリードラボが動いていません（BreedingLab2D のあるシーンでプレイ中に使います）";
    return false;
  }
  const bool ok = lab_.command(line, out);
  if (Node* node = tree.find(node_)) writeBack(*node);
  return ok;
}

}  // namespace devibe::breeding
