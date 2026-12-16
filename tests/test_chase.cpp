// The chase module: the simulation (walls, rays, sight), the chaser's observation, the policy JSON
// (including the trained one in projects/starter/data, checked against Python's own answers), and
// the nodes in play (ChaseRunner).

#include <cmath>
#include <filesystem>
#include <string>

#include "devibe/chase/chase_nodes.h"
#include "devibe/chase/chase_obs.h"
#include "devibe/chase/chase_sim.h"
#include "devibe/chase/mlp_policy.h"
#include "devibe/nodes/node.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::chase;

namespace {
bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) < eps; }

Field oneWall() {
  Field f;
  f.size = {1000.0f, 600.0f};
  f.walls = {Wall{{400.0f, 200.0f}, {500.0f, 400.0f}}};
  return f;
}

// Arena with a player and an enemy, as the editor would hold it.
nodes::SceneTree chaseTree(glm::vec2 playerPos, glm::vec2 enemyPos) {
  registerModule();
  nodes::SceneTree tree("Node2D", "Scene");
  nodes::Node* arena = tree.create("ChaseArena2D", &tree.root(), "Arena");
  nodes::Node* wall = tree.create("ChaseWall2D", arena, "Wall");
  wall->set("position", glm::vec2{640.0f, 600.0f});
  tree.create("ChasePlayer2D", arena, "Player")->set("position", playerPos);
  tree.create("ChaseEnemy2D", arena, "Enemy")->set("position", enemyPos);
  return tree;
}
}  // namespace

TEST_CASE(agent_stops_at_a_wall_and_slides) {
  const Field f = oneWall();
  Agent a;
  a.pos = {300.0f, 250.0f};
  a.maxSpeed = 200.0f;
  for (int i = 0; i < 120; ++i) stepAgent(a, {1.0f, 0.3f}, f, kPhysicsDt);
  CHECK(a.pos.x <= 400.0f - a.radius + 0.01f);  // never inside the wall
  CHECK(a.pos.y > 300.0f);                      // slid down along it
  for (int i = 0; i < 600; ++i) stepAgent(a, {-1.0f, -1.0f}, f, kPhysicsDt);
  CHECK(near(a.pos.x, a.radius) && near(a.pos.y, a.radius));  // the border holds too
}

TEST_CASE(rays_and_line_of_sight) {
  const Field f = oneWall();
  CHECK(near(castRay(f, {300.0f, 300.0f}, {1.0f, 0.0f}, 1000.0f), 100.0f));    // the wall
  CHECK(near(castRay(f, {300.0f, 300.0f}, {-1.0f, 0.0f}, 1000.0f), 300.0f));   // the border
  CHECK(near(castRay(f, {300.0f, 300.0f}, {0.0f, 1.0f}, 50.0f), 50.0f));       // nothing near
  CHECK(!lineOfSight(f, {300.0f, 300.0f}, {700.0f, 300.0f}));
  CHECK(lineOfSight(f, {300.0f, 100.0f}, {700.0f, 100.0f}));
  CHECK(blocked(f, {450.0f, 300.0f}, 0.0f) && !blocked(f, {300.0f, 300.0f}, 16.0f));
}

TEST_CASE(observation_matches_the_godot_layout) {
  ChaseState s;
  s.field = oneWall();
  s.chaser.pos = {100.0f, 100.0f};
  s.runner.pos = {400.0f, 100.0f};
  s.chaser.maxSpeed = 200.0f;
  s.runner.vel = {800.0f, 0.0f};  // 4x the chaser's top speed: clamped to 2, then / 2 = 1
  s.prevAction = {0.5f, -2.0f};
  const Observation o = buildObservation(s);
  static_assert(kObsSize == 26);
  CHECK(near(o[0], 1.0f) && near(o[1], 0.0f));
  CHECK(near(o[2], 300.0f / kDistNorm));
  CHECK(near(o[3], 1.0f) && near(o[5], 0.0f));
  CHECK(near(o[7], 1.0f));
  CHECK(near(o[8], 0.5f) && near(o[9], -1.0f));
  CHECK(near(o[10 + kRayCount * 3 / 4], 0.5f));  // straight up: the border 100 px away of 200
  CHECK(near(o[10], 0.0f));                       // to the right: nothing within 200 px
}

TEST_CASE(mlp_forward_and_bad_shapes) {
  MlpPolicy p;
  // 2 -> 2 (tanh) -> 1: tanh(x0 + x1), tanh(x0 - x1) -> 2*h0 - h1 + 0.1
  const std::string ok =
      R"({"obs_size":2,"action_size":1,"layers":[{"in":2,"out":2,"act":"tanh","w":[1,1,1,-1],"b":[0,0]},)"
      R"({"in":2,"out":1,"act":"linear","w":[2,-1],"b":[0.1]}],"test_cases":[{"obs":[0.2,0.1],"action":[0.5]}]})";
  CHECK(p.loadFromText(ok));
  const float obs[2] = {0.2f, 0.1f};
  const float expected = 2.0f * std::tanh(0.3f) - std::tanh(0.1f) + 0.1f;
  CHECK(near(p.forward(obs)[0], expected, 1e-5f));
  CHECK(near(p.verifyTestCases(), std::fabs(expected - 0.5f), 1e-5f));
  const float big[2] = {5.0f, 0.0f};
  CHECK(p.forward(big)[0] <= 1.0f);  // clamped
  CHECK(!p.loadFromText(R"({"obs_size":2,"action_size":1,"layers":[{"in":2,"out":1,"act":"linear","w":[1],"b":[0]}]})"));
  CHECK(!p.loadFromText("not json"));
  CHECK(!p.load("no/such/policy.json"));
}

TEST_CASE(trained_policy_matches_python) {
  const std::filesystem::path path = std::filesystem::path(DEVIBE_SOURCE_DIR) / "projects/starter/data/chase_policy.json";
  if (!std::filesystem::exists(path)) {
    std::printf("    (no trained policy yet: %s)\n", path.string().c_str());
    return;
  }
  MlpPolicy p;
  std::string error;
  CHECK(p.load(path, &error));
  CHECK(p.obsSize() == kObsSize && p.actionSize() == kActionSize);
  CHECK(p.testCaseCount() > 0);
  const float worst = p.verifyTestCases();
  std::printf("    trained policy: %zu test cases, largest difference from SB3 %.2e\n", p.testCaseCount(), worst);
  CHECK(worst >= 0.0f && worst < 1e-4f);
}

TEST_CASE(straight_chaser_catches_a_still_runner) {
  ChaseState s;
  s.field = presetField(3);  // open
  s.runner.pos = {200.0f, 360.0f};
  s.chaser.pos = {900.0f, 360.0f};
  for (int i = 0; i < 600 && !s.caught; ++i) stepPhysics(s, {0.0f, 0.0f}, directChase(s));
  CHECK(s.caught);
  CHECK(s.time > 3.0f && s.time < 4.5f);  // 700 - 32 px at 210 px/s, plus speeding up
}

TEST_CASE(runner_bot_keeps_away_and_out_of_walls) {
  ChaseState s;
  s.field = presetField(0);
  std::uint32_t seed = 7;
  randomStart(s, seed, 350.0f);
  CHECK(glm::length(s.runner.pos - s.chaser.pos) >= 350.0f);
  RunnerBot bot(3);
  s.chaser.maxSpeed = 150.0f;  // a slow chaser: a good runner is never caught
  for (int i = 0; i < 60 * 20 && !s.caught; ++i)
    stepPhysics(s, bot.decide(s.runner, s.chaser, s.field, 1.0f, kPhysicsDt), directChase(s));
  CHECK(!s.caught);
  CHECK(!blocked(s.field, s.runner.pos, s.runner.radius - 0.5f));
}

TEST_CASE(nodes_play_a_round) {
  nodes::SceneTree tree = chaseTree({200.0f, 360.0f}, {300.0f, 360.0f});
  ChaseRunner r;
  r.start(tree, {});
  CHECK(r.active() && !r.usingPolicy());
  CHECK(r.state().field.walls.size() == 1);
  std::vector<std::string> events;
  for (int i = 0; i < 30; ++i)
    for (auto& e : r.step(tree, 1.0f / 60.0f, {0.0f, 0.0f})) events.push_back(e);
  CHECK(!events.empty());
  CHECK(tree.findByPath("Scene/Arena")->getInt("caught_count") >= 1);
  // the player moves with the input (x right, y down)
  nodes::SceneTree t2 = chaseTree({200.0f, 360.0f}, {1100.0f, 100.0f});
  ChaseRunner r2;
  r2.start(t2, {});
  for (int i = 0; i < 60; ++i) r2.step(t2, 1.0f / 60.0f, {0.0f, 1.0f});
  const glm::vec2 p = t2.findByPath("Scene/Arena/Player")->getVec2("position");
  CHECK(near(p.x, 200.0f) && p.y > 500.0f);
}

TEST_CASE(learned_brain_falls_back_without_a_policy) {
  nodes::SceneTree tree = chaseTree({200.0f, 360.0f}, {600.0f, 360.0f});
  nodes::Node* enemy = tree.findByPath("Scene/Arena/Enemy");
  enemy->set("brain", 1);
  enemy->set("policy", std::string{"data/missing.json"});
  ChaseRunner r;
  r.start(tree, std::filesystem::temp_directory_path().string());
  CHECK(r.active() && !r.usingPolicy());
  for (int i = 0; i < 30; ++i) r.step(tree, 1.0f / 60.0f, {});
  CHECK(enemy->getVec2("position").x < 600.0f);  // still chases (straight)
}

TEST_CASE(learned_brain_loads_the_trained_policy) {
  const std::filesystem::path project = std::filesystem::path(DEVIBE_SOURCE_DIR) / "projects/starter";
  if (!std::filesystem::exists(project / "data/chase_policy.json")) return;
  nodes::SceneTree tree = chaseTree({200.0f, 360.0f}, {900.0f, 360.0f});
  tree.findByPath("Scene/Arena/Enemy")->set("brain", 1);
  ChaseRunner r;
  r.start(tree, project.string());
  CHECK(r.usingPolicy());
  for (int i = 0; i < 60; ++i) r.step(tree, 1.0f / 60.0f, {});
  CHECK(tree.findByPath("Scene/Arena/Enemy")->getVec2("position").x < 850.0f);  // it comes at you
}

#if DEVIBE_MODULE_STATETREE
// The "ステートツリー" brain: the enemy's child StateTree picks the move with ChaseTaskMove tasks.
//   Near (if distance < 200): straight at you; caught (high priority) -> Rest
//   Far: stands still
//   Rest (by transition only): stands 0.5 s, then back to the top
TEST_CASE(state_tree_brain_picks_the_move) {
  nodes::SceneTree tree = chaseTree({200.0f, 360.0f}, {600.0f, 360.0f});
  nodes::Node* enemy = tree.findByPath("Scene/Arena/Enemy");
  enemy->set("brain", 2);
  nodes::Node* brain = tree.create("StateTree", enemy, "Brain");
  nodes::Node* nearS = tree.create("State", brain, "Near");
  nearS->set("enter_if", std::string{"distance < 200"});
  tree.create("ChaseTaskMove", nearS, "Move")->set("mode", 0);
  nodes::Node* caught = tree.create("StateTransition", nearS, "Caught");
  caught->set("trigger", 4);
  caught->set("event", std::string{"caught"});
  caught->set("target_state", std::string{"Rest"});
  caught->set("priority", 1);
  nodes::Node* farS = tree.create("State", brain, "Far");
  tree.create("ChaseTaskMove", farS, "Move")->set("mode", 3);
  nodes::Node* toNear = tree.create("StateTransition", farS, "ToNear");
  toNear->set("when", std::string{"distance < 200"});
  toNear->set("target_state", std::string{"Near"});
  nodes::Node* rest = tree.create("State", brain, "Rest");
  rest->set("selection", 2);
  nodes::Node* stand = tree.create("ChaseTaskMove", rest, "Stand");
  stand->set("mode", 3);
  stand->set("duration", 0.5f);
  tree.create("StateTransition", rest, "Again")->set("target", 3);  // done is not needed: root reselects
  tree.findByPath("Scene/Arena/Enemy/Brain/Rest/Again")->set("trigger", 1);

  ChaseRunner r;
  r.start(tree, {});
  CHECK(r.usingStateTree() && r.stateTree().problems().empty());
  CHECK(r.stateTree().activePathText() == "Far");
  for (int i = 0; i < 30; ++i) r.step(tree, 1.0f / 60.0f, {});
  CHECK(r.moveMode() == MoveMode::Stop);
  CHECK(near(enemy->getVec2("position").x, 600.0f));  // far: it waits
  CHECK(brain->getString("active_state") == "Far");
  // walk toward it: it starts to chase, catches, rests
  bool chased = false, rested = false;
  for (int i = 0; i < 240 && !rested; ++i) {
    r.step(tree, 1.0f / 60.0f, {1.0f, 0.0f});
    chased = chased || r.moveMode() == MoveMode::Direct;
    rested = r.stateTree().activePathText() == "Rest";
  }
  CHECK(chased && rested);
  CHECK(tree.findByPath("Scene/Arena")->getInt("caught_count") >= 1);
  CHECK(r.moveMode() == MoveMode::Stop);
  r.stop();
  CHECK(!r.usingStateTree());
}

TEST_CASE(state_tree_brain_without_a_tree_chases_straight) {
  nodes::SceneTree tree = chaseTree({200.0f, 360.0f}, {600.0f, 360.0f});
  nodes::Node* enemy = tree.findByPath("Scene/Arena/Enemy");
  enemy->set("brain", 2);
  ChaseRunner r;
  r.start(tree, {});
  CHECK(!r.usingStateTree());
  for (int i = 0; i < 30; ++i) r.step(tree, 1.0f / 60.0f, {});
  CHECK(enemy->getVec2("position").x < 600.0f);
}
#endif
