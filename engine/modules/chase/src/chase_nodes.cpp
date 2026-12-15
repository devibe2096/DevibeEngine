#include "devibe/chase/chase_nodes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>

#include "devibe/chase/chase_obs.h"
#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/class_db.h"
#include "devibe/nodes/transform.h"

namespace devibe::chase {

using nodes::CanvasItems;
using nodes::CanvasItemType;
using nodes::CanvasPainter;
using nodes::CanvasRect;
using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::enumProp;
using nodes::Node;
using nodes::prop;
using nodes::rangeProp;

namespace {

std::filesystem::path utf8Path(const std::string& s) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

std::vector<glm::vec2> circle(float r, int sides = 28) {
  std::vector<glm::vec2> pts;
  for (int i = 0; i < sides; ++i) {
    const float a = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(sides);
    pts.push_back({std::cos(a) * r, std::sin(a) * r});
  }
  return pts;
}

CanvasRect wallRect(const Node& n) {
  const glm::vec2 size = glm::max(n.getVec2("size"), glm::vec2{1.0f});
  return {-size * 0.5f, size};
}

std::optional<CanvasRect> circleBounds(const Node& n) {
  const float r = n.getFloat("radius");
  return CanvasRect{glm::vec2{-r}, glm::vec2{2.0f * r}};
}

void drawAgent(const Node& n, const glm::mat3& xf, CanvasPainter& p, bool enemy) {
  const float r = n.getFloat("radius");
  const glm::vec4 color = n.getColor("color") * n.getColor("modulate");
  p.polygon(xf, circle(r), color);
  // a darker middle, so the two are told apart even in the same color
  const glm::vec4 inner{color.r * 0.45f, color.g * 0.45f, color.b * 0.45f, color.a};
  if (enemy) {
    p.polygon(xf, {{-r * 0.55f, -r * 0.2f}, {r * 0.55f, -r * 0.2f}, {r * 0.55f, r * 0.2f}, {-r * 0.55f, r * 0.2f}}, inner);
  } else {
    p.polygon(xf, circle(r * 0.4f, 16), inner);
  }
}

Agent agentFrom(const Node& n) {
  Agent a;
  a.pos = n.getVec2("position");
  a.radius = std::max(1.0f, n.getFloat("radius"));
  a.maxSpeed = std::max(0.0f, n.getFloat("speed"));
  a.accel = std::max(1.0f, n.getFloat("accel"));
  return a;
}

}  // namespace

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("ChaseArena2D")) return;

  ClassInfo arena;
  arena.name = "ChaseArena2D";
  arena.parent = "Node2D";
  arena.labelJa = "追いかけっこの場";
  arena.descriptionJa = "追いかけっこの広さ。すぐ下の子（壁・プレイヤー・敵）でゲームになる。位置は 0, 0 に置く";
  arena.module = "chase";
  arena.properties = {prop("size", glm::vec2{1280.0f, 720.0f}, "広さ（px）", "場"),
                      prop("color", glm::vec4{0.12f, 0.14f, 0.17f, 1.0f}, "床の色", "場"),
                      prop("caught_count", 0, "捕まった回数（プレイ中に増える）", "状態")};
  db.registerClass(arena);

  ClassInfo wall;
  wall.name = "ChaseWall2D";
  wall.parent = "Node2D";
  wall.labelJa = "追いかけっこの壁";
  wall.descriptionJa = "通れない四角（位置が真ん中。回転は使わない）";
  wall.module = "chase";
  wall.properties = {prop("size", glm::vec2{120.0f, 120.0f}, "大きさ（px）", "壁"),
                     prop("color", glm::vec4{0.42f, 0.45f, 0.52f, 1.0f}, "色", "壁")};
  db.registerClass(wall);

  ClassInfo player;
  player.name = "ChasePlayer2D";
  player.parent = "Node2D";
  player.labelJa = "追いかけっこのプレイヤー";
  player.descriptionJa = "逃げる側。move_*（WASD・矢印・スティック）で動く。「逃げる AI」にすると自動で逃げる";
  player.module = "chase";
  player.properties = {rangeProp("radius", 16.0f, 2.0f, 200.0f, 0.5f, "半径（px）", "体"),
                       rangeProp("speed", 220.0f, 0.0f, 2000.0f, 1.0f, "速さ（px/秒）", "動き"),
                       rangeProp("accel", 1600.0f, 1.0f, 20000.0f, 10.0f, "加速（px/秒²）", "動き"),
                       enumProp("control", 0, {"キー操作", "逃げる AI"}, "動かし方", "動き"),
                       rangeProp("bot_skill", 1.0f, 0.0f, 1.0f, 0.05f, "逃げる AI のうまさ（0〜1）", "動き"),
                       prop("color", glm::vec4{0.35f, 0.75f, 1.0f, 1.0f}, "色", "体")};
  db.registerClass(player);

  ClassInfo enemy;
  enemy.name = "ChaseEnemy2D";
  enemy.parent = "Node2D";
  enemy.labelJa = "追いかけっこの敵";
  enemy.descriptionJa = "追う側。「まっすぐ追う」「学習した AI」（tools/chase_rl で学習したポリシー JSON）か、"
                        "「ステートツリー」（子の StateTree が ChaseTaskMove で動きを選ぶ）";
  enemy.module = "chase";
  enemy.properties = {rangeProp("radius", 16.0f, 2.0f, 200.0f, 0.5f, "半径（px）", "体"),
                      rangeProp("speed", 210.0f, 0.0f, 2000.0f, 1.0f, "速さ（px/秒）", "動き"),
                      rangeProp("accel", 1600.0f, 1.0f, 20000.0f, 10.0f, "加速（px/秒²）", "動き"),
                      enumProp("brain", 0, {"まっすぐ追う", "学習した AI", "ステートツリー"}, "考え方", "動き"),
                      prop("policy", std::string{"data/chase_policy.json"}, "ポリシー JSON（プロジェクトから）", "動き"),
                      prop("color", glm::vec4{1.0f, 0.38f, 0.32f, 1.0f}, "色", "体"),
                      prop("state_tree", std::string{}, "ステートツリーのパス（空なら子の StateTree）", "動き")};
  enemy.properties[4].hint = nodes::Hint::File;
  enemy.properties[4].filter = ".json";
  db.registerClass(enemy);

#if DEVIBE_MODULE_STATETREE
  statetree::registerModule();
  ClassInfo move;
  move.name = "ChaseTaskMove";
  move.parent = "StateTask";
  move.labelJa = "タスク: 敵の動き";
  move.descriptionJa = "ステートツリーで動く追いかけっこの敵の動き方。状態が動いている間これで動く（深い状態のものが優先）";
  move.module = "chase";
  move.properties = {enumProp("mode", 0, {"まっすぐ追う", "学習した AI", "うろつく", "止まる"}, "動き方", "敵の動き"),
                     rangeProp("speed_scale", 1.0f, 0.0f, 1.0f, 0.05f, "速さの倍率（0〜1）", "敵の動き")};
  db.registerClass(move);
#endif

  CanvasItems& items = CanvasItems::instance();
  items.registerType("ChaseArena2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
        const glm::vec2 size = n.getVec2("size");
        p.rect(xf, {glm::vec2{0.0f}, size}, n.getColor("color") * n.getColor("modulate"));
        p.frame(xf, {glm::vec2{0.0f}, size}, {0.55f, 0.6f, 0.68f, 1.0f}, 2.0f);
      },
      [](const Node& n) -> std::optional<CanvasRect> { return CanvasRect{glm::vec2{0.0f}, n.getVec2("size")}; }});
  items.registerType("ChaseWall2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
        p.rect(xf, wallRect(n), n.getColor("color") * n.getColor("modulate"));
      },
      [](const Node& n) -> std::optional<CanvasRect> { return wallRect(n); }});
  items.registerType("ChasePlayer2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) { drawAgent(n, xf, p, false); }, circleBounds});
  items.registerType("ChaseEnemy2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) { drawAgent(n, xf, p, true); }, circleBounds});
}

void ChaseRunner::start(nodes::SceneTree& tree, const std::string& projectDir) {
  stop();
  const Node* arena = nullptr;
  for (const Node* n : tree.all())
    if (n->type() == "ChaseArena2D" && nodes::isVisibleInTree(*n)) { arena = n; break; }
  if (!arena) return;
  state_ = ChaseState{};
  state_.field.size = glm::max(arena->getVec2("size"), glm::vec2{64.0f});
  const Node* player = nullptr;
  const Node* enemy = nullptr;
  for (const auto& c : arena->children()) {
    if (!c->getBool("visible")) continue;
    if (c->type() == "ChaseWall2D") {
      const glm::vec2 pos = c->getVec2("position");
      const CanvasRect r = wallRect(*c);
      state_.field.walls.push_back({pos + r.pos, pos + r.pos + r.size});
    } else if (c->type() == "ChasePlayer2D" && !player) {
      player = c.get();
    } else if (c->type() == "ChaseEnemy2D" && !enemy) {
      enemy = c.get();
    }
  }
  if (!player || !enemy) return;
  arena_ = arena->id();
  player_ = player->id();
  enemy_ = enemy->id();
  state_.runner = agentFrom(*player);
  state_.chaser = agentFrom(*enemy);
  playerStart_ = state_.runner.pos;
  enemyStart_ = state_.chaser.pos;
  control_ = static_cast<PlayerControl>(std::clamp(player->getInt("control"), 0, 1));
  botSkill_ = player->getFloat("bot_skill");
  bot_.reseed(12345);

  usePolicy_ = policyLoaded_ = useTree_ = false;
  mode_ = MoveMode::Direct;
  speedScale_ = 1.0f;
  rng_ = 777;
  wanderLeft_ = 0.0f;
  caughtEvent_ = false;
  const auto brain = static_cast<EnemyBrain>(std::clamp(enemy->getInt("brain"), 0, 2));
#if DEVIBE_MODULE_STATETREE
  if (brain == EnemyBrain::StateTree) {
    const Node* treeNode = nullptr;
    const std::string wanted = enemy->getString("state_tree");
    if (!wanted.empty()) {
      treeNode = tree.findByPath(wanted);
    } else {
      for (const auto& c : enemy->children())
        if (c->isA("StateTree")) { treeNode = c.get(); break; }
    }
    if (treeNode && tree_.build(tree, treeNode->id())) {
      for (const std::string& p : tree_.problems()) std::printf("[Chase] ステートツリー %s: %s\n", tree_.treeName().c_str(), p.c_str());
      useTree_ = true;
      statetree::playRuntime().claim(treeNode->id(), &tree_);  // the editor's runtime leaves it to us
    } else {
      std::printf("[Chase] ステートツリーが見つからないので、まっすぐ追います（敵の子に StateTree を置くか state_tree にパスを）\n");
    }
  }
#else
  if (brain == EnemyBrain::StateTree) std::printf("[Chase] statetree モジュールが無いので、まっすぐ追います\n");
#endif
  if (brain == EnemyBrain::Learned || useTree_) {
    std::filesystem::path path = utf8Path(enemy->getString("policy"));
    if (path.is_relative() && !projectDir.empty()) path = utf8Path(projectDir) / path;
    std::string error;
    if (policy_.load(path, &error) && policy_.obsSize() == kObsSize && policy_.actionSize() == kActionSize) {
      policyLoaded_ = true;
      usePolicy_ = brain == EnemyBrain::Learned;
      if (usePolicy_) mode_ = MoveMode::Learned;
    } else if (brain == EnemyBrain::Learned || !useTree_) {
      if (error.empty()) error = "観測の数が合いません（学習し直しが要ります）";
      std::printf("[Chase] 学習した AI を使えないので、まっすぐ追います: %s\n", error.c_str());
    }
  }
  active_ = true;
  resetRound();
#if DEVIBE_MODULE_STATETREE
  if (useTree_) {
    tree_.start(treeParams());  // with the real distance and sight, so the first states fit
  }
#endif
}

void ChaseRunner::stop() {
#if DEVIBE_MODULE_STATETREE
  if (useTree_) {
    statetree::playRuntime().claim(tree_.treeNode(), nullptr);
    tree_.stop();
  }
#endif
  useTree_ = false;
  active_ = false;
  arena_ = player_ = enemy_ = nodes::kNoNode;
  catches_ = 0;
}

void ChaseRunner::resetRound() {
  state_.runner.pos = playerStart_;
  state_.chaser.pos = enemyStart_;
  state_.runner.vel = state_.chaser.vel = glm::vec2{0.0f};
  state_.prevAction = action_ = glm::vec2{0.0f};
  state_.time = 0.0f;
  state_.caught = false;
  clock_ = 0.0f;
  tick_ = 0;
}

glm::vec2 ChaseRunner::decideEnemy() {
  glm::vec2 a{0.0f};
  switch (mode_) {
    case MoveMode::Direct: a = directChase(state_); break;
    case MoveMode::Learned:
      if (policyLoaded_) {
        const Observation obs = buildObservation(state_);
        const std::vector<float> out = policy_.forward(obs.data());
        a = {out[0], out[1]};
      } else {
        a = directChase(state_);  // no policy: the safe fallback, like the "学習した AI" brain
      }
      break;
    case MoveMode::Wander: a = wander(); break;
    case MoveMode::Stop: break;
  }
  return a * speedScale_;
}

// Walks one way for a while, turns when a wall is near or the time is up (deterministic per round).
glm::vec2 ChaseRunner::wander() {
  auto rnd = [&] {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ & 0xFFFFFF) / static_cast<float>(0x1000000);
  };
  const Agent& me = state_.chaser;
  wanderLeft_ -= kPhysicsDt * static_cast<float>(kDecisionEvery);
  const float lookAhead = me.radius + 50.0f;
  if (wanderLeft_ <= 0.0f || castRay(state_.field, me.pos, wanderDir_, lookAhead) < lookAhead) {
    // try a few random ways and keep the first that is free (else the freest one)
    float best = -1.0f;
    for (int i = 0; i < 8; ++i) {
      const float ang = rnd() * 6.2831853f;
      const glm::vec2 d{std::cos(ang), std::sin(ang)};
      const float free = castRay(state_.field, me.pos, d, 200.0f);
      if (free > best) {
        best = free;
        wanderDir_ = d;
      }
      if (free >= 200.0f) break;
    }
    wanderLeft_ = 0.8f + rnd() * 1.4f;
  }
  return wanderDir_;
}

std::map<std::string, float> ChaseRunner::treeParams() const {
  return {{"distance", glm::distance(state_.runner.pos, state_.chaser.pos)},
          {"has_los", lineOfSight(state_.field, state_.chaser.pos, state_.runner.pos) ? 1.0f : 0.0f},
          {"player_speed", glm::length(state_.runner.vel)},
          {"catches", static_cast<float>(catches_)}};
}

void ChaseRunner::tickTree([[maybe_unused]] nodes::SceneTree& tree) {
#if DEVIBE_MODULE_STATETREE
  if (!useTree_) return;
  for (const auto& [k, v] : treeParams()) tree_.setParam(k, v);
  if (caughtEvent_) tree_.sendEvent("caught");
  caughtEvent_ = false;
  tree_.tick(kPhysicsDt * static_cast<float>(kDecisionEvery));
  for (const std::string& line : tree_.takeLog()) std::printf("[StateTree] %s: %s\n", tree_.treeName().c_str(), line.c_str());
  // the deepest active ChaseTaskMove decides the move; none = stand still
  mode_ = MoveMode::Stop;
  speedScale_ = 1.0f;
  for (int t : tree_.activeTasks()) {
    const statetree::TaskInfo& info = tree_.tasks()[static_cast<std::size_t>(t)];
    if (info.type != "ChaseTaskMove") continue;
    if (const Node* n = tree.find(info.node)) {
      mode_ = static_cast<MoveMode>(std::clamp(n->getInt("mode"), 0, 3));
      speedScale_ = std::clamp(n->getFloat("speed_scale"), 0.0f, 1.0f);
    }
    break;
  }
  if (Node* n = tree.find(tree_.treeNode())) {
    const std::string text = tree_.activePathText();
    if (n->getString("active_state") != text) n->set("active_state", text);
  }
#endif
}

std::vector<std::string> ChaseRunner::step(nodes::SceneTree& tree, float dt, glm::vec2 playerAxis) {
  std::vector<std::string> events;
  if (!active_) return events;
  Node* player = tree.find(player_);
  Node* enemy = tree.find(enemy_);
  Node* arena = tree.find(arena_);
  if (!player || !enemy || !arena) {
    stop();
    return events;
  }
  clock_ = std::min(clock_ + dt, 0.25f);  // after a long pause, do not try to catch up for seconds
  while (clock_ >= kPhysicsDt) {
    clock_ -= kPhysicsDt;
    if (tick_ % kDecisionEvery == 0) {  // the same rhythm as training: decide, then 2 physics steps
      if (tick_ > 0) state_.prevAction = action_;
      if (useTree_) tickTree(tree);
      action_ = decideEnemy();
    }
    const glm::vec2 runnerDir = control_ == PlayerControl::Bot
                                    ? bot_.decide(state_.runner, state_.chaser, state_.field, botSkill_, kPhysicsDt)
                                    : playerAxis;
    stepPhysics(state_, runnerDir, action_);
    ++tick_;
    if (state_.caught) {
      ++catches_;
      arena->set("caught_count", catches_);
      events.push_back("caught " + std::to_string(catches_) + " (" + std::to_string(state_.time).substr(0, 4) + " s)");
      caughtEvent_ = true;  // the state tree hears it at the next decision
      resetRound();
    }
  }
  player->set("position", state_.runner.pos);
  enemy->set("position", state_.chaser.pos);
  return events;
}

}  // namespace devibe::chase
