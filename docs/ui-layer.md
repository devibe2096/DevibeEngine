# ゲームの UI の層（CanvasLayer）

3D のゲーム画面とは別に、画面に重ねる 2D の UI 専用の層がある（Godot の CanvasLayer と同じ考え方）。
ゲームを描き終わったあとに、画面の座標で上から描く。

- 描く順番: 3D のゲーム → UI の層（`layer` の数字が小さい順）→ エディタのパネル
- 描画の窓口（render/renderer.h）に「上から重ねる 2D」(`submitOverlay`) を足しただけなので、描画方式を替えても UI はそのまま
- 文字はパソコンの日本語フォント（Windows はメイリオなど）を使い、使った文字だけをその場で絵にする

## 部品とファイルの形（Canvas Conductor と同じ）

部品の定義は Canvas Conductor の `components/*.json` と同じ 10 種を内蔵している
（Panel, Label, Button, Image, HBox, VBox, CheckBox, Slider, TextInput, ScrollContainer）。
`<プロジェクト>/ui/components/` に同じ形の JSON を置くと、部品を足したり上書きしたりできる。

UI のファイル（`*.ui.json`）は次のどちらでも読める。

1. Canvas Conductor の書き出しそのまま: `{"type", "name", "props", "children"}` の木
2. 画面の大きさつき: `{"format": "devibe-ui", "version": 1, "designSize": [1280, 720], "root": <1 の木>}`
   - designSize の画面で作った配置を、窓の大きさに合わせて縦横比を保って拡大縮小する

並べ方も Canvas Conductor のプレビューに合わせてある:
入れ物（HBox は横、ほかは縦）は内側に 8 の余白、部品の間は `gap`（なければ 8）。
部品は defaultSize の大きさ。入れ物は親の幅（横並びなら高さ）いっぱいに伸びる。一番外側は画面いっぱい。

Canvas Conductor と違うところ:
- 文字の部品（Label / Button / CheckBox）は、文字が入りきらないときだけ横に伸びる（はみ出して重ならないように）
- ScrollContainer は defaultSize の高さのまま、中身をホイールでスクロールする
- 一番外側の Panel の背景を `#00000000`（透明）にすると、ゲームが見える。HUD はこうする

## ゲームから使う

```cpp
canvas::CanvasLayer hud;
hud.loadFile("projects/starter/ui/hud.ui.json", &error);
hud.layout(windowSize, catalog, &font);
for (auto& e : hud.update(input, catalog))          // ボタンが押された、値が変わった
  if (e.name == "StartButton") startGame();
hud.number("SpeedSlider");  hud.set("Score", "text", "100");
canvasRenderer.draw({&hud}, catalog, font);         // 3D を描いたあと
```

部品は `name`（Canvas Conductor の名前欄）で探す。
マウスが部品の上にあるときは `wantsMouse()`、文字入力中は `wantsKeyboard()` が true になるので、ゲーム側はその間クリックやキーを使わない。

## サンプル

`projects/starter/ui/hud.ui.json`: プレイ中に出る HUD。速さのスライダー、いつも走るのチェック、名前の入力、はじめの場所へ戻るボタン、UI を隠すボタン。
プレイ中は F3 で出す・隠す、「UI を読み直す」でファイルを直したものをすぐ反映できる。
