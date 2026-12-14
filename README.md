# Devibe Engine

自作のゲームエンジン。C++ / OpenGL / Dear ImGui / CMake。

## 動かし方（Windows）

| やりたいこと | 方法 |
|---|---|
| ゲームを起動 | `run.bat` をダブルクリック |
| 自動テスト（メモリ検査つき） | `test.bat` をダブルクリック |
| 自動で歩かせて画面を保存 | `powershell -File scripts\dev.ps1 screenshot` → `build\screenshot.png` |

初回はライブラリのダウンロードとビルドで数分かかります。

### 操作

- WASD / 矢印キー: 移動（2つ同時押しで斜め移動。斜めでも速さは同じ）
- Shift: 走る
- Q / E: カメラを回す
- マウスホイール: ズーム
- F1: 設定パネルの表示切替 / Esc: 終了

## 中身の地図

```
engine/
  include/devibe/core/ecs.h        データ指向の ECS（エンティティ＋部品）
  include/devibe/scene/            カメラ・部品・システム（動きのルール）
  include/devibe/render/renderer.h 描画の窓口（ここより先だけが OpenGL を知っている）
  src/render/gl/                   OpenGL の実装。別の描画方式に替えるときはここだけ差し替え
  src/platform/                    ウィンドウとキーボード（GLFW）
sandbox/main.cpp                   最初の目標のゲーム画面
tests/                             自動テスト（CTest）
```

- `devibe_core`: 画面なしで動く部分（ECS・カメラ計算・移動）。テストはこれだけを使うので GPU なしでも走る。
- `devibe_runtime`: ウィンドウ・描画・ImGui。

## テストの種類

- `ecs` / `movement` / `camera`: 計算のテスト。斜め移動が速くならないこと、W が画面の上方向になること など。
- `sandbox_diagonal_walk`: 本物のゲームを見えないウィンドウで起動し、W+D を1秒押した結果、キャラがちょうど斜めに 5m 進んだか確かめる。
- `asan_catches_memory_bug`（メモリ検査ビルドのみ）: わざとメモリを壊すプログラムを ASan が止められるか確かめる。検査器が効いている証拠。

## 使っているライブラリ（自動ダウンロード、バージョン固定）

GLFW 3.4 / GLM 1.0.3 / Dear ImGui 1.93.1 (docking) / stb
