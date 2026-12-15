#include "devibe/evo/evo_nodes.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/class_db.h"
#include "devibe/nodes/transform.h"
#include "evo_internal.h"

namespace devibe::evo {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::enumProp;
using nodes::Node;
using nodes::prop;
using nodes::rangeProp;

namespace {

const EvoState* gActive = nullptr;

bool isPanel(const std::string& type) { return type == "EvoControls2D" || type == "EvoSettings2D"; }

// The pointer in a node's own space.
glm::vec2 toLocal(const Node& n, glm::vec2 canvasPoint) {
  return nodes::apply2D(glm::inverse(nodes::globalTransform2D(n)), canvasPoint);
}

std::string fixed1(float v) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(v));
  return text;
}

}  // namespace

const EvoState* activeState() { return gActive; }
void setActiveState(const EvoState* state) { gActive = state; }

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("EvoPond2D")) return;

  ClassInfo pond;
  pond.name = "EvoPond2D";
  pond.parent = "Node2D";
  pond.labelJa = "進化の池";
  pond.descriptionJa = "生き物がえさを取り合い、よく食べたものが親になって、体と動きが世代ごとに進化する。プレイすると動く";
  pond.module = "evolution";
  pond.properties = {
      prop("size", glm::vec2{942.0f, 438.0f}, "表示の大きさ（px。池の形もこの縦横の比になる）", "池"),
      enumProp("environment", 0, {kEnvNames[0], kEnvNames[1], kEnvNames[2]}, "環境", "池"),
      rangeProp("generation_seconds", 24.0f, 5.0f, 120.0f, 1.0f, "1世代の長さ（秒）", "池"),
      prop("seed", 7, "種（同じ数なら同じ進化になる）", "池"),
      prop("backdrop", glm::vec4{0.039f, 0.067f, 0.118f, 1.0f}, "プレイ中に画面全体へ敷く色（透明なら敷かない）", "池"),
      prop("population", 24, "1世代の数（8〜60。プレイを始めるときに決まる）", "進化"),
      prop("parents", 6, "親に選ぶ数（成績の上位から）", "進化"),
      prop("elites", 2, "そのまま次の世代に残す数", "進化"),
      rangeProp("mutation_rate", 0.18f, 0.02f, 0.6f, 0.01f, "変異の起きやすさ（遺伝子1つあたり）", "進化"),
      rangeProp("mutation_strength", 0.12f, 0.02f, 0.4f, 0.01f, "変異の大きさ", "進化"),
      enumProp("speed", 0, {"×1", "×2", "×4", "×8"}, "泳ぐ速さ", "進め方"),
      prop("paused", false, "一時停止", "進め方"),
      prop("fast_forward", 0, "早送りする世代の数（0 = しない。プレイ中に減っていく）", "進め方"),
      prop("generation", 1, "いまの世代（プレイ中に増える）", "状態"),
      prop("best_score", 0.0f, "前の世代の最高スコア", "状態"),
      prop("mean_score", 0.0f, "前の世代の平均スコア", "状態"),
      prop("families", 24, "子孫が残っている家系の数", "状態"),
  };
  db.registerClass(pond);

  struct Panel {
    const char* name;
    const char* label;
    const char* description;
    glm::vec2 size;
  };
  const Panel panels[] = {
      {"EvoControls2D", "進化の操作バー", "題名・世代・環境・一時停止・速さ・早送り・最初から。早送り中の待ち時間の表示もここが描く（いちばん前に置く）",
       {1252.0f, 44.0f}},
      {"EvoChart2D", "進化のスコアのグラフ", "世代ごとの最高と平均の折れ線", {300.0f, 140.0f}},
      {"EvoGenes2D", "進化の遺伝子バー", "遺伝子ごとの平均。白い線が第1世代", {300.0f, 288.0f}},
      {"EvoGallery2D", "歴代チャンピオン", "各世代の1位の姿を世代順に並べる", {942.0f, 128.0f}},
      {"EvoSettings2D", "進化のしかた", "変異の起きやすさ・大きさと、残っている家系の数", {300.0f, 128.0f}},
  };
  for (const Panel& panel : panels) {
    ClassInfo info;
    info.name = panel.name;
    info.parent = "Node2D";
    info.labelJa = panel.label;
    info.descriptionJa = std::string(panel.description) + "。シーンの最初の「進化の池」を表示する";
    info.module = "evolution";
    info.properties = {prop("size", panel.size, "大きさ（px）", "表示")};
    db.registerClass(info);
  }
  registerDrawers();
}

EvoRunner::EvoRunner() = default;
EvoRunner::~EvoRunner() { stop(); }

Phase EvoRunner::phase() const { return state_ ? state_->phase : Phase::Swim; }
const Population* EvoRunner::population() const { return state_ ? state_->pop.get() : nullptr; }
const PondSim* EvoRunner::sim() const { return state_ ? state_->sim.get() : nullptr; }
int EvoRunner::selectedId() const { return state_ ? state_->selectedId : -1; }

void EvoRunner::start(nodes::SceneTree& tree) {
  stop();
  Node* pond = nullptr;
  for (Node* n : tree.all())
    if (n->type() == "EvoPond2D" && nodes::isVisibleInTree(*n)) {
      pond = n;
      break;
    }
  if (!pond) return;
  state_ = std::make_unique<EvoState>();
  EvoState& s = *state_;
  s.pond = pond->id();
  s.seed = pond->getInt("seed");
  const int size = std::clamp(pond->getInt("population"), 8, 60);
  s.pop = std::make_unique<Population>(pondGenes(), size, static_cast<std::uint64_t>(s.seed));
  s.sim = std::make_unique<PondSim>(*s.pop, static_cast<std::uint64_t>(s.seed), pondSimSize(*pond));
  applySettings(*pond);
  s.shownMeans = s.pop->geneMeans();
  pond->set("generation", 1);
  pond->set("families", s.pop->families());
  setActiveState(state_.get());
}

void EvoRunner::stop() {
  if (state_ && activeState() == state_.get()) setActiveState(nullptr);
  state_.reset();
}

// The node's properties are the settings: the inspector, the console and the buttons all change
// the same values, and they are read here every frame.
void EvoRunner::applySettings(Node& pond) {
  EvoState& s = *state_;
  if (pond.getInt("seed") != s.seed) restart(pond);
  s.pop->parentCount = std::clamp(pond.getInt("parents"), 2, s.pop->size);
  s.pop->eliteCount = std::clamp(pond.getInt("elites"), 0, s.pop->size / 2);
  s.pop->mutationRate = std::clamp(pond.getFloat("mutation_rate"), 0.0f, 1.0f);
  s.pop->mutationStrength = std::clamp(pond.getFloat("mutation_strength"), 0.0f, 1.0f);
  s.sim->duration = std::clamp(pond.getFloat("generation_seconds"), 5.0f, 300.0f);
  const int env = std::clamp(pond.getInt("environment"), 0, static_cast<int>(PondSim::EnvCount) - 1);
  if (env != s.sim->environment) s.sim->setEnvironment(env);
}

void EvoRunner::restart(Node& pond) {
  EvoState& s = *state_;
  s.seed = pond.getInt("seed");
  s.pop->reset(static_cast<std::uint64_t>(s.seed));
  s.sim = std::make_unique<PondSim>(*s.pop, static_cast<std::uint64_t>(s.seed), pondSimSize(pond));
  s.selectedId = -1;
  s.tickDebt = 0.0f;
  s.shownMeans = s.pop->geneMeans();
  pond.set("fast_forward", 0);
  pond.set("generation", 1);
  pond.set("best_score", 0.0f);
  pond.set("mean_score", 0.0f);
  pond.set("families", s.pop->families());
  beginSwim();
}

void EvoRunner::closeGeneration(Node& pond, std::vector<std::string>& events) {
  EvoState& s = *state_;
  s.sim->scoreGeneration();
  const Record& r = s.pop->finishGeneration();
  pond.set("best_score", r.best);
  pond.set("mean_score", r.mean);
  events.push_back("generation " + std::to_string(r.generation) + ": best " + fixed1(r.best) + " mean " + fixed1(r.mean));
}

void EvoRunner::beginSelect(Node& pond, std::vector<std::string>& events) {
  EvoState& s = *state_;
  closeGeneration(pond, events);
  const Record& r = s.pop->history.back();
  s.phase = Phase::Select;
  s.phaseTime = 0.0f;
  s.parentRanks.clear();
  for (int id : r.parents)
    if (const Genome* g = s.pop->find(id)) s.parentRanks[id] = g->rank;
  s.banner = "第 " + std::to_string(r.generation) + " 世代がおわりました";
  s.bannerSub = "えさをよく食べた上位 " + std::to_string(r.parents.size()) + " ひきが親になります（1位のスコア " + fixed1(r.best) + "）";
}

void EvoRunner::beginBirth() {
  EvoState& s = *state_;
  s.pop->breedNext();
  s.sim->startGeneration();
  s.phase = Phase::Birth;
  s.phaseTime = 0.0f;
  s.parentRanks.clear();
  int carried = 0;
  for (const Genome& g : s.pop->individuals) carried += g.carried ? 1 : 0;
  s.banner = "第 " + std::to_string(s.pop->generation) + " 世代がうまれました";
  s.bannerSub = "親の遺伝子をまぜて少し変えた子が " + std::to_string(s.pop->size - carried) + " ひき、前の世代から残ったものが " +
                std::to_string(carried) + " ひき";
}

void EvoRunner::beginSwim() {
  EvoState& s = *state_;
  s.phase = Phase::Swim;
  s.phaseTime = 0.0f;
  s.parentRanks.clear();
  s.banner.clear();
  s.bannerSub.clear();
}

std::vector<std::string> EvoRunner::step(nodes::SceneTree& tree, float dt, glm::vec2 pointer, bool pressed) {
  std::vector<std::string> events;
  if (!state_) return events;
  Node* pond = tree.find(state_->pond);
  if (!pond) {
    stop();
    return events;
  }
  EvoState& s = *state_;
  s.clock += dt;
  s.pointer = pointer;
  applySettings(*pond);

  // which creature the pointer is on (the pond draws a ring around it)
  s.hoverId = -1;
  {
    const glm::vec2 local = toLocal(*pond, pointer);
    const float zoom = pondZoom(*pond, s.sim->size);
    const glm::vec2 origin = pondOrigin(*pond, s.sim->size);
    float best = 1.0e9f;
    for (const Creature& c : s.sim->creatures) {
      const float d = glm::distance(origin + c.pos * zoom, local);
      // small ones are still easy to hit: the area is a little wider than the body
      if (d < std::max(c.halfLen * zoom, 10.0f) + 6.0f && d < best) {
        best = d;
        s.hoverId = c.id;
      }
    }
  }
  if (pressed && click(tree, *pond, pointer)) applySettings(*pond);  // a button's change counts in this frame

  // fast-forward is asked for by the property (button, inspector or console)
  int fast = pond->getInt("fast_forward");
  if (fast > 0 && s.phase != Phase::Fast) {
    if (s.phase == Phase::Select) {  // in the middle of a change of generations: finish it first
      s.pop->breedNext();
      s.sim->startGeneration();
    }
    beginSwim();
    s.phase = Phase::Fast;
    s.fastTotal = fast;
    s.fastElapsed = 0.0f;
  } else if (fast <= 0 && s.phase == Phase::Fast) {
    beginSwim();  // cancelled
  }
  if (s.phase == Phase::Fast && fast > s.fastTotal) s.fastTotal = fast;

  const bool paused = pond->getBool("paused");
  const int speed = kSpeeds[std::clamp(pond->getInt("speed"), 0, 3)];
  // the change of generations stays readable at high speed
  const float interlude = std::min(static_cast<float>(speed), 3.0f);
  switch (s.phase) {
    case Phase::Swim:
      if (!paused) {
        // after a long pause, do not try to catch up for seconds
        s.tickDebt = std::min(s.tickDebt + dt * static_cast<float>(speed), 0.25f * static_cast<float>(speed));
        while (s.tickDebt >= PondSim::kTick && !s.sim->finished()) {
          s.sim->step();
          s.tickDebt -= PondSim::kTick;
        }
        if (s.sim->finished()) {
          s.tickDebt = 0.0f;
          beginSelect(*pond, events);
        }
      }
      break;
    case Phase::Select:
      if (!paused) s.phaseTime += dt * interlude;
      if (s.phaseTime >= kSelectSeconds) beginBirth();
      break;
    case Phase::Birth:
      if (!paused) s.phaseTime += dt * interlude;
      if (s.phaseTime >= kBirthSeconds) beginSwim();
      break;
    case Phase::Fast: {
      s.fastElapsed += dt;
      // a slice per frame, so the wait panel keeps moving and the cancel button answers
      const auto started = std::chrono::steady_clock::now();
      do {
        for (int i = 0; i < 20; ++i) s.sim->step();
        if (s.sim->finished()) {
          closeGeneration(*pond, events);
          s.pop->breedNext();
          s.sim->startGeneration();
          --fast;
        }
      } while (fast > 0 && std::chrono::steady_clock::now() - started < std::chrono::milliseconds(10));
      pond->set("fast_forward", std::max(fast, 0));
      if (fast <= 0) beginSwim();
      break;
    }
  }

  // the selected creature may be gone after a change of generations
  if (s.selectedId >= 0 && !s.pop->find(s.selectedId)) s.selectedId = -1;

  pond->set("generation", s.pop->generation);
  pond->set("families", s.pop->families());

  // the gene bars glide to the new means
  const std::vector<float> means = s.pop->geneMeans();
  if (s.shownMeans.size() != means.size()) s.shownMeans = means;
  const float k = 1.0f - std::exp(-dt * 5.0f);
  for (std::size_t i = 0; i < means.size(); ++i) s.shownMeans[i] += (means[i] - s.shownMeans[i]) * k;
  return events;
}

bool EvoRunner::click(nodes::SceneTree& tree, Node& pond, glm::vec2 pointer) {
  EvoState& s = *state_;
  if (s.phase == Phase::Fast) {
    // only "cancel" answers while the wait panel is up
    if (waitCancelRect(nodes::CanvasItems::instance().viewport).contains(pointer)) pond.set("fast_forward", 0);
    return true;
  }
  for (Node* n : tree.all()) {
    if (!isPanel(n->type()) || !nodes::isVisibleInTree(*n)) continue;
    const glm::vec2 local = toLocal(*n, pointer);
    const std::vector<UiButton> buttons = n->type() == "EvoControls2D" ? controlsButtons(*n, &pond, &s) : settingsButtons(*n);
    for (const UiButton& b : buttons) {
      if (b.enabled && b.rect.contains(local)) {
        press(pond, b.id);
        return true;
      }
    }
  }
  const glm::vec2 local = toLocal(pond, pointer);
  if (s.selectedId >= 0) {
    for (const UiButton& b : cardButtons(pond, &s)) {
      if (b.rect.contains(local)) {
        press(pond, b.id);
        return true;
      }
    }
    if (cardRect(pond).contains(local)) return true;  // a click on the card itself picks nothing
  }
  if (!nodes::CanvasRect{glm::vec2{0.0f}, pond.getVec2("size")}.contains(local)) return false;
  s.selectedId = s.hoverId;  // -1 on empty water: closes the card
  return true;
}

void EvoRunner::press(Node& pond, const std::string& button) {
  EvoState& s = *state_;
  auto nudge = [&pond](const char* name, float by, float lo, float hi) {
    pond.set(name, std::clamp(std::round((pond.getFloat(name) + by) * 100.0f) / 100.0f, lo, hi));
  };
  if (button == "env") {
    pond.set("environment", (pond.getInt("environment") + 1) % static_cast<int>(PondSim::EnvCount));
  } else if (button == "pause") {
    pond.set("paused", !pond.getBool("paused"));
  } else if (button.rfind("speed", 0) == 0 && button.size() == 6) {
    pond.set("speed", std::clamp(button[5] - '0', 0, 3));
  } else if (button == "fast") {
    pond.set("fast_forward", kFastGenerations);
  } else if (button == "restart") {
    pond.set("seed", pond.getInt("seed") + 1);
  } else if (button == "rate-") {
    nudge("mutation_rate", -0.02f, 0.02f, 0.6f);
  } else if (button == "rate+") {
    nudge("mutation_rate", 0.02f, 0.02f, 0.6f);
  } else if (button == "strength-") {
    nudge("mutation_strength", -0.02f, 0.02f, 0.4f);
  } else if (button == "strength+") {
    nudge("mutation_strength", 0.02f, 0.02f, 0.4f);
  } else if (button == "favorite") {
    if (Genome* g = s.pop->find(s.selectedId)) g->favorite = !g->favorite;
  } else if (button == "close") {
    s.selectedId = -1;
  }
}

}  // namespace devibe::evo
