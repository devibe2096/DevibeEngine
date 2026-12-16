> **試作品**です。作りかけで、動作や仕様は予告なく変わります。

# Devibe Engine

自作のゲームエンジンと、そのエディターです。C++ / OpenGL / Dear ImGui / CMake で作っています。ブロックや立ち絵、光を置いて 3D の場面を作り、Tab で歩き回って試せます。

![エディターの画面](docs/images/editor.png)

## 何ができるか

- 地面に置いて、ドラッグで動かす形でシーンを作る。置けるのは紙の人、木、立方体、床板、坂、円柱、球、円錐、土・草ブロック、光、見た目の箱
- シーンはノードの木（Godot 風）で、3D・2D・ゲーム用の UI を同じ木に入れる
- Tab でプレイモードに切り替えて、置いたシーンの中を歩く（コントローラーも使える）
- Unreal Engine にならった機能を使う。GPU パーティクルのエフェクト、タイムラインで組むカットシーン、ノードで作るマテリアル、当たり判定、ステートツリー、太陽の影やトーンマッパー（下の「Unreal Engine にならった機能」）
- シーンを JSON で保存する。glTF や CSV に書き出して、Godot・Unity・Unreal・Blender で開ける
- コードの変更や差分、ビルドエラーを、エディターの中の「コードを見る」画面で確認する
- Windows 向けの配布用フォルダー、zip、インストーラーを書き出す

## 起動のしかた

Windows の場合は次のどれかをダブルクリックします。

- デスクトップにある「Devibe Engine」ショートカット
- リポジトリのフォルダーにある「Devibe Engine」ショートカット（PowerShell で `scripts\dev.ps1 launch` を呼ぶだけのもの）
- リポジトリのフォルダーにある `run.bat`

実体は `build\default\bin\Release\DevibeSandbox.exe` です。コードが exe より新しいときは、先にビルドしてから開きます。最新なら黒い窓を出さずにすぐ開きます。初回はライブラリのダウンロードとビルドで数分かかります。Mac は `run.command`（[docs/mac.md](docs/mac.md)）。

起動するとスプラッシュのあと、最近のプロジェクトの一覧が出ます。「作って開く」で新しく作るか、「開く…」でプロジェクトのフォルダーを選びます。試すだけなら見本の `projects/starter` を開いてください。新しく作ったプロジェクトは、地面とプレイヤーだけのシーンで始まります。

## 画面の見方

起動直後は編集モードです。見た目は UE5 のエディターにならっていて、上にメニューとツールバー、まわりにパネル、真ん中にビューがあります。タブはドラッグして動かせます。ただし並びは開くたびに元に戻ります。並び方は「ウィンドウ」→「レイアウト」で Godot 風（はじめの並び）と Unreal 風を選べます。F1 でパネル全体を隠したり出したりできます。

![配置のタブ](docs/images/tools-panel.png)

一番上はメニュー（ファイル、編集、ウィンドウ、ツール、ヘルプ）とツールバーです。ツールバーには次のものがあります。

1. 「保存」
2. 「選ぶ・動かす」と「置く」。「置く」にすると、ビューの地面をクリックした場所に物が置かれる。ブロックの上をクリックすると積み重なる
3. 「+ 追加」。種類ごとのメニューから、物やノード、出来合いのエフェクトを足す
4. 「プレイ」。押すとゲームが動く（Tab でも同じ）
5. 右端の「設定」。パネルの並び、マス目に合わせるかどうか、など

左上は「配置」と「シーン」のタブです。「配置」には、置ける物とノードが種類ごと（基本、形、ライト、エフェクト、コリジョン、シネマ、2D、UI、音・動き）に並びます。上の欄に名前を入れると探せます。立方体などの物は、選んでからビューをクリックして置きます。数字キー 1〜9 でも選べます。カメラやシーケンスなどのノードは、クリックすると、選んでいるノードの子として足されます。

![シーンの木とインスペクター](docs/images/inspector.png)

1. 「シーン」タブ。ノードの木が出る。名前の前の色で種類が分かり、右端の丸をクリックすると表示・非表示が切り替わる。「+ ノードを追加」（Ctrl+A）で種類を選んでノードを足す。右の欄に名前を入れると一覧を絞り込める。ドラッグで親を変え、右クリックで名前の変更、複製、コピー、貼り付けなどができる。選んだ状態で Del を押すと消える
2. 真ん中の 3D ビュー。クリックで物を選ぶと、移動などのハンドルが出る。ビューの上のバーで、透視投影と平行投影、表示するもの、ハンドルの種類、吸着、2D と 3D を切り替える（2D / 3D は Ctrl+F1 / Ctrl+F2 でも）
3. 右下の軸。玉をクリックすると、その向きから真っすぐ見る（平行投影になる）。軸の線を中クリックすると、押す前の視点に戻る
4. 右の「インスペクター」。選んだノードのプロパティ（名前、色、位置、回転、大きさ、表示など）が出て、その場で書き換えられる。上の「プロパティを探す」で絞り込める。下に「複製 (Ctrl+D)」「削除 (Del)」「見る (F)」のボタンがある
5. 左下の「Fast Scene」と「FileSystem」。Fast Scene はよく開くシーンの一覧で、「シーンを追加」「今のシーンを追加」で登録し、行のダブルクリックで開く。FileSystem はプロジェクトのフォルダーの木で、ファイルをダブルクリックすると開く。詳しくは [docs/panels.md](docs/panels.md)

![コンテンツのタブ](docs/images/content-panel.png)

下のパネルは「コンテンツ」「コンソール」「シーケンサー」「ステートツリー」のタブです。Ctrl+Space で出したり隠したりします。

- コンテンツ: プロジェクトのファイルが種類ごと（シーン、マテリアル、UI、画像、モデル、音…）に並ぶ。種類は色の線でも分かる。左の一覧で種類を選び、上の欄で名前を探す。シーンとマテリアルはダブルクリックでこのエディターで開き、それ以外はいつものアプリで開く。「フォルダを開く」でエクスプローラーが開く
- コンソール: コマンドを打って Enter。`help` で一覧が出る。↑↓で前のコマンドを呼び出せる。「ログを見る」でログが見える

![コンソールのタブ](docs/images/console-panel.png)

- シーケンサー: カットシーンのタイムライン。詳しくは [docs/sequencer.md](docs/sequencer.md)
- ステートツリー: 選んだノードに状態の流れを足す。詳しくは [docs/statetree.md](docs/statetree.md)

一番下の帯には、メッセージ、シーンの保存の様子、FPS が出ます。

## 操作

### 物を置く・動かす

- ツールバーの「置く」か左の「配置」で物を選び、地面をクリックして置く。置く向きは R で 45 度ずつ回る（Shift+R で逆回り）
- 「選ぶ・動かす」で物をクリックして選び、ドラッグで動かす
- 選ぶとハンドルが出る。ハンドルはマス目に吸着する設定にもできる
- 見た目（HD-2D 風など）は「見た目の箱」で変える。太陽光、ポイント、スポット、空の光も置ける。詳しくは [docs/post-process.md](docs/post-process.md)
- 太陽光の「影を落とす」をオンにすると、形の影が地面やほかの物に落ちる。見た目の箱には、映画風のトーンマッパー（ACES）、色収差、フィルムグレイン、すき間の陰（AO）もある。詳しくは [docs/rendering.md](docs/rendering.md)
- 保存は Ctrl+S か「保存」ボタン。`scenes/名前.scene.json` ができる。`scenes/main.scene.json` は起動時に自動で開く

| キー | 動き |
|---|---|
| 1〜9 | 置く物を選ぶ |
| W | 移動ハンドル |
| E | 回転ハンドル |
| R | 大きさのハンドル（「置く」の道具のときは置く向きを 45 度回す） |
| Q | ハンドルなし |
| Del | 選んだ物を消す |
| Ctrl+D | 複製 |
| Ctrl+Z / Ctrl+Y | 元に戻す / やり直す |
| Ctrl+A | ノードを追加（シーンの木で） |
| Ctrl+S | 保存 |
| F | 選んだ物へ視点を寄せる |
| Ctrl+F1 / Ctrl+F2 | 2D ビュー / 3D ビュー |
| Ctrl+Space | 下のコンテンツを出す・隠す |
| F1 | パネル全体の表示を切り替える |
| F2 | コードを見る画面 |
| Tab | 編集とプレイを切り替える |

### 視点（3D ビュー）

Godot と同じ操作です。

| 操作 | 動き |
|---|---|
| 中ドラッグ | 回る |
| Shift + 中ドラッグ | 平行に動く |
| Ctrl + 中ドラッグ、ホイール | 寄る・離れる |
| 右ボタンを押したまま見回す + W A S D | 飛んで動く。Q で下、E で上、Shift で速くなる |
| Alt + 左ドラッグ | 中ドラッグの代わり |

2D ビューでは、中ドラッグか Space + ドラッグで動かし、ホイールで拡大します。クリックで選んでドラッグすると物が動きます。2D と UI のノードを選ぶと自動で 2D ビューになります。

### プレイモード（Tab）

![プレイモード](docs/images/play-mode.png)

- W A S D か矢印キーで歩く。斜めも同じ速さ。Shift で走る。床板や坂には上れるが、高いブロックは通れない
- Space でジャンプ（画面の説明に出ています）
- F（コントローラーは上のボタン）で、目の前のブロックを持ち上げる。もう一度押すと、向いている先の 1 m のマス目に置く。積み上げもできる
- 画面の上にゲームの UI（HUD）が重なる。F3 で出す・隠す。左上に歩く速さのスライダーなどがある。中身は `projects/starter/ui/hud.ui.json`。詳しくは [docs/ui-layer.md](docs/ui-layer.md)
- 下の「操作の割り当て」でキーやボタンを変えられる。Xbox、PlayStation、Switch Pro のコントローラーも使える。詳しくは [docs/input.md](docs/input.md)
- Esc か Tab で編集に戻る。プレイ中に動いた物は、置いた位置に戻る

### コードを見る画面（F2）

エディターの中で、コードの変更を見る画面です。

- ファイル: フォルダーの木から選ぶか、名前で絞り込んで開く。まだコミットしていない変更があるファイルには［変更］が付く。行番号の左の印は、緑が足した行、青が書き換えた行、赤い三角がこの下で行が消えたところ。Ctrl+F で検索（Enter / Shift+Enter で次・前）。文字の大きさは - / + で変える。「いつものアプリで開く」で、Windows でそのファイルに決めてあるアプリで開く
- 変更: まだ記録していない変更と、最近のコミットそれぞれの差分。差分の行を押すと、そのファイルのその行を開く
- ビルドエラー: `run.bat` / `test.bat` で最後にビルドしたときのエラーと警告。タブに件数が出る。押すとその行を開く
- 「自動で最新にする」が入っていると、ファイルやビルド結果が変わったあと 2 秒以内に表示が変わる

## Unreal Engine にならった機能

どれも外せるモジュールで、3D でも 2D でも使えます。ノードとして足し、インスペクターで調整します。

- エフェクト（Niagara 風の GPU パーティクル）: 「配置」の「エフェクト」か「+ 追加」から、火、煙、雨などを置く。[docs/particles.md](docs/particles.md)
- カットシーン（Sequencer 風）: 下の「シーケンサー」タブのタイムラインに、動きやカメラを並べる。[docs/sequencer.md](docs/sequencer.md)
- マテリアル（ノードで作る材質）: 「ウィンドウ」→「マテリアルエディター」か、コンテンツのマテリアルをダブルクリック。[docs/materials.md](docs/materials.md)
- 当たり判定（チャンネル、応答、プリセット）: 形のノードを足して、何に当たるかを選ぶ。[docs/collision.md](docs/collision.md)
- ステートツリー（StateTree 風）: 状態とその移り変わりを木で組む。[docs/statetree.md](docs/statetree.md)
- 影、トーンマッパーなどの描画: [docs/rendering.md](docs/rendering.md)

2D のシーンは「ファイル」→「新規シーン（2D）」で始められます。エフェクト、カットシーン、マテリアル、当たり判定は 2D のノードにもそのまま使えます。

## 保存場所とよくあること

- シーン: プロジェクトの `scenes/` に `名前.scene.json`
- マテリアル: プロジェクトの `materials/` に `名前.material.json`
- プロジェクトは 1 つのフォルダーで、`scenes / ui / images / models / audio / scripts / fonts / data / materials / input.json` が決まった置き場所になる。見本は `projects/starter`。決まりは `engine/include/devibe/project/project.h` と各プロジェクトの README.md
- Fast Scene の一覧などはプロジェクトの `.devibe/` に入る
- ログは `logs/devibe.log`（エディターのコンソールの「ログを見る」でも見られる）
- 窓の並びは `imgui.ini`
- アイコン、スプラッシュ、バージョンは `branding/` の絵を差し替えると変わる。バージョンはコミットのたびに自動で進む。詳しくは [branding/README.md](branding/README.md)
- 他のエンジンへ渡すときは「ファイル」→「他のエンジンへ渡す」→「書き出す」で `exports/<シーン名>/` に、シーン全体、選んだ物、部品 1 つずつの glTF、置いた物の一覧 CSV、数値の JSON ができる。「読み込む」で他のツールで直したものを戻せる。詳しくは [docs/interchange.md](docs/interchange.md)
- 配布用にまとめるときは「ファイル」→「パッケージ化（配布用ビルド）…」。フォルダー、zip、インストーラー（Setup.exe）、Steam アップロード用フォルダーを書き出す。アプリ名、アイコン、バージョンを exe に入れ、足りない DLL の検査と起動テストまで行う。ストアへのアップロードは自分で行う。詳しくは [docs/packaging.md](docs/packaging.md)
- できること・できないことは [docs/FEATURES.md](docs/FEATURES.md)

## 開発者向け

### コマンドから動かす（Windows。Mac は [docs/mac.md](docs/mac.md) の run.command）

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

### 中身の地図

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
  include/devibe/render/material_ir.h マテリアルの中身（シェーダーの言葉に依らない手順の列）
  src/render/gl/                   OpenGL の実装。別の描画方式に替えるときはここだけ差し替え
  src/platform/                    ウィンドウとキーボード（GLFW）
  include/devibe/nodes/             ノードの木（Godot 風）・種類とプロパティの一覧（ClassDB）・2D/UI の描く順番
  include/devibe/scene/node_world.h ノードの木と 3D の世界（ECS）をつなぐ
engine/modules/                    外せる機能（2d・ui・animation・audio・collision・particles・sequencer・material・statetree・chase）。外し方は docs/modules.md
sandbox/editor.cpp                 シーンエディタ（配置ツール・保存）
sandbox/editor_shell.cpp           メニュー・ツールバー・配置パネル・下の帯（UE5 風の枠）
sandbox/*_editor.cpp               モジュールの画面（コリジョン・パーティクル・シーケンサー・マテリアル）
sandbox/scene_dock.cpp, inspector.cpp  シーンドックとインスペクター
sandbox/view_nav.cpp, view_2d.cpp  3D ビューのカメラ（Godot 風）と 2D ビュー
sandbox/code_viewer.cpp            コードを見る画面
sandbox/main.cpp                   起動と自動操作テスト
scenes/                            保存したシーン
tests/                             自動テスト（CTest）
```

- `devibe_core`: 画面なしで動く部分（ECS・カメラ計算・移動）。テストはこれだけを使うので GPU なしでも走る。
- `devibe_runtime`: ウィンドウ・描画・ImGui。

### テストの種類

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
- `collision` / `particles` / `sequencer` / `material`: Unreal にならったモジュールの計算のテスト（当たり判定、粒の動き、キーとなめらかな補間、マテリアルのグラフと変換）。
- `sandbox_collision` / `sandbox_particles` / `sandbox_sequencer` / `sandbox_material` / `sandbox_rendering`: 本物のエディタを見えない窓で動かし、壁で止まるか、GPU の計算が CPU と同じか、カットシーンが流れるか、影が落ちるか などを確かめる。
- `asan_catches_memory_bug`（メモリ検査ビルドのみ）: わざとメモリを壊すプログラムを ASan が止められるか確かめる。検査器が効いている証拠。

### 使っているライブラリ（自動ダウンロード、バージョン固定）

GLFW 3.4 / GLM 1.0.3 / Dear ImGui 1.93.1 (docking) / stb / nlohmann/json 3.12.0 / miniaudio 0.11.26（音のモジュール）
