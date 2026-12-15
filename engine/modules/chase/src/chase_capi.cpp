#include "devibe/chase/chase_capi.h"

#include <algorithm>

#include "devibe/chase/chase_obs.h"
#include "devibe/chase/chase_sim.h"

using namespace devibe::chase;

namespace {

// Rewards (per decision): getting closer, a small cost for time, a big prize for the catch.
constexpr float kProgressReward = 2.0f;  // for closing kDistNorm pixels
constexpr float kTimeCost = 0.002f;
constexpr float kCatchReward = 5.0f;

struct Env {
  ChaseState state;
  RunnerBot bot;
  std::uint32_t seed = 1;
  float runnerSpeed = 220.0f, chaserSpeed = 210.0f, runnerSkill = 1.0f, maxSeconds = 20.0f;
  int field = -1;
};

std::uint32_t nextSeed(std::uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}

void writeObs(const Env& e, float* out) {
  if (!out) return;
  const Observation o = buildObservation(e.state);
  std::copy(o.begin(), o.end(), out);
}

}  // namespace

DC_API int dc_obs_size() { return kObsSize; }
DC_API int dc_obs_version() { return kObsVersion; }
DC_API int dc_field_count() { return presetFieldCount(); }

DC_API void* dc_env_new(std::uint32_t seed) {
  auto* e = new Env;
  e->seed = seed ? seed : 1;
  e->bot.reseed(nextSeed(e->seed));
  return e;
}

DC_API void dc_env_free(void* env) { delete static_cast<Env*>(env); }

DC_API void dc_env_configure(void* env, float runnerSpeed, float chaserSpeed, float runnerSkill, int field, float maxSeconds) {
  auto* e = static_cast<Env*>(env);
  e->runnerSpeed = runnerSpeed;
  e->chaserSpeed = chaserSpeed;
  e->runnerSkill = runnerSkill;
  e->field = field;
  e->maxSeconds = maxSeconds;
}

DC_API void dc_env_reset(void* env, float* obsOut) {
  auto* e = static_cast<Env*>(env);
  const int field = e->field >= 0 ? e->field : static_cast<int>(nextSeed(e->seed) % static_cast<std::uint32_t>(presetFieldCount()));
  e->state = ChaseState{};
  e->state.field = presetField(field);
  e->state.runner.maxSpeed = e->runnerSpeed;
  e->state.chaser.maxSpeed = e->chaserSpeed;
  randomStart(e->state, e->seed, 350.0f);
  e->bot.reseed(nextSeed(e->seed));
  writeObs(*e, obsOut);
}

DC_API int dc_env_step(void* env, const float* action, float* obsOut, float* reward, int* terminated, int* truncated,
                       float* info) {
  auto* e = static_cast<Env*>(env);
  ChaseState& s = e->state;
  const glm::vec2 a{std::clamp(action[0], -1.0f, 1.0f), std::clamp(action[1], -1.0f, 1.0f)};
  const float before = glm::length(s.runner.pos - s.chaser.pos);
  for (int i = 0; i < kDecisionEvery && !s.caught; ++i) {
    const glm::vec2 runnerDir = e->bot.decide(s.runner, s.chaser, s.field, e->runnerSkill, kPhysicsDt);
    stepPhysics(s, runnerDir, a);
  }
  s.prevAction = a;
  const float after = glm::length(s.runner.pos - s.chaser.pos);
  float r = kProgressReward * (before - after) / kDistNorm - kTimeCost;
  if (s.caught) r += kCatchReward;
  const bool term = s.caught;
  const bool trunc = !term && s.time >= e->maxSeconds;
  if (reward) *reward = r;
  if (terminated) *terminated = term ? 1 : 0;
  if (truncated) *truncated = trunc ? 1 : 0;
  if (info) {
    info[0] = after;
    info[1] = s.caught ? 1.0f : 0.0f;
    info[2] = s.time;
    info[3] = lineOfSight(s.field, s.chaser.pos, s.runner.pos) ? 1.0f : 0.0f;
  }
  writeObs(*e, obsOut);
  return term || trunc ? 1 : 0;
}

DC_API void dc_env_positions(void* env, float* out4) {
  const auto* e = static_cast<const Env*>(env);
  out4[0] = e->state.runner.pos.x;
  out4[1] = e->state.runner.pos.y;
  out4[2] = e->state.chaser.pos.x;
  out4[3] = e->state.chaser.pos.y;
}

DC_API int dc_field_wall_count(int field) { return static_cast<int>(presetField(field).walls.size()); }

DC_API void dc_field_wall(int field, int index, float* out4) {
  const Field f = presetField(field);
  if (index < 0 || index >= static_cast<int>(f.walls.size())) return;
  const Wall& w = f.walls[static_cast<std::size_t>(index)];
  out4[0] = w.min.x;
  out4[1] = w.min.y;
  out4[2] = w.max.x;
  out4[3] = w.max.y;
}
