# 育つキャラ（モジュール companion）

LLM でその場で話し、強化学習で行動が育つキャラの部品。育成シムに組み込むための小さなプロトタイプ。
同じ部品の Godot 版が「Kokoro Companion」（`C:\_github\dev\KokoroCompanion`、Diversion 管理）で、
**数値・学び方・セーブの形は両方で同じ**にしてある。

## 動かす

1. Ollama を起動しておく（`ollama list` に `qwen3:8b` があること。なければ `ollama pull qwen3:8b`）。
2. エディターで `projects/starter` の `scenes/companion.scene.json` を開き、Tab でプレイ。
3. 「ようすを見る」（スペースキー）→ ルミが何かする → ボタンか ことばで こたえる、の繰り返し。

- 右上の「LLM つながっています」を押すと、つなぎ直す。Ollama が動いていないときは「かんたん会話」（内蔵の短いセリフ）で同じ流れが動く。
- 「はじめから」で育て直す。セーブは `<プロジェクト>/saves/companion.json`（git には入れない）。
- プレイ中、エディターの HUD（歩く速さなど）は隠す（F3 で出せる）。画面の下 80 ピクセルはエディターのバーのために空けてある。

## ノード

`CompanionStage2D`（育つキャラの舞台）を 1 つ置くだけ。プロパティ:

| プロパティ | 既定 | 意味 |
|---|---|---|
| `companion_name` / `player_name` | ルミ / あなた | キャラの名前（一人称にも使う）/ プレイヤーの呼び方 |
| `use_llm` | true | オフにすると内蔵セリフだけ |
| `endpoint` / `model` | `http://127.0.0.1:11434` / `qwen3:8b` | つなぐ先（この PC の Ollama）とモデル |
| `autosave` / `save_file` | true / `saves/companion.json` | セーブするか / 場所（プロジェクトから） |
| `seed` | 0 | 乱数の種。0 以外にすると毎回同じ育ち方（テスト用） |
| `turn` `phase` `last_action` `last_line` `llm_online` `feedback_count` `memory_count` `trait_*` | – | いまの状態（プレイ中に変わる。インスペクターとテストから読める） |

## しくみ（LLM と強化学習のつながり）

```
ルミが行動を選ぶ（強化学習）→ したことを LLM が自分のことばで話す
        ↑                              ↓
  学ぶ（得点）  ←  プレイヤーの反応（ボタン、または ことば → LLM が調子を −1〜+1 で判定）
        ↓
  性格が動く → 次の LLM への指示（話し方）と、行動の選び方に効く
```

- 得点 = プレイヤーの反応 ＋ 体の都合（疲れているのに動いた −0.3、疲れて休んだ +0.3 など）。
- 性格はプレイヤーの反応だけで動き、関わらないと少しずつ「ふつう（40）」へ戻る。
- 行動の中身（「くつしたを かくした」など）はゲーム側が決め、LLM にはそれを話させるだけ（LLM に中身まで考えさせると、誰が何をしたのかを取り違えた）。
- LLM への指示では、プレイヤーを「相手」と書く（「あなた」と書くと LLM 自身のことと取り違える）。
- ネットへは出ない。つなぐ先は `endpoint` だけ（小さな HTTP クライアント `src/http_stream.cpp`。外のライブラリは足していない）。

## コード（`engine/modules/companion`）

| ファイル | 役目 |
|---|---|
| `companion.h` | まとめ役（画面を持たない）。`nextAction()` `react()` `say()` を呼び、`update()` のあと `takeEvents()` で出来事を受け取る |
| `brain.h` `persona.h` `memory.h` `lines.h` `defs.h` | 学び方・性格・記憶・セリフまわり・数値（Godot 版の `kokoro_*.gd` と 1 対 1） |
| `llm_client.h` | Ollama と別スレッドで話す。待ちの段階と、届いた分のセリフを知らせる |
| `companion_nodes.h` | ノード `CompanionStage2D` と、プレイ中の進行役（`CompanionRunner`） |
| `src/stage_view.cpp` | 見本の画面の描画（図形だけ。画像ファイルなし） |

育成シムから中身だけ使うとき:

```cpp
devibe::companion::Companion c;
c.startLlm("http://127.0.0.1:11434", "qwen3:8b");
c.nextAction();                      // 自分で何かする
c.react(devibe::companion::kPraise); // ほめる（+1）。しかるは kScold
c.say("えらいね");                    // ことばで こたえる（調子が得点になる）
// 毎フレーム:
c.update();
for (const auto& e : c.takeEvents()) { /* セリフ・学び・性格の変化を画面へ */ }
```

## 確かめる（どれも窓を出さない）

```powershell
powershell -File scripts\dev.ps1 test     # 単体テスト companion と、エディター上の sandbox_companion を含む
powershell -File scripts\dev.ps1 console -Commands "open scenes/companion.scene.json; set Scene/Stage autosave false; play; companion wait 10; companion act; companion wait 60; companion say こら！; companion wait 60; companion status; screenshot build\companion.png"
```

`companion wait` は LLM の返事を本当の秒数で待つ（`frames` はゲームの時間を進めるだけなので、LLM の待ちには使えない）。
保存される PNG は半透明の情報を持つので、見るときは不透明にしてから見る（そのまま開くと白っぽく見える）。

## 変えるとき

行動・性格の並びと数値（`defs.cpp`）、学び方（`brain.cpp`）、性格の動き方（`persona.cpp`）、セーブの形（`companion.cpp`）を変えたら、
Godot 版の `addons/kokoro_companion` も同じに直す。行動や性格を足すときは末尾にだけ足す（途中に入れるとセーブがずれる）。

## 分かっている弱いところ

- 小さいモデル（8B）なので、ときどき話がかみ合わない・ていねい語になる・同じ言い回しを繰り返す。
- 文字の入力欄は 1 行で、カーソルは末尾だけ。日本語入力（IME）は窓を出さない確認では試せていない。
- 絵のふちは なめらかにしていない（Godot 版はしている）。
