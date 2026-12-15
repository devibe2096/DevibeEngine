# ブリードラボ（モジュール breeding）

進化と繁殖（交配・家系図）の部品。育成シム向け。ノード `BreedingLab2D` を 1 つ置くと、画面いっぱい（1280×720）のラボになる。

Godot 版（`C:\_github\godot\BreedLab`。Diversion のリポジトリ `BreedLab`）と同じ仕組み・同じ画面。**同じ種なら、両方で同じ生き物が生まれる**（テストに同じ確認用の数を入れてある）。

## できること

- 牧場の生き物（12 ひき）が、遺伝子どおりの体と動きで歩く
- 2 体えらんで「子を産む」→ 両親の遺伝子をまぜ、少し突然変異した子が次の世代の巣に入る
- 「次の世代へ」→ 試練 → 選抜（上位 6 ひき）→ 繁殖（巣の空きを自動で埋める）→ 誕生
- 「自動で進化」→ 全部おまかせで世代が回る（速さ ×1 / ×3 / ×10 / ×40）
- 試練は 4 種類（草原レース・高い木の実・寒い冬・夜の森）。変えると進化の向きが変わる
- 「ペア」タブ: 親A・親B・子の能力と遺伝子 16 個を 1 本ずつくらべる（どちらの親から来たか、突然変異したか）
- 「家系図」タブ: 祖父母までさかのぼる。クリックでたどれる。「この子と両親をくらべる」で比較へ
- 「進化」タブ: 試練の点の折れ線、遺伝子の平均が第 1 世代からどれだけ動いたか
- 歴代チャンピオン: 世代ごとの 1 位を並べ、体の変化を見くらべる
- 下の帯: 待ち時間の段階（試練 → 選抜 → 繁殖 → 誕生）・経過時間・動いている印

遺伝子の一覧と繁殖のルールは Godot 版の README と同じ（遺伝子 16 個。45% 親A・45% 親B・10% 真ん中、15% で小さな突然変異、2% で大きな突然変異）。

## 使い方

サンプルは `projects/starter/scenes/breeding.scene.json`。開いてプレイ（Tab）。

自分のシーンに置くときは、「ノードを追加」→「ブリードラボ」（`BreedingLab2D`）を位置 0, 0 に。

| プロパティ | 中身 |
|---|---|
| `seed` | はじまりの種。同じ数なら同じ生き物から始まる |
| `mutation_rate` / `mutation_strength` | 小さな突然変異の確率（遺伝子 1 個あたり）と幅 |
| `trial` | 試練（草原レース・高い木の実・寒い冬・夜の森） |
| `speed` | 世代交代の速さ（×1・×3・×10・×40） |
| `auto_evolve` | プレイを始めたら自動で進化 |
| `generation` / `nest_count` / `creature_count` / `phase` / `best_score` | プレイ中の状態（読むだけ。編集に戻ると元に戻る） |

プレイ中は、見本のゲーム UI（歩く速さなど）を隠し、エディターの「編集に戻る (Tab)」だけを上の帯の空いた所に出す（F3 で見本の UI も出せる）。

編集中（2D ビュー）は、その種の第 1 世代の止まった絵が出る。

## コンソール（ウィンドウなしの確認）

プレイ中に `lab ...` で動かせる。

```powershell
powershell -File scripts\dev.ps1 console -Commands "open scenes/breeding.scene.json; play; frames 10; lab pick 2; lab pick 7; lab breed; lab focus child; lab tab tree; frames 5; screenshot build\shots\lab.png"
```

| コマンド | すること |
|---|---|
| `lab status` | 世代・巣・段階・えらんだ親 |
| `lab pick N` | 牧場の N 番目（0〜11）をえらぶ（1 回目 = 親A、2 回目 = 親B） |
| `lab breed` | えらんだ 2 体の子を産む |
| `lab next` | 「次の世代へ」（試練 → 選抜 → 繁殖 → 誕生。`frames N` で進める） |
| `lab auto on` / `off` | 自動で進化 |
| `lab speed N` / `lab trial N` | 速さ（0〜3）/ 試練（0〜3） |
| `lab skip N` | 待たずに N 世代すすめる |
| `lab tab pair` / `tree` / `evo` | タブ |
| `lab focus child` / `champion` / `ID` | 家系図の中心 |
| `lab family` | 家系図の中心の個体と両親を「ペア」タブでくらべる |
| `lab clear` / `lab reset` | えらび直す / はじめから |
| `lab click X Y` | 画面のその場所をクリック（1280×720 の座標） |

結果は `expect prop Scene/Lab generation 2` のように確かめられる。

## コード

| 場所 | 中身 |
|---|---|
| `engine/modules/breeding/include/devibe/breeding/genetics.h` | 仕組みだけ（画面もノードも知らない）: 遺伝子・乱数・繁殖・試練・選抜・家系・JSON |
| `.../creature_art.h` | 遺伝子から生き物を描く |
| `.../breeding_lab.h` | 画面 `BreedingLab`（状態・進行・クリック・描画）と、プレイ中にノードで動かす `BreedingRunner` |
| `engine/modules/breeding/src/lab_layout.h` | 画面のどこに何があるか（描画とクリックで共用） |
| `engine/modules/breeding/src/lab_views_*.cpp` | 画面の描き方（Godot 版の `lab/*.gd` と 1 対 1） |
| `tests/test_breeding.cpp` | テスト（仕組み・画面・ノード） |

仕組みだけを別のゲームで使うとき:

```cpp
#include "devibe/breeding/genetics.h"
using namespace devibe::breeding;

Evolution evo;
evo.reset(1234);                              // はじまりの世代（12 ひき）
int child = evo.breedPair(idA, idB, true);    // 2 体をペアにして子を産む
evo.runTrial();                               // 試練 → 順位と「えらばれた」
evo.fillNest();                               // 巣の空きを自動で埋める
evo.advance();                                // 次の世代へ
const Creature* c = evo.get(child);           // c->genes / parentA / origin / mutation ...
std::string save = evo.toJson();              // 保存（Godot 版の JSON と同じ形）
```

## 決まり

- 遺伝のルール・能力の式・乱数を変えたら、Godot 版（`addons/breed_core`）も同じに直し、両方のテストの確認用の数（golden）を更新する。
- 遺伝子を足すときは末尾に（保存データと Godot 版の並び順を保つ）。
- 外すときは `-DDEVIBE_MODULE_BREEDING=OFF`。

## まだ無いもの

- 保存・読み込みのボタン（仕組みの `toJson` / `fromJson` はある）
- 音、生き物に名前を付ける、性別、世代をまたいだペア
- 画面の部品を別々のノードにすること（今は 1 つのノードが画面全体を描く）
