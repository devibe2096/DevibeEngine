"""Writes the chase sample scenes into projects/starter/scenes, with a field layout from the engine
(the same walls the policy trained on).

    python make_scene.py            # chase.scene.json (straight chaser), chase_ai.scene.json (learned)
                                    # and chase_statetree.scene.json (a state tree picks the move)
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import chase_env

SCENES = chase_env.REPO / "projects" / "starter" / "scenes"


class Ids:
    def __init__(self, first: int) -> None:
        self.next = first

    def take(self) -> int:
        self.next += 1
        return self.next - 1


def node(ids: Ids, name: str, type_: str, props: dict | None = None, children: list | None = None) -> dict:
    n: dict = {"id": ids.take(), "name": name, "type": type_}
    if props:
        n["props"] = props
    if children:
        n["children"] = children
    return n


def move(ids: Ids, name: str, mode: int, speed_scale: float = 1.0, duration: float = 0.0) -> dict:
    """A ChaseTaskMove: 0 straight, 1 learned, 2 wander, 3 stop."""
    props: dict = {}
    if mode:
        props["mode"] = mode
    if speed_scale != 1.0:
        props["speed_scale"] = speed_scale
    if duration:
        props["duration"] = duration
    return node(ids, name, "ChaseTaskMove", props)


def go(ids: Ids, name: str, target: str, when: str = "", trigger: int = 0, event: str = "", priority: int = 0) -> dict:
    """A StateTransition to the state `target` (trigger 0 every tick, 1 done, 4 event; priority 1 = high)."""
    props: dict = {"target_state": target}
    if priority:
        props["priority"] = priority
    if when:
        props["when"] = when
    if trigger:
        props["trigger"] = trigger
    if event:
        props["event"] = event
    return node(ids, name, "StateTransition", props)


def enemy_brain(ids: Ids) -> dict:
    """The enemy's state tree (the same in docs/statetree.md):

    Brain
      Alive                      caught -> Rest (high priority: wins over the children's)
        Hunt   if has_los || distance < 300      -> Wander when lost for a while
          Learned  if distance < 260             -> Straight when distance > 320
          Straight                               -> Learned when distance < 260
        Wander (slower)                          -> Hunt when seen or near
      Rest   (by transition only) stands 1 s     -> Alive when done
    """
    learned = node(ids, "Learned", "State", {"enter_if": "distance < 260"},
                   [move(ids, "Move", 1), go(ids, "ToStraight", "Straight", "distance > 320")])
    straight = node(ids, "Straight", "State", None,
                    [move(ids, "Move", 0), go(ids, "ToLearned", "Learned", "distance < 260")])
    hunt = node(ids, "Hunt", "State", {"enter_if": "has_los || distance < 300"},
                [learned, straight, go(ids, "Lost", "Wander", "!has_los && distance > 420 && time > 1")])
    wander = node(ids, "Wander", "State", None,
                  [move(ids, "Move", 2, speed_scale=0.6), go(ids, "Found", "Hunt", "has_los || distance < 300")])
    alive = node(ids, "Alive", "State", {"description": "捕まえたら Rest へ（子のどれが動いていても効く）"},
                 [hunt, wander, go(ids, "Caught", "Rest", trigger=4, event="caught", priority=1)])
    rest = node(ids, "Rest", "State", {"selection": 2},
                [move(ids, "Stand", 3, duration=1.0), go(ids, "Again", "Alive", trigger=1)])
    return node(ids, "Brain", "StateTree",
                {"parameters": chr(10).join(["distance = 9999", "has_los = false", "player_speed = 0", "catches = 0"])}, [alive, rest])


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
    enemy = {"id": next_id + 1, "name": "Enemy", "type": "ChaseEnemy2D", "props": enemy_props}
    if brain == 2:
        enemy["children"] = [enemy_brain(Ids(next_id + 2))]
    children.append(enemy)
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
    for name, brain in (("chase.scene.json", 0), ("chase_ai.scene.json", 1), ("chase_statetree.scene.json", 2)):
        path = SCENES / name
        path.write_text(json.dumps(scene(a.field, brain), ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(f"書きました: {path}")


if __name__ == "__main__":
    main()
