"""Writes a trained SB3 PPO model as the JSON the engine reads (devibe/chase/mlp_policy.h).

    python export_policy.py runs/chase_ppo.zip ../../projects/starter/data/chase_policy.json

The JSON holds the layers (row-major weights, out x in) and test cases: observations from real
rounds with SB3's own deterministic answers. The engine's test checks that its C++ forward pass
gives the same numbers, so a mistake in the export or in the C++ shows up at once.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
import torch
from stable_baselines3 import PPO

import chase_env


def layers_of(model: PPO) -> list[dict]:
    pol = model.policy
    mods = list(pol.mlp_extractor.policy_net) + [pol.action_net]
    layers = []
    for i, m in enumerate(mods):
        if isinstance(m, torch.nn.Linear):
            w = m.weight.detach().cpu().numpy().astype(np.float32)  # (out, in)
            b = m.bias.detach().cpu().numpy().astype(np.float32)
            layers.append({"in": int(w.shape[1]), "out": int(w.shape[0]), "act": "linear",
                           "w": w.reshape(-1).tolist(), "b": b.tolist()})
        elif isinstance(m, torch.nn.Tanh):
            layers[-1]["act"] = "tanh"
        else:
            raise ValueError(f"想定していない層です: {m} ({i})")
    return layers


def numpy_forward(layers: list[dict], obs: np.ndarray) -> np.ndarray:
    x = obs.astype(np.float32)
    for l in layers:
        w = np.asarray(l["w"], dtype=np.float32).reshape(l["out"], l["in"])
        x = w @ x + np.asarray(l["b"], dtype=np.float32)
        if l["act"] == "tanh":
            x = np.tanh(x)
    return np.clip(x, -1.0, 1.0)


def test_cases(model: PPO, count: int, seed: int) -> list[dict]:
    env = chase_env.ChaseEnv(seed=seed)
    obs, _ = env.reset()
    cases = []
    step = 0
    while len(cases) < count:
        action, _ = model.predict(obs, deterministic=True)
        if step % 7 == 0:  # spread over the round, not only the start
            cases.append({"obs": [float(v) for v in obs], "action": [float(v) for v in action]})
        obs, _, term, trunc, _ = env.step(action)
        step += 1
        if term or trunc:
            obs, _ = env.reset()
    env.close()
    return cases


def export(model_path: Path, out_path: Path, cases: int = 24, seed: int = 777) -> dict:
    model = PPO.load(str(model_path), device="cpu")
    layers = layers_of(model)
    data = {
        "format": "devibe-chase-policy",
        "obs_size": chase_env.obs_size(),
        "action_size": 2,
        "obs_version": chase_env.obs_version(),
        "source": model_path.name,
        "layers": layers,
        "test_cases": test_cases(model, cases, seed),
    }
    worst = max(float(np.max(np.abs(numpy_forward(layers, np.asarray(c["obs"])) - np.asarray(c["action"]))))
                for c in data["test_cases"])
    if worst > 1e-4:
        raise RuntimeError(f"書き出した重みの計算が SB3 と合いません（最大の差 {worst}）")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(data, separators=(",", ":")), encoding="utf-8")
    print(f"書き出しました: {out_path}（層 {len(layers)}、検算 {len(data['test_cases'])} 件、numpy との差 {worst:.2e}）")
    return data


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("model")
    ap.add_argument("out")
    ap.add_argument("--cases", type=int, default=24)
    a = ap.parse_args()
    export(Path(a.model), Path(a.out), a.cases)


if __name__ == "__main__":
    main()
