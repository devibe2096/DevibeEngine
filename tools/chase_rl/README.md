# 追いかけっこの敵を強化学習で作る（chase_rl）

Devibe Engine のモジュール `chase` の敵（ChaseEnemy2D の「学習した AI」）を、PPO（Stable-Baselines3）で学習する道具。
考え方は Godot 版（Nina の `rl-ai`）と同じ: **学習は Python、ゲームの中では学習結果を JSON にして C++ だけで計算する**。
ゲームを動かすときに Python も ONNX も要らない。

## しくみ

```
engine/modules/chase/src/chase_sim.cpp   ルール（動き・壁・レイ・見通し・逃げる AI）── ただ1つの本物
engine/modules/chase/src/chase_obs.cpp   敵が見るもの（26 個の数。Godot 版 rl_chase_obs.gd と同じ並び）
        │
        ├─ devibe_mod_chase（エディターのプレイ）  ChaseRunner が 60 Hz で同じ手順を進める
        └─ devibe_chase_sim.dll（学習）            chase_env.py が ctypes で読み込む
                                                   → Python 側にルールの写しがないので、ずれない

train.py → runs/chase_ppo.zip → export_policy.py → projects/starter/data/chase_policy.json
                                                       ↓
                                       engine/modules/chase/src/mlp_policy.cpp が読んで計算する
```

- 敵は 30 Hz で考え（2 手ごと）、動きは 60 Hz。学習とプレイで同じ。
- JSON の形は Godot 版と同じ（`layers` の `w` は 出力×入力 の行優先、隠れ層は tanh、最後は線形のあと [-1, 1] に切る）。
- JSON には Python 側の答え（`test_cases`）も入れてある。C++ のテスト `chase` が同じ答えになるか確かめる（差 1e-4 未満）。

## 使い方（すべてウィンドウなし）

```powershell
# 1. DLL を作る（build\dev。R のエディターの build\default には触らない）
powershell -File scripts\dev.ps1 dev

# 2. 環境を作る（はじめの 1 回。tools\chase_rl\.venv に入る。git には入れない）
cd tools\chase_rl
py -3.12 -m venv .venv
.venv\Scripts\python -m pip install torch --index-url https://download.pytorch.org/whl/cpu
.venv\Scripts\python -m pip install -r requirements.txt

# 3. 学習（250 万手で 5 分ほど）。終わると JSON まで書き出す
$env:PYTHONIOENCODING = "utf-8"
.venv\Scripts\python train.py --steps 2500000

# 4. どれくらい捕まえるか（まっすぐ追う敵と同じ条件で比べる）
.venv\Scripts\python evaluate.py --policy ..\..\projects\starter\data\chase_policy.json

# 5. サンプルシーンを作り直す（場の形を変えたとき）
.venv\Scripts\python make_scene.py --field 0
```

学習中は DLL が使用中になるので、`dev.ps1 dev` のビルドは学習が終わってから。

## エディターで遊ぶ

- `projects/starter/scenes/chase.scene.json` … まっすぐ追う敵（プロトタイプ）
- `projects/starter/scenes/chase_ai.scene.json` … 学習した敵
- `projects/starter/scenes/chase_statetree.scene.json` … ステートツリーで動く敵（見えたら追う・近ければ学習した AI・見失ったらうろつく・捕まえたら 1 秒休む。[docs/statetree.md](../../docs/statetree.md)）
- WASD・矢印・左スティックで逃げる。捕まるとはじめの場所に戻り、場（Arena）の「捕まった回数」が 1 増える
- プレイヤーの「動かし方」を「逃げる AI」にすると、手で動かさずに眺められる

## 学習の中身

| 項目 | 値 |
|---|---|
| 相手（逃げる側） | 手書きの逃げる AI（RunnerBot）。うまさ 0.5〜1.0 を毎回くじで決める |
| 速さ | 逃げる側 220 px/秒、敵はその 0.8〜1.05 倍を毎回くじで決める |
| 場 | 4 種類（柱 4 本・十字・部屋・何もなし）を毎回くじで決める。はじめの距離は 350 px 以上 |
| 1 回の長さ | 20 秒（捕まえたら終わり） |
| ほうび | 近づいた分（600 px で +2）、時間ごとに −0.002、捕まえたら +5 |
| ネット | 26 → 64 → 64 → 2（tanh）。PPO、環境 16 個 |

観測の並び・意味を変えたら必ず学習し直す（`chase_obs.h` の `kObsVersion` も上げる）。

## いまの強さ（2026-12-16、250 万手、各 100 回、同じ条件で比べた）

| 条件（速さ比＝敵 ÷ 逃げる側） | まっすぐ追う | 学習した AI |
|---|---|---|
| 速さ比 1.00・うまさ 1.0・場を混ぜる | 87%・12.0 秒 | 95%・7.4 秒 |
| 速さ比 0.95（ノードの既定値）・うまさ 1.0 | 38%・10.6 秒 | 97%・8.4 秒 |
| 速さ比 1.00・うまさ 0.6 | 91%・8.2 秒 | 99%・6.7 秒 |
| 速さ比 1.00・柱 4 本の場だけ | 88%・12.5 秒 | 100%・8.9 秒 |

（捕まえた割合・捕まえるまでの平均時間。`evaluate.py` の出力）
人が逃げるとかなり強いはずなので、次の「腕に合わせて強さを変える部品」で下げられるようにする。

## このあと（予定）

プレイヤーの腕に合わせて強さを変える部品。学習で敵の速さを 0.8〜1.05 倍に散らしてあり、観測は「自分の最高速」で割ってあるので、
同じポリシーのまま速さ（と考える間隔・迷い）を変えて強さを調整できる。
