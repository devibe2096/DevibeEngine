# モジュール（機能ごとに外せる部品）

コア（`devibe_core`）は、ノードの木・ClassDB・描く順番・保存だけを知っている。
2D や UI などの「機能」はモジュールに分けてあり、CMake のオプションで外せる。
**コアはモジュールに依存しない**（コアのコードにモジュールの名前は出てこない）。

| モジュール | オプション | 中身 | 依存 |
|---|---|---|---|
| 2d | `DEVIBE_MODULE_2D` | Sprite2D・Polygon2D・Marker2D・Camera2D（`engine/modules/2d`） | なし |
| ui | `DEVIBE_MODULE_UI` | Control・ColorRect・Panel・Label・Button・CheckBox・TextureRect・ProgressBar、VBox/HBox/Grid/Margin/Center/PanelContainer、アンカーのプリセット（`engine/modules/ui`） | なし |
| animation | `DEVIBE_MODULE_ANIMATION` | Timer・PropertyTween（`engine/modules/animation`） | なし |
| audio | `DEVIBE_MODULE_AUDIO` | AudioStreamPlayer・AudioStreamPlayer3D（`engine/modules/audio`）。外すと miniaudio もダウンロードしない | なし |
| particles | `DEVIBE_MODULE_PARTICLES` | GPU パーティクル（Niagara 風）。ParticleSystem3D / 2D と ParticleEmitter3D / 2D、テンプレート（`engine/modules/particles`、[particles.md](particles.md)） | なし |
| collision | `DEVIBE_MODULE_COLLISION` | 当たり判定（Unreal と同じチャンネル・応答・プリセット）。BoxCollision3D など 3D・2D の形のノード、トレース、イベント（`engine/modules/collision`、[collision.md](collision.md)） | なし |
| material | `DEVIBE_MODULE_MATERIAL` | ノードで作る材質（Unreal のマテリアルエディター風）。グラフ・コンパイラー・`*.material.json`・マテリアルエディターの画面。形と 2D・UI のノードに「マテリアル」プロパティを足す（`engine/modules/material`、[materials.md](materials.md)） | なし |
| sequencer | `DEVIBE_MODULE_SEQUENCER` | カットシーン（Unreal の Sequencer 風）。Sequence と Camera3D、トラックとキー、カメラカット、きっかけ、フェード、タイムラインのパネル（`engine/modules/sequencer`、[sequencer.md](sequencer.md)） | なし（collision・particles・audio・animation があれば、きっかけや「入ったら始める」で使う） |
| statetree | `DEVIBE_MODULE_STATETREE` | ステートツリー（Unreal の StateTree の考え方）: StateTree・State・StateTask（待つ・値を入れる・イベント・ログ）・StateTransition、条件式、プレイ中の実行、エディターの「ステートツリー」タブ（[statetree.md](statetree.md)） | なし |
| chase | `DEVIBE_MODULE_CHASE` | 追いかけっこ: ChaseArena2D・ChaseWall2D・ChasePlayer2D・ChaseEnemy2D、強化学習した敵（ポリシー JSON を C++ で計算）、学習用 DLL `devibe_chase_sim`（`engine/modules/chase`、[tools/chase_rl](../tools/chase_rl/README.md)）。statetree があれば敵を木で動かせる（ChaseTaskMove） | なし（statetree は任意） |

## 外し方

```powershell
cmake --preset default -DDEVIBE_MODULE_UI=OFF
```

2D を外すなら `-DDEVIBE_MODULE_2D=OFF`、アニメーションなら `-DDEVIBE_MODULE_ANIMATION=OFF`、音なら `-DDEVIBE_MODULE_AUDIO=OFF`、追いかけっこなら `-DDEVIBE_MODULE_CHASE=OFF`、ステートツリーなら `-DDEVIBE_MODULE_STATETREE=OFF`。戻すときは `=ON` で同じコマンド。

外したときに起きること:

- そのモジュールのライブラリ（`devibe_mod_<名前>`）は作られず、どこにもリンクされない
- エディターの「ノードを追加」にその種類が出なくなる
- そのモジュールのノードを含むシーンを開いても、**ノードとプロパティは消えずに残る**（知らない種類として表示だけ）。モジュールを戻せばそのまま使える
- テスト `modules` は残ったモジュールの分だけ動く。`sandbox_ui` は ui と 2d が両方あるときだけ、`sandbox_anim` は animation、`sandbox_audio` は audio、`chase`・`sandbox_chase` は chase があるときだけ、`statetree` は statetree があるとき、`sandbox_statetree` は両方あるときだけ

## しくみ

- `cmake/DevibeModules.cmake` の `devibe_module(NAME ... SOURCES ... DEPENDS ...)` がモジュールを作る
  - オプション `DEVIBE_MODULE_<名前>`（既定 ON）
  - ライブラリ `devibe_mod_<名前>`（`devibe_core` にだけ依存）
  - リンクした側に `DEVIBE_MODULE_<名前>=1` が定義される
  - `DEPENDS` に書いたモジュールが OFF なら、CMake がはっきりエラーにする
- `devibe_link_modules(<ターゲット>)` で、作られたモジュールを全部リンクする（エディターとテスト）
- エディターでモジュールに触れるのは `sandbox/modules.cpp` と、モジュールごとのエディター画面 `sandbox/<名前>_editor.cpp` だけ（どちらも中身は `#if DEVIBE_MODULE_<名前>` で囲む）。ほかのエディターのコードは `modules.h` の関数と、ClassDB・`nodes::CanvasItems` を通して、どの種類のノードでも同じに扱う
- モジュールは、もうあるクラスにプロパティを足せる（`ClassDB::addProperty`。例: collision が置いた物に「プリセット」を足す）。モジュールを外すと、その値は「知らないプロパティ」として残る
- モジュールは起動時に `registerModule()` で、自分のノードの種類（ClassDB）と描き方（CanvasItems）を登録する

## モジュールを足すとき

1. `engine/modules/<名前>/` に `include/devibe/...` と `src/` を作る
2. `engine/modules/<名前>/CMakeLists.txt` に `devibe_module(NAME <名前> DESCRIPTION "..." SOURCES ...)`
3. `engine/modules/CMakeLists.txt` に `add_subdirectory(<名前>)`（依存の順）
4. `registerModule()` で ClassDB にクラスを登録（`module = "<名前>"` を入れる）
5. `sandbox/modules.cpp` の `registerAll()` に `#if DEVIBE_MODULE_<名前>` で呼び出しを足す
6. `tests/test_modules.cpp` に `#if DEVIBE_MODULE_<名前>` のテストを足す。大きいモジュールは自分のテストファイル `tests/test_<名前>.cpp` を作り、`tests/CMakeLists.txt` に `devibe_module_test(<名前>)` と書く
7. エディターの画面（インスペクターに足す表・専用のパネル）が要るなら `sandbox/<名前>_editor.cpp` に書き、入口を `sandbox/modules.h` に足す
8. この表と [FEATURES.md](FEATURES.md) を書き足す
