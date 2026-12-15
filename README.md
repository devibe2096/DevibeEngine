# Devibe Engine

自作のゲームエンジン。C++ / OpenGL / Dear ImGui / CMake。

## 動かし方（Windows。Mac は [docs/mac.md](docs/mac.md) の run.command）

| やりたいこと | 方法 |
|---|---|
| エディターを開く | 「Devibe Engine」ショートカット（このフォルダーとデスクトップ）か `run.bat` をダブルクリック。どちらもコードが exe より新しければビルドしてから開くので、いつも最新のエンジンが開く |
| 自動テスト（メモリ検査つき） | `test.bat` をダブルクリック |
| 自動で歩かせて画面を保存 | `powershell -File scripts\dev.ps1 screenshot` → `build\screenshot.png` |
| コマンドで動かす（ウィンドウなし） | `powershell -File scripts\dev.ps1 console -Commands "status; list"` |

R がエディターを開いている間も、AI は別のフォルダー（`build\dev`）でビルド・テストを続けられる。
AI がコードを変えると、エディターの右上に「新しいコードがあります［最新にして開き直す］」が出る。
エディター下の「コンソール」タブでコマンドを打てる（help で一覧）。詳しくは [docs/background-dev.md](docs/background-dev.md)。

初回はライブラリのダウンロードとビルドで数分かかります。

### 編集モード（起動直後）

- 左の「道具」パネルで置く物を選び（数字キー 1〜8 でも可）、地面をクリックして置く。ブロックの上をクリックすると積み重なる
- 「選ぶ・動かす」で物をクリックして選び、ドラッグで動かす。Del で消す、Ctrl+D で複製
- 選んだ物にはハンドルが出る（Unreal と同じ）: W 移動 / E 回転 / R 大きさ / Q ハンドルなし。マス目に合わせるが入っていればハンドルも吸着する
- パネルの並びは Godot と同じ: 左上「シーン」（ノードの木）、左下「FileSystem」、右「インスペクター」、下「コンテンツ・コンソール」。どれもタブをドラッグして動かせる
- シーンはすべてノードの木（Godot 風）。3D・2D・ゲームの UI を同じ木に入れる。「+ ノードを追加」（Ctrl+A）で種類を選んで足し、ドラッグで親を変える。右クリックで名前の変更・複製・コピー・貼り付けなど
- シーンの木かビューで選んだノードのプロパティが「インスペクター」に出て、その場で変えられる。上の「プロパティを探す」で絞り込める。詳しくは [docs/nodes.md](docs/nodes.md)
- シーンの木は、名前の前の色で種類が分かり、右端の丸印をクリックすると表示・非表示が切り替わる
- ビューの上の「2D / 3D」で切り替え（Ctrl+F1 / Ctrl+F2）。2D・UI のノードを選ぶと自動で 2D ビューになる
- 下の「コンテンツ」（Ctrl+Space で出す・隠す）にプロジェクトのファイルが種類ごとに並ぶ（名前で探せる）。シーンとマテリアルはダブルクリックでこのエディターで開く、他はいつものアプリで開く
- Ctrl+Z で元に戻す、Ctrl+Y でやり直す
- 視点（Godot と同じ）: 中ドラッグで回る、Shift + 中ドラッグで平行に動く、Ctrl + 中ドラッグ・ホイールで寄る・離れる、
  右ボタンを押したまま見回して WASD で飛ぶ（Q / E で下 / 上、Shift で速く）、Alt + 左ドラッグは中ドラッグの代わり、F で選んだ物へ
- 2D ビュー: 中ドラッグか Space + ドラッグで動かす、ホイールで拡大、クリックで選んでドラッグで動かす
- 置く道具では R で置く向きを45度回す
- 右下の軸: 玉をクリックでその向きから真っすぐ見る（平行投影になる）。軸を中クリックで、軸を押す前の視点と投影（透視／平行）に戻る
- 置く物には土ブロック・草ブロックもある（模様はシェーダーが作るので画像ファイルなし）
- 見た目（HD-2D 風など）は「見た目の箱」で変える。太陽光・ポイント・スポット・空の光も置ける。詳しくは [docs/post-process.md](docs/post-process.md)
- 太陽の光の「影を落とす」で形の影が出る。見た目の箱には、映画風のトーンマッパー（ACES）・色収差・フィルムグレイン・すき間の陰（AO）もある。詳しくは [docs/rendering.md](docs/rendering.md)
- 保存: Ctrl+S または「保存」ボタン → `scenes/名前.scene.json`。`scenes/main.scene.json` は起動時に自動で開く
- F1: パネルの表示切替 / F2: コードを見る画面

### プレイモード（Tab）

- WASD / 矢印: 移動（斜めも同じ速さ）、Shift: 走る。床板や坂には上れる。高いブロックは通れない
- F（コントローラーは上のボタン）: 目の前のブロックを持ち上げる。もう一度押すと、向いている先の 1 m のマス目に吸着して置く（積み上げも可）
- Esc か Tab で編集に戻る。プレイ中に動いた物は置いた位置に戻る

### コードを見る画面（F2）

- ファイル: フォルダの木から選ぶか、名前で絞り込んで開く。まだコミットしていない変更があるファイルには［変更］が付く
  - 行番号の左の印: 緑=足した行、青=書き換えた行、赤い三角=この下で行が消えた
  - Ctrl+F で検索（Enter / Shift+Enter で次・前）。文字の大きさは - / + で変える
  - 「いつものアプリで開く」で、Windows でそのファイルに決めてあるアプリで開く
- 変更: まだ記録していない変更と、最近のコミットそれぞれの差分。左右に古い行番号と新しい行番号。差分の行を押すとそのファイルのその行を開く
- ビルドエラー: `run.bat` / `test.bat` で最後にビルドしたときのエラーと警告。タブに件数が出る。押すとその行を開く
- 「自動で最新にする」が入っていると、ファイルやビルド結果が変わったら2秒以内に表示が変わる（AI が直したところをすぐ見られる）

### プロジェクト

起動すると、最近のプロジェクトの一覧が出る（Unreal / Godot と同じ）。「作って開く」で新しく作るか、「開く…」でフォルダーを選ぶ。新しく作ったプロジェクトは、空のステージ（地面とプレイヤーだけの `scenes/main.scene.json`）が開いた状態で始まる。
プロジェクトはフォルダー 1 つで、種類ごとに置き場所が決まっている（scenes / ui / images / models / audio / scripts / fonts / data / input.json）。
見本は `projects/starter`。決まりは `engine/include/devibe/project/project.h` と、各プロジェクトの README.md。

### アイコン・スプラッシュ・バージョン

`branding/` の絵を差し替えると変わる。バージョンはコミットのたびに自動で進む。詳しくは [branding/README.md](branding/README.md)。ログは `logs/devibe.log`（エディターの「ログを見る」でも見られる）。

### 入力（キーボード・コントローラー）

プレイ中は Xbox・PlayStation・Switch Pro などのコントローラーでも動かせる。「操作の割り当て」でキーやボタンを変えられる。詳しくは [docs/input.md](docs/input.md)。

### ゲームの UI の層

プレイ中、ゲームの上に UI（HUD）が重なる。中身は `projects/starter/ui/hud.ui.json`（Canvas Conductor の書き出しと同じ形）。
F3 で出す・隠す。詳しくは [docs/ui-layer.md](docs/ui-layer.md)。

### Unreal Engine にならった機能

どれも外せるモジュールで、3D でも 2D でも使える。ノードとして足し、インスペクターで調整する。

- エフェクト（Niagara 風の GPU パーティクル）: 「+ 追加」→「エフェクト」から火・煙・雨などを置く。[docs/particles.md](docs/particles.md)
- カットシーン（Sequencer 風）: 下の「シーケンサー」タブのタイムラインに、動きやカメラを並べる。[docs/sequencer.md](docs/sequencer.md)
- マテリアル（ノードで作る材質）: 「ウィンドウ」→「マテリアルエディター」、またはコンテンツのマテリアルをダブルクリック。[docs/materials.md](docs/materials.md)
- 当たり判定（チャンネル・応答・プリセット）: 形のノードを足して、何に当たるかを選ぶ。[docs/collision.md](docs/collision.md)
- 影・トーンマッパーなどの描画: [docs/rendering.md](docs/rendering.md)

エディターの色と部品は UE5 のエディターにならっている（暗い灰色に青の選択色）。パネルの並びは「ウィンドウ」→「レイアウト」で Godot 風と Unreal 風を切り替えられる。

### 他のエンジンへ渡す

「書き出す」で `exports/<シーン名>/` に、シーン全体・選んだ物・部品1つずつの glTF、置いた物の一覧 CSV、数値の JSON ができる。
Godot・Unity・Unreal・Blender などでそのまま開ける。「読み込む」で他のツールで直したものを戻せる。詳しくは [docs/interchange.md](docs/interchange.md)。

## 中身の地図

できること・できないことの一覧は [docs/FEATURES.md](docs/FEATURES.md)。

```
engine/
  include/devibe/core/ecs.h        データ指向の ECS（エンティティ＋部品）
  include/devibe/scene/            カメラ・部品・システム（動きのルール）
  include/devibe/scene/prefabs.h   置ける物の一覧（パレット）
  include/devibe/scene/scene_data.h シーンの保存形式（JSON）と元に戻す履歴
  include/devibe/scene/scene_world.h 置いた物の積み重ね・歩ける地形・マウスでの選択
  include/devibe/canvas/           ゲームの UI の層（Canvas Conductor と同じ部品・形式）
  include/devibe/interchange/      他のエンジンへ渡す形式（glTF・CSV・数値 JSON）
  include/devibe/render/renderer.h 描画の窓口（ここより先だけが OpenGL を知っている）
  src/render/gl/                   OpenGL の実装。別の描画方式に替えるときはここだけ差し替え
  src/platform/                    ウィンドウとキーボード（GLFW）
  include/devibe/nodes/             ノードの木（Godot 風）・種類とプロパティの一覧（ClassDB）・2D/UI の描く順番
  include/devibe/scene/node_world.h ノードの木と 3D の世界（ECS）をつなぐ
engine/modules/                    外せる機能（2d・ui・animation・audio・particles・collision・material・sequencer）。外し方は docs/modules.md
sandbox/editor.cpp                 シーンエディタ（配置ツール・保存）
sandbox/scene_dock.cpp, inspector.cpp  シーンドックとインスペクター
sandbox/view_nav.cpp, view_2d.cpp  3D ビューのカメラ（Godot 風）と 2D ビュー
sandbox/code_viewer.cpp            コードを見る画面
sandbox/main.cpp                   起動と自動操作テスト
scenes/                            保存したシーン
tests/                             自動テスト（CTest）
```

- `devibe_core`: 画面なしで動く部分（ECS・カメラ計算・移動）。テストはこれだけを使うので GPU なしでも走る。
- `devibe_runtime`: ウィンドウ・描画・ImGui。

## テストの種類

- `ecs` / `movement` / `camera`: 計算のテスト。斜め移動が速くならないこと、W が画面の上方向になること など。
- `sandbox_diagonal_walk`: 本物のゲームを見えないウィンドウで起動し、W+D を1秒押した結果、キャラがちょうど斜めに 5m 進んだか確かめる。
- `scene`: ブロックの形、保存→読み込みで同じになること、積み重ね、坂を上れて壁は通れないこと、エラー行の読み取り など。
- `canvas`: UI の層。Canvas Conductor の形式を読めるか、並べ方、クリック・スライダー・文字入力・スクロール。
- `sandbox_game_ui`: 本物のゲーム画面で、マウスをまねて UI を操作する（スライダー、チェック、名前を入れて Enter、隠すボタン）。
- `project`: プロジェクトの作成・読み込み・ファイルの一覧・最近のプロジェクト。
- `input`: 操作名での入力。キーとボタン、機械ごとの決定ボタン、スティック、設定ファイル。
- `sandbox_controller`: 「Switch Pro のふり」をしたコントローラーで、歩く・ジャンプ・決定。
- `sandbox_splash`: スプラッシュ画面が描けるか。
- `interchange`: glTF / CSV / 数値 JSON の書き出しと読み戻しが一致するか、壊れたファイルを丁寧に断るか。
- `sandbox_export`: 本物のエディタで書き出して、読み戻すと同じシーンになるか。
- `sandbox_editor_mouse`: 本物のエディタを見えない窓で起動し、マウス操作をまねて「置く→クリックで選ぶ→戻す→やり直す→ドラッグで動かす→保存して読み込み直す」を確かめる。
- `asan_catches_memory_bug`（メモリ検査ビルドのみ）: わざとメモリを壊すプログラムを ASan が止められるか確かめる。検査器が効いている証拠。

## 使っているライブラリ（自動ダウンロード、バージョン固定）

GLFW 3.4 / GLM 1.0.3 / Dear ImGui 1.93.1 (docking) / stb / nlohmann/json 3.12.0 / miniaudio 0.11.26（音のモジュール）
