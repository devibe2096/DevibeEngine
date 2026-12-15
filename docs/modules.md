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
- エディターでモジュールに触れるのは `sandbox/modules.cpp` だけ（`#if DEVIBE_MODULE_<名前>`）。ほかのエディターのコードは ClassDB と `nodes::CanvasItems` を通して、どの種類のノードでも同じに扱う
- モジュールは起動時に `registerModule()` で、自分のノードの種類（ClassDB）と描き方（CanvasItems）を登録する

## モジュールを足すとき

1. `engine/modules/<名前>/` に `include/devibe/...` と `src/` を作る
2. `engine/modules/<名前>/CMakeLists.txt` に `devibe_module(NAME <名前> DESCRIPTION "..." SOURCES ...)`
3. `engine/modules/CMakeLists.txt` に `add_subdirectory(<名前>)`（依存の順）
4. `registerModule()` で ClassDB にクラスを登録（`module = "<名前>"` を入れる）
5. `sandbox/modules.cpp` の `registerAll()` に `#if DEVIBE_MODULE_<名前>` で呼び出しを足す
6. `tests/test_modules.cpp` に `#if DEVIBE_MODULE_<名前>` のテストを足す
7. この表と [FEATURES.md](FEATURES.md) を書き足す
