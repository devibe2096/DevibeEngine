"""The chase game as a Gymnasium env, stepping the engine's own C++ simulation.

The rules live only in engine/modules/chase (chase_sim.cpp / chase_obs.cpp). They are built into
devibe_chase_sim.dll (`scripts\\dev.ps1 dev`), and this file loads that DLL with ctypes. So the
policy is trained on exactly the steps the engine plays with.

The agent is the chaser. The runner is the hand-written RunnerBot (flees, steers around walls).
"""

from __future__ import annotations

import ctypes
import os
from pathlib import Path

import gymnasium as gym
import numpy as np

REPO = Path(__file__).resolve().parents[2]

# Defaults of the nodes (ChasePlayer2D.speed / ChaseEnemy2D.speed).
RUNNER_SPEED = 220.0
CHASER_SPEED = 210.0


def find_dll() -> Path:
    """The DLL from DEVIBE_CHASE_DLL, or the AI build (build/dev), Release first."""
    env = os.environ.get("DEVIBE_CHASE_DLL")
    if env:
        return Path(env)
    for cfg in ("Release", "Debug"):
        p = REPO / "build" / "dev" / "bin" / cfg / "devibe_chase_sim.dll"
        if p.exists():
            return p
    raise FileNotFoundError(
        "devibe_chase_sim.dll がありません。先に scripts\\dev.ps1 dev でビルドしてください"
    )


_lib = None


def lib() -> ctypes.CDLL:
    global _lib
    if _lib is None:
        _lib = ctypes.CDLL(str(find_dll()))
        f = ctypes.c_float
        fp = ctypes.POINTER(ctypes.c_float)
        ip = ctypes.POINTER(ctypes.c_int)
        _lib.dc_obs_size.restype = ctypes.c_int
        _lib.dc_obs_version.restype = ctypes.c_int
        _lib.dc_field_count.restype = ctypes.c_int
        _lib.dc_env_new.restype = ctypes.c_void_p
        _lib.dc_env_new.argtypes = [ctypes.c_uint32]
        _lib.dc_env_free.argtypes = [ctypes.c_void_p]
        _lib.dc_env_configure.argtypes = [ctypes.c_void_p, f, f, f, ctypes.c_int, f]
        _lib.dc_env_reset.argtypes = [ctypes.c_void_p, fp]
        _lib.dc_env_step.restype = ctypes.c_int
        _lib.dc_env_step.argtypes = [ctypes.c_void_p, fp, fp, fp, ip, ip, fp]
        _lib.dc_env_positions.argtypes = [ctypes.c_void_p, fp]
        _lib.dc_field_wall_count.restype = ctypes.c_int
        _lib.dc_field_wall_count.argtypes = [ctypes.c_int]
        _lib.dc_field_wall.argtypes = [ctypes.c_int, ctypes.c_int, fp]
    return _lib


def obs_size() -> int:
    return lib().dc_obs_size()


def obs_version() -> int:
    return lib().dc_obs_version()


def field_walls(field: int) -> list[tuple[float, float, float, float]]:
    """(min x, min y, max x, max y) of each wall of a preset field."""
    out = []
    buf = (ctypes.c_float * 4)()
    for i in range(lib().dc_field_wall_count(field)):
        lib().dc_field_wall(field, i, buf)
        out.append(tuple(float(v) for v in buf))
    return out


def _ptr(a: np.ndarray):
    return a.ctypes.data_as(ctypes.POINTER(ctypes.c_float))


class ChaseEnv(gym.Env):
    """One round per episode. Every reset draws a new field, start places, speed ratio and runner skill
    (from the given ranges), so the policy does not learn one fixed situation."""

    metadata = {"render_modes": []}

    def __init__(
        self,
        seed: int = 1,
        speed_ratio: tuple[float, float] = (0.8, 1.05),
        runner_skill: tuple[float, float] = (0.5, 1.0),
        field: int = -1,
        max_seconds: float = 20.0,
    ):
        super().__init__()
        n = obs_size()
        self.observation_space = gym.spaces.Box(-1.0, 1.0, shape=(n,), dtype=np.float32)
        self.action_space = gym.spaces.Box(-1.0, 1.0, shape=(2,), dtype=np.float32)
        self._env = lib().dc_env_new(seed & 0xFFFFFFFF or 1)
        self._rng = np.random.default_rng(seed)
        self.speed_ratio = speed_ratio
        self.runner_skill = runner_skill
        self.field = field
        self.max_seconds = max_seconds
        self._obs = np.zeros(n, dtype=np.float32)
        self._act = np.zeros(2, dtype=np.float32)
        self._reward = np.zeros(1, dtype=np.float32)
        self._info = np.zeros(4, dtype=np.float32)
        self._term = ctypes.c_int(0)
        self._trunc = ctypes.c_int(0)

    def reset(self, *, seed=None, options=None):
        super().reset(seed=seed)
        if seed is not None:
            self._rng = np.random.default_rng(seed)
        ratio = float(self._rng.uniform(*self.speed_ratio))
        skill = float(self._rng.uniform(*self.runner_skill))
        lib().dc_env_configure(self._env, RUNNER_SPEED, RUNNER_SPEED * ratio, skill, self.field, self.max_seconds)
        lib().dc_env_reset(self._env, _ptr(self._obs))
        return self._obs.copy(), {"speed_ratio": ratio, "runner_skill": skill}

    def step(self, action):
        self._act[:] = np.asarray(action, dtype=np.float32).reshape(2)
        lib().dc_env_step(
            self._env, _ptr(self._act), _ptr(self._obs), _ptr(self._reward),
            ctypes.byref(self._term), ctypes.byref(self._trunc), _ptr(self._info),
        )
        info = {
            "distance": float(self._info[0]),
            "caught": bool(self._info[1] > 0.5),
            "seconds": float(self._info[2]),
            "line_of_sight": bool(self._info[3] > 0.5),
        }
        return self._obs.copy(), float(self._reward[0]), bool(self._term.value), bool(self._trunc.value), info

    def close(self):
        if self._env:
            lib().dc_env_free(self._env)
            self._env = None

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass
