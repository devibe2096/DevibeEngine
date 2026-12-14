# Mac で動かす

## はじめの 1 回

1. ターミナルで、C++ の道具（Xcode のコマンドラインツール）を入れる: `xcode-select --install`
2. CMake と Ninja を入れる（Homebrew）: `brew install cmake ninja`
3. このフォルダーを Mac に持ってくる（GitHub から clone するか、フォルダーごとコピー。画像は Git LFS なので、clone のときは `git lfs install` を先に）

## 開く・テスト

| やること | 操作 |
|---|---|
| エディターを開く | `run.command` をダブルクリック（コードが変わったときだけビルド） |
| テスト | `test.command` をダブルクリック |

はじめて `.command` を開くとき「開発元を確認できない」と出たら、右クリック →「開く」で 1 回だけ許可する。
ビルドされたアプリは `build/unix/bin/Release/DevibeSandbox.app`（Dock にアイコンが出る）。

## Windows との違い（作りとして気をつけていること）

- 描画は OpenGL 3.3 Core。Mac は OpenGL 4.1 で止まっているが、3.3 Core はその範囲に入っている。
  Mac に必須の「Core プロファイル＋forward compatible」の指定はしてある（engine/src/platform/window_glfw.cpp）
- これから描画に足すときは、Mac で使えないもの（OpenGL 4.2 以降の機能: コンピュートシェーダー、SSBO、
  バインドレス、デバッグ出力の一部、太さ 1 より太い線）を使わない。使いたくなったら、描画の裏側を
  Metal / SDL3 GPU に差し替える（描画は render::Renderer の裏に閉じ込めてあるので、そこだけで済む）
- 画面の細かい Mac（Retina）では、ウィンドウの大きさと描く画素の数が違う。UI は両方を見て合わせている
- 日本語の文字: Mac ではヒラギノ角ゴシックを使う
- アイコン: Mac ではウィンドウにアイコンを付けられないので、アプリ（.app）のアイコンにしている
  （branding/icon.png から、ビルドのときに sips と iconutil で .icns を作る）
- 黒い窓とログ: .app から開くので黒い窓は出ない。ログはまだファイルに出していない（ターミナルから開くと見える）

## まだ確かめていないこと

このパソコンは Windows なので、Mac でのビルドと起動は、実際の Mac で `run.command` と `test.command` を
1 回ずつ動かして確かめる必要がある。エラーが出たら、`build/last_build.log` を見せてもらえれば直せる。
