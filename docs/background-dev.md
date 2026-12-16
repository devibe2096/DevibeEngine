# 裏で開発する（R がエディターを使っている間も AI がビルド・テストする）

## しくみ

| だれ | 使うフォルダー | 入口 |
|---|---|---|
| R（エディターを使う） | `build\default`（Release） | `run.bat` / 「Devibe Engine」ショートカット（`dev.ps1 launch` を通るので、古ければビルドしてから開く） |
| AI・テスト（裏で開発） | `build\dev`（Debug・Release）と `build\asan` | `scripts\dev.ps1 dev / test / screenshot / console` |

- 起動中のエディターは `build\default\bin\Release\DevibeSandbox.exe` をつかんだままになる。
  AI は `build\dev` にしか書かないので、R がエディターを開いていてもビルドが止まらない。
- AI の確認はすべてウィンドウなし（`--hidden` / `--console`）。R の画面に窓が出たり、フォーカスを取ったりしない。
- ウィンドウなしの実行は、R の物に触らない:
  - ログは `logs\background.log`（R のエディターのログ `logs\devibe.log` には書かない）
  - 窓の並び `imgui.ini` も「最近のプロジェクト」も書き換えない
- AI は `run.bat` と `dev.ps1 build`（R 用）を使わない。R のエディターも閉じない。

## コンソール

### エディターの中（R が使う）

下の「コンソール」タブ（コンテンツ・FileSystem の隣）。コマンドを打って Enter。↑↓ で前のコマンド。
「ログを見る」で `logs\devibe.log` の最後のほうが出る（1 秒ごとに更新）。

### ウィンドウなし（AI が使う）

```powershell
powershell -File scripts\dev.ps1 console -Commands "status; list; screenshot build\console.png"
```

または直接（何行でも、パイプで送れる）:

```bash
build/dev/bin/Release/DevibeSandbox.exe --run "status; place cube 2 0 1; expect count 12"
printf 'status\nlist\nquit\n' | build/dev/bin/Release/DevibeSandbox.exe --console
```

どれか 1 つでもコマンドが失敗すると終了コード 1。`--project フォルダー` で別のプロジェクトを開ける（ないときは `projects/starter`）。
`--size 幅 高さ` で窓の大きさを変えられる（`--size 1920 1080` など。別の大きさでパネルの並びを確かめる画面用）。
`--fresh-project 名前` は、一時フォルダーに空のプロジェクトを毎回作り直して開く（ファイルを作るテスト用。本物のプロジェクトを汚さない）。
ファイルはプロジェクトのフォルダーから見た場所でもよい（`save scenes/test.scene.json`）。

### コマンド

| コマンド | すること |
|---|---|
| `help` | 一覧 |
| `status` | 版・プロジェクト・シーン・モード・物の数 |
| `list` / `kinds` | 置いた物の一覧（番号つき）/ 置ける物の種類 |
| `place 種類 X Y Z` | 物を置く（Ctrl+Z で戻せる） |
| `select 番号` / `delete [番号]` / `move 番号 X Y Z` | 選ぶ・消す・動かす |
| `undo` / `redo` | 戻す・やり直す |
| `new` / `new 2d` / `open ファイル` / `save [ファイル]` | シーン（`new 2d` は空の 2D シーン） |
| `layout godot` / `layout unreal` | パネルの並び |
| `panel 名前` | タブを前に出す（`tools` `outliner` `fastscene` `details` `content` `filesystem` `console` `sequencer`） |
| `play` / `edit` | プレイモード・編集モード |
| `frames N` | ゲームを N フレーム進める（`--run` の同じ行のあとのコマンドは、進め終わってから動く） |
| `screenshot ファイル.png` | 画面を保存 |
| `export [フォルダー]` | 他のエンジン向けに書き出す |
| `package` / `package set KEY VALUE` / `package check` / `package export` | 配布用ビルド（フォルダー・zip・インストーラー・Steam 用）を書き出す。くわしくは [packaging.md](packaging.md) |
| `expect count N` | 物の数が N でなければ失敗（テスト用） |
| `tree` / `classes` | ノードの木 / 足せるノードの種類（モジュール名つき） |
| `add 種類 [親] [名前]` / `node パス` | ノードを足す / 選ぶ（パスは `Scene/HUD/Menu` の形） |
| `set パス プロパティ 値` / `get パス プロパティ` | プロパティを変える / 見る |
| `reparent パス 親` / `rename パス 名前` / `remove パス` | 親を変える（場所は保つ）/ 名前を変える / 消す |
| `view 2d` / `view 3d` | 2D ビュー（2D と UI）/ 3D ビュー |
| `rect パス` | UI の部品の四角（画面 1280×720 での位置と大きさ） |
| `uiclick パス` | プレイ中に UI のボタン・チェックを押す |
| `modules` | 入っているモジュール |
| `st` / `st event パス 名前` / `expect state パス 状態名` | ステートツリーの様子 / イベントを送る / その状態が動いているか（[statetree.md](statetree.md)） |
| `sound パス` / `expect playing パス [false]` | 音のノードを鳴らす / 鳴っているか（ウィンドウなしでは無音で混ぜるだけ） |
| `expect nodes N` / `expect prop パス プロパティ 値` / `expect rect パス x y 幅 高さ` | 違えば失敗（テスト用） |
| `collision` / `trace …` / `events` / `player X Y Z` / `expect trace・overlap・event・near …` | 当たり判定（[collision.md](collision.md)） |
| `effect 名前` / `particles …` / `expect particles …` | パーティクル（[particles.md](particles.md)） |
| `seq …` / `expect seq …` / `expect fade …` / `expect view …` | シーケンサー（[sequencer.md](sequencer.md)） |
| `material …` / `expect material …` | マテリアル（[materials.md](materials.md)） |
| `post パス 設定 値…` | 見た目の箱（PostProcessVolume3D）の設定を変える（`post Scene/Look lens.tonemapper aces`。[rendering.md](rendering.md)） |
| `shade X Y Z` / `expect shade X Y Z 最小 最大` / `expect brighter X1 Y1 Z1 X2 Y2 Z2 [差]` | 絵の、その場所が映っている所の明るさ（0 黒 〜 1 白）を見る / 範囲内か / 1 つめが 2 つめより明るいか（影・陰・明るさのテスト用。パネルなしの絵で測る） |
| `log [N]` | `logs\devibe.log` の最後の N 行 |
| `restart` | 最新のコードでビルドして開き直す（エディターの中だけ） |
| `quit` | 終わる（ウィンドウなしのときだけ。エディターはコマンドでは閉じない） |

## 起動中のエディターに AI の変更を取り込む

エディターは 3 秒ごとに、自分の exe よりコードが新しいかを見ている。新しければ、ゲーム画面の右上に
「新しいコードがあります ［最新にして開き直す］」が出る（コンソールタブにも同じボタン）。

押すと:

1. 保存していない変更があれば、先に保存するよう言って止まる（何も閉じない）
2. 黒い窓が開き、エディターを閉じてから `build\default` をビルドする（進み具合が見える）
3. 同じプロジェクトでエディターが開き直す。ビルドに失敗したら前の版で開き、エラーは F2 →「ビルドエラー」

R が自分で `run.bat` を押しても同じ（エディターを閉じてから押す）。
