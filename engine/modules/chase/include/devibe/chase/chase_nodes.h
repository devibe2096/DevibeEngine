#pragma once
// Module "chase": the tag game as nodes, so a chase is built in the editor like any 2D scene.
//
//   ChaseArena2D   the field (size). Its direct children below are the game; place it at 0, 0.
//   ChaseWall2D    a box wall (size, centered on its position; rotation is not used)
//   ChasePlayer2D  the runner: moved with move_* (WASD, arrows, stick), or by the fleeing bot
//   ChaseEnemy2D   the chaser: "まっすぐ追う" (straight at you) or "学習した AI" (a policy JSON
//                  trained by tools/chase_rl; when it cannot be read it falls back to straight),
//                  or "ステートツリー": a StateTree (statetree module) picks the move with
//                  ChaseTaskMove tasks, fed with the parameters distance / has_los / player_speed
//                  and the event "caught"
//   ChaseTaskMove  a state tree task: how the enemy moves while its state is active
//
// In play the editor calls ChaseRunner::step every frame. It runs chase_sim.h on a fixed 60 Hz
// clock (the same steps as training) and writes the positions back to the nodes. Leaving play puts
// the scene back. Turn this module off with -DDEVIBE_MODULE_CHASE=OFF.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/chase/chase_sim.h"
#include "devibe/chase/mlp_policy.h"
#include "devibe/nodes/node.h"
#if DEVIBE_MODULE_STATETREE
#include "devibe/statetree/state_tree.h"
#endif

namespace devibe::chase {

void registerModule();  // safe to call more than once

enum class EnemyBrain : int { Direct = 0, Learned = 1, StateTree = 2 };
// What a ChaseTaskMove makes the enemy do.
enum class MoveMode : int { Direct = 0, Learned = 1, Wander = 2, Stop = 3 };
enum class PlayerControl : int { Keys = 0, Bot = 1 };

class ChaseRunner {
 public:
  // Finds the first ChaseArena2D and its player, enemy and walls. projectDir: where policy paths start.
  void start(nodes::SceneTree& tree, const std::string& projectDir);
  // playerAxis: the move input, x right, y down, length <= 1. Returns texts like "caught 1".
  std::vector<std::string> step(nodes::SceneTree& tree, float dt, glm::vec2 playerAxis);
  void stop();
  bool active() const { return active_; }
  bool usingPolicy() const { return usePolicy_; }
  bool usingStateTree() const { return useTree_; }
  // The enemy's move this decision (for tests and the panel).
  MoveMode moveMode() const { return mode_; }
#if DEVIBE_MODULE_STATETREE
  const statetree::StateTreeRunner& stateTree() const { return tree_; }
#endif
  const ChaseState& state() const { return state_; }

 private:
  void resetRound();
  glm::vec2 decideEnemy();
  glm::vec2 wander();
  void tickTree(nodes::SceneTree& tree);
  std::map<std::string, float> treeParams() const;  // distance, has_los, player_speed, catches

  bool active_ = false;
  nodes::NodeId arena_ = nodes::kNoNode, player_ = nodes::kNoNode, enemy_ = nodes::kNoNode;
  ChaseState state_;
  RunnerBot bot_;
  MlpPolicy policy_;
  bool usePolicy_ = false;
  bool policyLoaded_ = false;
  bool useTree_ = false;
  MoveMode mode_ = MoveMode::Direct;
  float speedScale_ = 1.0f;
  glm::vec2 wanderDir_{1.0f, 0.0f};
  float wanderLeft_ = 0.0f;
  std::uint32_t rng_ = 777;
  bool caughtEvent_ = false;
#if DEVIBE_MODULE_STATETREE
  statetree::StateTreeRunner tree_;
#endif
  PlayerControl control_ = PlayerControl::Keys;
  float botSkill_ = 1.0f;
  float clock_ = 0.0f;  // time not yet stepped
  int tick_ = 0;        // physics steps in this round
  glm::vec2 action_{0.0f};
  glm::vec2 playerStart_{0.0f}, enemyStart_{0.0f};
  int catches_ = 0;
};

}  // namespace devibe::chase
