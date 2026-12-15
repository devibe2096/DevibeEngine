# 入力（操作名で受け取る）

ゲームは「どのキーが押されたか」ではなく、「ジャンプ」「決定」のような**操作名**で入力を受け取る（Godot の Input Map と同じ考え方）。
どのキー・ボタンがどの操作になるかはデータ（プロジェクトの `input.json`）なので、コードを触らずに変えられる。

```cpp
if (actions.pressed("jump")) ...                                   // 押した瞬間
glm::vec2 move = actions.vector("move_left", "move_right", "move_down", "move_up");  // 斜めも同じ速さ
float run = actions.value("run");                                  // スティックやトリガーは 0〜1
```

## はじめから入っている操作

| 操作 | キーボード | コントローラー |
|---|---|---|
| move_left / right / up / down | A D W S・矢印 | 左スティック・十字キー |
| look_left / right / up / down | Q E | 右スティック |
| run | Shift | 左の面ボタン（Xbox の X）・右トリガー |
| grab（ブロックを持つ・置く） | F | 上の面ボタン（Xbox の Y / Switch の X / PS の △） |
| jump | Space | 下の面ボタン（Xbox の A / Switch の B / PS の ×） |
| confirm（決定） | Enter・Space | その機械のいつもの決定ボタン（Xbox・PS は下、Switch は右の A） |
| cancel | Esc・Backspace | その機械のいつものキャンセルボタン |
| menu | Esc | Start（Menu・Options・＋） |

プレイ中の「操作の割り当て」画面で、割り当てを見る・外す（押す）・足す（「押して追加」→ キーかボタンを押す）・保存ができる。
ボタン名は、つながっているコントローラーに合わせて表示が変わる（A / × / B など）。

## コントローラー

SDL3（3.4.22）のゲームパッド機能で、Xbox・PlayStation（DualShock 4 / DualSense）・Switch Pro・Joy-Con などを読む。
ゲーム中の抜き差しにも対応。最大 8 台。ボタンは**位置**で呼ぶ（South = 下、East = 右 …）ので、
Switch の A/B が Xbox と逆の位置にあっても、「決定」だけは機械ごとの習慣に合わせて自動で切り替わる。

## あとから足せるようにしてあるもの

入力の入り口は `InputBackend`（engine/include/devibe/input/actions.h）。今はキーボード（GLFW）と SDL3 の 2 つ。

- **Steam Input**: Steam Input はボタンではなく「操作」を渡してくる仕組み。Steamworks SDK の操作名を
  このエンジンの操作名に合わせ、`InputFrame::overrides["jump"] = 1` のように渡す backend を 1 つ足せばよい
  （テスト `action_backends_can_set_actions_directly` で、この入り口が動くことを確かめている）
- **Nintendo Switch 本体**: 任天堂の開発キット（NintendoSDK）が要るので、まだ作れない。
  本体のコントローラーも同じ「位置で呼ぶボタン」と「Switch 型（決定 = 右）」に当てはめる backend を足せば、ゲーム側はそのまま動く

## 確かめていること

- `input` テスト: キーとボタンが同じ操作になる、機械ごとの決定ボタン、スティックの遊び（デッドゾーン）と斜め、Steam Input 型の入り口、設定ファイルの読み書き、押して追加、同梱の input.json がはじめの割り当てと同じか
- `sandbox_controller`: 本物のゲームに「Switch Pro のふり」をしたコントローラーをつなぎ、スティックで歩く・B でジャンプ・A で決定を確かめる
- 実物のコントローラーでの確認はまだ
