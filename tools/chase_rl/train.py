"""Trains the chaser with PPO (Stable-Baselines3) and writes the policy JSON for the engine.

    .venv\\Scripts\\python train.py --steps 1500000

Runs on the CPU without a window. Writes runs/chase_ppo.zip (the SB3 model, not in git) and
projects/starter/data/chase_policy.json (what ChaseEnemy2D with "学習した AI" reads).
"""

from __future__ import annotations

import argparse
import time
from pathlib import Path

import torch
from stable_baselines3 import PPO
from stable_baselines3.common.callbacks import BaseCallback
from stable_baselines3.common.vec_env import DummyVecEnv

import chase_env
from export_policy import export

HERE = Path(__file__).resolve().parent


class Progress(BaseCallback):
    """Prints the catch rate of the finished rounds now and then (a plain log line, no TensorBoard)."""

    def __init__(self, every: int):
        super().__init__()
        self.every = every
        self.next = every
        self.caught = 0
        self.rounds = 0
        self.start = time.time()

    def _on_step(self) -> bool:
        for done, info in zip(self.locals["dones"], self.locals["infos"]):
            if done:
                self.rounds += 1
                self.caught += int(info.get("caught", False))
        if self.num_timesteps >= self.next:
            rate = self.caught / self.rounds if self.rounds else 0.0
            print(f"[train] {self.num_timesteps:>9} 手  捕まえた {rate * 100:5.1f}%（{self.rounds} 回）"
                  f"  {time.time() - self.start:6.0f} 秒", flush=True)
            self.next += self.every
            self.caught = self.rounds = 0
        return True


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--steps", type=int, default=1_500_000)
    ap.add_argument("--envs", type=int, default=16)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--out", type=Path, default=HERE.parents[1] / "projects" / "starter" / "data" / "chase_policy.json")
    a = ap.parse_args()

    torch.set_num_threads(4)
    venv = DummyVecEnv([lambda i=i: chase_env.ChaseEnv(seed=a.seed * 100 + i) for i in range(a.envs)])
    model = PPO(
        "MlpPolicy", venv, seed=a.seed, device="cpu", verbose=0,
        n_steps=512, batch_size=1024, n_epochs=8, learning_rate=3e-4,
        gamma=0.99, gae_lambda=0.95, clip_range=0.2, ent_coef=0.0,
        policy_kwargs={"net_arch": {"pi": [64, 64], "vf": [64, 64]}, "activation_fn": torch.nn.Tanh},
    )
    print(f"[train] 始めます: {a.steps} 手、環境 {a.envs} 個、DLL {chase_env.find_dll()}", flush=True)
    model.learn(total_timesteps=a.steps, callback=Progress(every=100_000))
    runs = HERE / "runs"
    runs.mkdir(exist_ok=True)
    model_path = runs / "chase_ppo.zip"
    model.save(str(model_path))
    print(f"[train] 保存しました: {model_path}", flush=True)
    export(model_path, a.out)


if __name__ == "__main__":
    main()
