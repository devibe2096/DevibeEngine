# 進化の池（モジュール evolution）

生き物の体と動きが世代ごとに進化していく様子を見る、育成シム向けの小さな部品。
同じ仕組みの Godot 版が `C:\_github\godot\EvoPond` にある（Diversion で管理。リポジトリ名 EvoPond）。

池を泳ぐ 24 ひきがえさを取り合い、よく食べた上位 6 ひきが親になって、遺伝子をまぜて少し変えた子を生む。
これをくり返すと、体の形・ひれ・泳ぎ方が世代ごとに変わっていく。

## 動かし方

1. エディターで `scenes/evolution.scene.json` を開く（下の「コンテンツ」でダブルクリック）
2. Tab でプレイ。Esc か Tab で編集に戻る（進化は最初に戻る）

| 操作 | すること |
|---|---|
| ×1 ×2 ×4 ×8 | 泳ぐ速さ |
| 一時停止 | 止める・つづける |
| 10 世代すすめる | 泳ぐところを見せずにまとめて計算する。回る印・段階・経過時間が出て、「やめる」で止められる |
| 環境 | 押すたびに ひろい池 → まばらな池 → 藻のかたまり。有利な体と動きが変わる |
| 個体をクリック | 遺伝子・親・体力を見る。「お気に入りにする」と必ず親になり、次の世代にも残る |
| 進化のしかたの − ＋ | 変異の起きやすさ・大きさ（次の世代から効く） |
| 最初から | 新しいでたらめな第 1 世代からやり直す（種が 1 増える） |

プレイ中はエンジン既定のゲーム UI を隠している（F3 で出せる）。

## 画面の見方

- **池**: 白っぽい個体は体力を使い切ってばてている。「いま1位」はその世代でいちばん食べている個体
- **スコアの移り変わり**: 世代ごとの最高と平均（1 ひきが食べたえさの数）
- **遺伝子の平均**: 白い線が第 1 世代、丸が今。右の数字は動いた量。「色」は全員の色を並べたもの
- **歴代チャンピオン**: 各世代の 1 位の姿。入りきらなくなると、左端に第 1 世代を残して新しい順に並ぶ

## ノード

どれも 2D のノード。位置と大きさを変えて好きに並べられる。表示の部品は、シーンの最初の EvoPond2D を見せる。

| ノード | 役目 |
|---|---|
| EvoPond2D | 池と進化の設定。プレイ中は結果（`generation`・`best_score`・`mean_score`・`families`）も持つ |
| EvoControls2D | 上のバー。早送り中の待ち時間の表示もここが描くので、木のいちばん下（いちばん前）に置く |
| EvoChart2D | スコアのグラフ |
| EvoGenes2D | 遺伝子の平均バー |
| EvoGallery2D | 歴代チャンピオン |
| EvoSettings2D | 変異の調整と家系の数 |

EvoPond2D のプロパティが設定そのもの。ボタンもインスペクターもコンソールも同じ値を変える:

| プロパティ | 意味 |
|---|---|
| `environment` | 0 ひろい池 / 1 まばらな池 / 2 藻のかたまり |
| `generation_seconds` | 1 世代の長さ（秒） |
| `seed` | 種。同じ数なら同じ進化になる。変えるとやり直し |
| `population`・`parents`・`elites` | 1 世代の数・親に選ぶ数・そのまま残す数 |
| `mutation_rate`・`mutation_strength` | 変異の起きやすさ・大きさ |
| `speed`・`paused` | 泳ぐ速さ（0〜3 = ×1 ×2 ×4 ×8）・一時停止 |
| `fast_forward` | 早送りする世代の数。入れると始まり、1 世代終わるごとに減る。0 にするとやめる |

## 遺伝子（12 個）

| | 遺伝子 | 得 | 損 |
|---|---|---|---|
| からだ | 大きさ | 口が大きく、えさを取りやすい | 重く、じっとしていても体力が減る |
| | 細長さ | 水の抵抗が小さい | 口が小さく、曲がりにくい |
| | ひれの数・長さ | 進む力が大きい | 水を引きずり、こぐたびに体力が大きく減る |
| | 尾の長さ | かじになって曲がりやすく、首ふりが減る | 水を引きずる |
| | 色 | （成績に関係しない。家系の目印） | |
| うごき | こぐ速さ・強さ | 進む力が大きい | 体力が早くなくなる（使い切ると誰でものろのろ） |
| | 左右のひれ | かわりばんこだと速さが安定する | 首を振って、ねらいがずれる |
| | 曲がるうまさ・えさを見つける距離 | えさに向きやすい・遠くのえさに気づく | 体力が減る |
| | うろつき方 | えさが見えないときの探し方 | |

ひれの長さに合ったリズム（長いひれはゆっくり、短いひれは速く）でこぐと、同じ体力でよく進む。
遺伝子が 2 つかみ合わないと速くなれないので、上達に何世代かかかる。

## 自分のゲームで進化だけ使う

```cpp
#include "devibe/evo/evo_genome.h"
using namespace devibe::evo;

Gene speed;  speed.key = "speed";  speed.low = 1.0f;  speed.high = 5.0f;
Gene jump;   jump.key = "jump";    jump.low = 0.5f;   jump.high = 3.0f;
Population pop({speed, jump}, 24, 1);            // 24 ひき、種 1
for (Genome& g : pop.individuals) g.fitness = 自分のゲームでの成績(pop.value(g, 0), pop.value(g, 1));
const Record& r = pop.finishGeneration();        // 順位・親・記録
pop.breedNext();                                 // 次の世代に入れ替え
```

`g.favorite = true` にした個体は、成績に関係なく親になり、次の世代にも残る（プレイヤーが選ぶ育成向け）。

## 中身の地図

```
engine/modules/evolution/
  include/devibe/evo/evo_genome.h   進化の仕組みだけ（遺伝子・個体・選ぶ・まぜる・変異）
  include/devibe/evo/evo_pond.h     池の生き物とシミュレーション（画面なしで動く）
  include/devibe/evo/evo_nodes.h    ノードの登録と、プレイ中の進行（EvoRunner）
  src/evo_draw.cpp                  描画（生き物・池・グラフ・バー・ギャラリー・待ち時間の表示）
projects/starter/scenes/evolution.scene.json   サンプルのシーン
tests/test_evolution.cpp            テスト
```

## 裏で確かめる（ウィンドウなし）

```powershell
powershell -File scripts\dev.ps1 console -Commands "open scenes/evolution.scene.json; set Scene/Pond fast_forward 12; play; frames 900; expect prop Scene/Pond generation 13; screenshot build\evo.png"
```

テストは `evolution`（仕組み・池・ノード・早送り・ボタン）と `sandbox_evolution`（本物のエディターを見えない窓で動かして 3 世代早送り）。
