"""Writes the chase sample scenes into projects/starter/scenes, with a field layout from the engine
(the same walls the policy trained on).

    python make_scene.py            # chase.scene.json (straight chaser) and chase_ai.scene.json (learned)
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import chase_env

SCENES = chase_env.REPO / "projects" / "starter" / "scenes"


def scene(field: int, brain: int, player_control: int = 0) -> dict:
    children = []
    next_id = 3
    for i, (x0, y0, x1, y1) in enumerate(chase_env.field_walls(field)):
        children.append({"id": next_id, "name": f"Wall{i + 1}", "type": "ChaseWall2D",
                         "props": {"position": [(x0 + x1) / 2, (y0 + y1) / 2], "size": [x1 - x0, y1 - y0]}})
        next_id += 1
    player_props = {"position": [160.0, 360.0]}
    if player_control:
        player_props["control"] = player_control
    children.append({"id": next_id, "name": "Player", "type": "ChasePlayer2D", "props": player_props})
    enemy_props = {"position": [1120.0, 360.0]}
    if brain:
        enemy_props["brain"] = brain
    children.append({"id": next_id + 1, "name": "Enemy", "type": "ChaseEnemy2D", "props": enemy_props})
    arena = {"id": 2, "name": "Arena", "type": "ChaseArena2D", "children": children}
    return {
        "format": "devibe-scene",
        "version": 1,
        "nodes": {"format": "devibe-nodes", "version": 1,
                  "root": {"id": 1, "name": "Scene", "type": "Node2D", "children": [arena]}},
        "objects": [],
        "settings": {
            "camera": {"distance": 11.0, "followSharpness": 8.0, "fov": 40.0, "orthoHeight": 12.0,
                       "orthographic": False, "pitch": 50.0, "yaw": 45.0},
            "editor": {"gridSize": 0.5, "gridSnap": True},
            "player": {"runMultiplier": 1.8, "speed": 5.0},
        },
    }


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--field", type=int, default=0)
    a = ap.parse_args()
    SCENES.mkdir(parents=True, exist_ok=True)
    for name, brain in (("chase.scene.json", 0), ("chase_ai.scene.json", 1)):
        path = SCENES / name
        path.write_text(json.dumps(scene(a.field, brain), ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(f"書きました: {path}")


if __name__ == "__main__":
    main()
