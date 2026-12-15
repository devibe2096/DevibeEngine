#pragma once
// A plain C door into the chase simulation, built as a DLL (devibe_chase_sim) for training:
// tools/chase_rl/chase_env.py loads it with ctypes, so Python steps the very same C++ code the
// engine plays with (no second copy of the rules to keep in sync).
//
// One "env" = one round: the hand-written runner (RunnerBot) flees, the caller is the chaser.
// dc_env_step takes the chaser's action (2 numbers in [-1, 1]) and runs kDecisionEvery physics steps.

#include <cstdint>

#if defined(_WIN32)
#define DC_API extern "C" __declspec(dllexport)
#else
#define DC_API extern "C" __attribute__((visibility("default")))
#endif

DC_API int dc_obs_size();
DC_API int dc_obs_version();
DC_API int dc_field_count();

DC_API void* dc_env_new(std::uint32_t seed);
DC_API void dc_env_free(void* env);
// Settings for the next resets. field < 0: a random preset field each round.
DC_API void dc_env_configure(void* env, float runnerSpeed, float chaserSpeed, float runnerSkill, int field, float maxSeconds);
DC_API void dc_env_reset(void* env, float* obsOut);
// Returns 1 when the round ended (caught or out of time). info (optional, 4 numbers): distance,
// caught (0/1), seconds, line of sight (0/1).
DC_API int dc_env_step(void* env, const float* action, float* obsOut, float* reward, int* terminated, int* truncated,
                       float* info);
// Positions for drawing / debugging: runner x, y, chaser x, y.
DC_API void dc_env_positions(void* env, float* out4);
// The walls of a preset field (for writing a scene with the same layout): min x, min y, max x, max y.
DC_API int dc_field_wall_count(int field);
DC_API void dc_field_wall(int field, int index, float* out4);
