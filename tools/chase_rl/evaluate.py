"""How good is a chaser? Plays rounds and reports how often it catches the runner and how fast.

    python evaluate.py                         # only the straight chaser (the prototype enemy)
    python evaluate.py --policy ../../projects/starter/data/chase_policy.json

The learned policy is run from the exported JSON (the same numbers the engine uses), next to the
straight chaser on the same rounds (same seeds), so the two can be compared fairly.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np

import chase_env
from export_policy import numpy_forward


def straight(obs: np.ndarray) -> np.ndarray:
    return obs[0:2].copy()  # obs 0-1 = the direction to the runner


def play(policy, rounds: int, seed: int, ratio: float, skill: float, field: int) -> dict:
    env = chase_env.ChaseEnv(seed=seed, speed_ratio=(ratio, ratio), runner_skill=(skill, skill), field=field)
    caught, times = 0, []
    for r in range(rounds):
        obs, _ = env.reset(seed=seed * 1000 + r)
        while True:
            obs, _, term, trunc, info = env.step(policy(obs))
            if term or trunc:
                if info["caught"]:
                    caught += 1
                    times.append(info["seconds"])
                break
    env.close()
    return {"rate": caught / rounds, "time": float(np.mean(times)) if times else float("nan")}


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--policy", type=Path)
    ap.add_argument("--rounds", type=int, default=100)
    ap.add_argument("--seed", type=int, default=4242)
    a = ap.parse_args()
    brains = {"まっすぐ追う": straight}
    if a.policy:
        layers = json.loads(a.policy.read_text(encoding="utf-8"))["layers"]
        brains["学習した AI"] = lambda obs: numpy_forward(layers, obs)
    print(f"{'条件':<26}" + "".join(f"{n:>22}" for n in brains))
    for ratio, skill, field in [(1.0, 1.0, -1), (0.95, 1.0, -1), (1.0, 0.6, -1), (1.0, 1.0, 0), (1.1, 1.0, -1)]:
        name = f"速さ比 {ratio:.2f} うまさ {skill:.1f} 場 {'混ぜる' if field < 0 else field}"
        cells = []
        for brain in brains.values():
            res = play(brain, a.rounds, a.seed, ratio, skill, field)
            cells.append(f"{res['rate'] * 100:5.0f}% / {res['time']:5.1f}秒")
        print(f"{name:<26}" + "".join(f"{c:>22}" for c in cells))


if __name__ == "__main__":
    main()
