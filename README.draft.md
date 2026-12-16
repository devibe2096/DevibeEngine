# Devibe Engine

[日本語](#日本語) | [English](#english)

---

<a id="日本語"></a>

## 日本語

自作のゲームエンジンと、そのエディターです。C++ で書いています。

- 3D の場面をエディターで作れます。ブロックや立ち絵、光を置き、ドラッグで動かします
- Tab キーでプレイモードに切り替えて、作った場面の中を歩いて試せます（コントローラーも使えます）
- 場面は JSON で保存でき、glTF や CSV に書き出して他のエンジンでも開けます

### スクリーンショット

エディターの画面：

![エディターの画面](docs/images/editor.png)

プレイモード（Tab で切り替え）：

![プレイモード](docs/images/play-mode.png)

### 使い方

Windows での手順です。

1. このリポジトリを取得します。CMake と C++ のコンパイラーが必要です（CMake 3.25 以上、C++20）。
2. `run.bat` をダブルクリックします。コードが exe より新しいときは先にビルドしてから、エディターを開きます。初回はライブラリのダウンロードとビルドで数分かかります。
3. 起動するとスプラッシュのあとにプロジェクトの一覧が出ます。試すだけなら、見本の `projects/starter` を「開く…」で選んでください。
4. 自動テストは `test.bat` をダブルクリックします（メモリ検査つきのテストも走ります）。

Mac 向けには `run.command` と `test.command` があります（手順は [docs/mac.md](docs/mac.md)）。
操作や機能の詳しい説明は、既存の [README.md](README.md) と `docs/` にあります。

### 使った技術

- 言語・ビルド: C++20 / CMake（Windows 向けの起動・テストは PowerShell スクリプト）
- 描画: OpenGL
- ウィンドウ・入力: GLFW 3.4
- コントローラー: SDL3 3.4.22（ゲームパッド部分のみ）
- 画面（エディター）: Dear ImGui 1.93.1（docking 版）、ImGuizmo
- 数学: GLM 1.0.3
- ファイル形式・画像: nlohmann/json 3.12.0、stb
- 音: miniaudio 0.11.26
- 作り: データ指向の ECS（エンティティ＋部品）。機能は外せるモジュールに分けています
- 品質: CTest による自動テスト、AddressSanitizer によるメモリ検査

ライブラリはビルド時に自動でダウンロードされ、バージョンは固定しています。

---

<a id="english"></a>

## English

[日本語](#日本語) | [English](#english)

A game engine and editor written from scratch in C++.

- Build 3D scenes in the editor: place blocks, paper-doll characters and lights, and move them by dragging
- Press Tab to switch to play mode and walk around the scene you built (gamepads are supported)
- Scenes are saved as JSON and can be exported to glTF or CSV to open in other engines

### Screenshots

The editor:

![Editor](docs/images/editor.png)

Play mode (toggle with Tab):

![Play mode](docs/images/play-mode.png)

### How to use

Steps for Windows.

1. Clone this repository. You need CMake (3.25 or newer) and a C++20 compiler.
2. Double-click `run.bat`. If the code is newer than the executable, it builds first and then opens the editor. The first run takes a few minutes to download and build the libraries.
3. After the splash screen, a list of projects appears. To just try it out, choose "Open..." and pick the sample `projects/starter`.
4. To run the automated tests, double-click `test.bat` (this includes a run with a memory checker).

On Mac, use `run.command` and `test.command` (see [docs/mac.md](docs/mac.md)).
For details on controls and features, see the existing [README.md](README.md) (in Japanese) and `docs/`.

### Technologies used

- Language / build: C++20, CMake (PowerShell scripts for launching and testing on Windows)
- Rendering: OpenGL
- Window and input: GLFW 3.4
- Gamepads: SDL3 3.4.22 (gamepad part only)
- Editor UI: Dear ImGui 1.93.1 (docking branch), ImGuizmo
- Math: GLM 1.0.3
- File formats / images: nlohmann/json 3.12.0, stb
- Audio: miniaudio 0.11.26
- Design: data-oriented ECS (entities + components); features are split into removable modules
- Quality: automated tests with CTest, memory checking with AddressSanitizer

Libraries are downloaded automatically at build time, with pinned versions.
