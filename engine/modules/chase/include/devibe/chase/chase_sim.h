#pragma once
// Module "chase": a tag game (one runner, one chaser) on a flat 2D field with box walls.
//
// This file is the one and only simulation. The editor's play mode (ChaseRunner) and the training
// in tools/chase_rl (through the C API in chase_capi.h, loaded by Python with ctypes) both step
// exactly this code, so a policy learned in Python moves the same way in the engine.
//
// Units are canvas pixels, y down (like Node2D). Time is a fixed step (kPhysicsDt); the chaser
// decides a new action every kDecisionEvery steps (the policy runs at 30 Hz, physics at 60 Hz).

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace devibe::chase {

inline constexpr float kPhysicsDt = 1.0f / 60.0f;
inline constexpr int kDecisionEvery = 2;

struct Wall {
  glm::vec2 min{0.0f}, max{0.0f};  // an axis-aligned box
};

struct Agent {
  glm::vec2 pos{0.0f}, vel{0.0f};
  float radius = 16.0f;
  float maxSpeed = 200.0f;  // px / s
  float accel = 1600.0f;    // px / s^2: how fast the velocity turns toward the wanted one
};

struct Field {
  glm::vec2 size{1280.0f, 720.0f};  // the outer border is a wall too
  std::vector<Wall> walls;
};

// Moves an agent one step toward `dir` * maxSpeed (dir is clamped to length 1), then pushes it out
// of walls and the border (the velocity into a wall is removed, so it slides along it).
void stepAgent(Agent& a, glm::vec2 dir, const Field& field, float dt);

// Distance from `from` along the unit vector `dir` to the first wall or border, or `maxLen`.
float castRay(const Field& field, glm::vec2 from, glm::vec2 dir, float maxLen);
// True when no wall is between the two points (agents never block the view).
bool lineOfSight(const Field& field, glm::vec2 a, glm::vec2 b);
// True when the point is inside a wall (grown by `margin`) or closer than `margin` to the border.
bool blocked(const Field& field, glm::vec2 p, float margin);

// The hand-written runner used as the training opponent and as "逃げる AI" in play: runs away from
// the chaser, steers around walls by looking ahead, and sometimes changes its mind (so the chaser
// cannot learn one fixed path). `skill` 0..1: 0 = wanders, 1 = always flees well.
class RunnerBot {
 public:
  explicit RunnerBot(std::uint32_t seed = 1) : rng_(seed ? seed : 1) {}
  void reseed(std::uint32_t seed) { rng_ = seed ? seed : 1; }
  glm::vec2 decide(const Agent& self, const Agent& chaser, const Field& field, float skill, float dt);

 private:
  float random01();
  std::uint32_t rng_;
  glm::vec2 wander_{1.0f, 0.0f};
  float wanderTime_ = 0.0f;
};

// One round of the game: the field, the runner (player) and the chaser (enemy).
struct ChaseState {
  Field field;
  Agent runner, chaser;
  glm::vec2 prevAction{0.0f};  // the chaser's last action (part of its observation)
  float time = 0.0f;
  bool caught = false;
};

// Puts both agents at free random places at least `minDistance` apart (deterministic for a seed).
void randomStart(ChaseState& s, std::uint32_t& seed, float minDistance);
// One physics step. Sets `caught` when the circles touch.
void stepPhysics(ChaseState& s, glm::vec2 runnerDir, glm::vec2 chaserAction);

// A few fixed fields to train and play on (index wraps). 0 = open field with four pillars.
Field presetField(int index);
int presetFieldCount();

// The chaser that just runs straight at the runner (the prototype enemy, and the fallback when no
// learned policy can be loaded).
glm::vec2 directChase(const ChaseState& s);

}  // namespace devibe::chase
