# コリジョン（当たり判定）

モジュール `collision`。考え方は **Unreal Engine と同じ**です（チャンネル・応答・プリセット・Collision Enabled・Overlap / Hit イベント）。
3D と 2D で同じ仕組みを使います（2D の形は 2D だけの世界にいて、3D の形とは当たりません）。

## 考え方

| 言葉 | 意味 |
|---|---|
| チャンネル | 形の種類。オブジェクト用（WorldStatic・WorldDynamic・Pawn・PhysicsBody・Vehicle・Destructible）と、トレース用（Visibility・Camera）。プロジェクトで足せる |
| 応答 | 相手のチャンネルごとに **Ignore（無視）／Overlap（重なる）／Block（止める）** |
| 2 つの形の間 | **弱いほうの応答が勝つ**。両方が Block のときだけ止まる。片方が Ignore なら何も起きない |
| Collision Enabled | No Collision（当たらない）／Query Only（トレース・重なり・キャラクターの移動）／Physics Only／Collision Enabled（両方） |
| プリセット | 応答などをまとめて名前を付けたもの。**なるべくプリセットだけで管理する**。作ったプリセットには「何に使うか」を必ず書く |
| Custom | プリセットを使わず、そのノードだけ手で決める。Custom に切り替えると、それまでのプリセットの値から始まる |

剛体の物理（転がる・積み上がる）はまだありません。そのため **Physics Only は今は何にも当たりません**（将来の物理用に取ってあります）。

### はじめからあるプリセット

| 名前 | 何に使うか |
|---|---|
| NoCollision | 当たり判定なし。飾りや遠くの物に（いちばん軽い） |
| BlockAll / BlockAllDynamic | 動かない物 / 動く物。すべてを止める |
| OverlapAll / OverlapAllDynamic | 動かない物 / 動く物。何も止めず、重なりだけ知らせる |
| IgnoreOnlyPawn | キャラクターと乗り物だけすり抜け、ほかは止める |
| OverlapOnlyPawn | キャラクターと乗り物とは重なりだけ、ほかは止める |
| Pawn | キャラクター。すべてに止められる（視線のトレースは通す） |
| Spectator / CharacterMesh | 見るだけのキャラクター / キャラクターの見た目用 |
| PhysicsActor / Destructible / Vehicle | 物理で動く物 / 壊せる物 / 乗り物 |
| InvisibleWall / InvisibleWallDynamic | 見えない壁。止めるが、視線のトレースは通す |
| Trigger | 入った・出たを知らせるだけ |

## 使い方（エディター）

1. 当たり判定を付けたいノードを選び、「+ 追加」→「コリジョン」から形を足す（そのノードの子になる）。
   - 3D: **ボックスコリジョン**（BoxCollision3D）・**スフィアコリジョン**（SphereCollision3D）・**カプセルコリジョン**（CapsuleCollision3D）
   - 2D: BoxCollision2D・CircleCollision2D・CapsuleCollision2D
2. インスペクターの「プリセット」を選ぶ（例: 見えない壁は `InvisibleWall`、入ったら反応する範囲は `Trigger`）。
   下の「コリジョンの応答」に、相手のチャンネルごとの応答が表で出る（プリセットのときは灰色）。
3. 手で決めたいときは「Custom にして手で決める」。表の丸を押して応答を変える。

形のノードは、Unreal のコリジョンコンポーネントと同じ扱いです。**親ノードが持ち主（アクター）**で、同じ持ち主の形どうしは当たりません。

置いた物（ブロック・球・坂など）は、**その形のままの当たり判定を自分で持っています**（プリセットは `BlockAll`）。
プレイヤーは `Pawn`、紙の人と木は `NoCollision`（インスペクターで `BlockAll` にすると、ぶつかる木になります）。

### 見えるようにする

ビューの左上「表示」→「コリジョン（当たり判定）」で、形が線で出ます（プレイ中も出ます）。選んだ形はいつも黄色で出ます。

| 色 | 意味 |
|---|---|
| ピンク | 何かを止める（Block がある） |
| 緑 | 止めない（重なりだけ・トリガー） |
| 水色 | キャラクター（Pawn） |
| 灰色 | No Collision |
| 黄色 | 選んでいる形 |

### プロジェクトのチャンネルとプリセット

「編集」→「プロジェクト設定」→「コリジョン（チャンネルとプリセット）」。
足したチャンネルとプリセットは、プロジェクトの `collision.json` に保存されます。はじめからあるプリセットは変えられません（「複製して編集」で別の名前のものを作ります）。

## プレイ中に起きること

- プレイヤーは、Block で応える形（見えない壁など）に**止められ、壁に沿ってすべります**。
  ブロックや坂は今までどおり「歩ける地形」の決まり（低い段は上れる、高い壁は通れない）で動きます。
- 重なり始め・重なり終わりで **BeginOverlap / EndOverlap** が出ます（両方の形で「Overlap イベント」がオンのとき）。Unreal と同じく、Overlap には位置がありません。
- ぶつかって止まったときは **Hit** が出ます（どちらかの形で「Hit イベント」がオンのとき）。当たった位置と面の向きが付きます。
- イベントは下のメッセージと `logs/devibe.log` に `[Collision] BeginOverlap: Scene/Zone <- Scene/Player` の形で出ます。
  スクリプトはまだないので、ゲームのコードからは `collision::World::step()` の結果を使います。

## コードから使う（C++）

```cpp
#include "devibe/collision/collision.h"
using namespace devibe::collision;

SceneCollision sc;
sc.sync(tree);                 // ノードの木から形を作る（毎フレーム呼ぶ）
World& world = sc.world();

// LineTrace（当たった位置・面の向き・距離が分かる）
if (auto hit = world.lineTrace(from, to, Query::onChannel(Visibility, 自分のアクター))) { hit->impactPoint; hit->normal; }
// 重なりも順に知りたいとき
auto hits = world.lineTraceMulti(from, to, Query::onChannel(Camera));
// 形を動かして調べる（Sweep）、その場所にある物（Overlap）
auto swept = world.sweep(Shape::sphere(0.5f), glm::mat3{1.0f}, from, to, Query::likePreset(*Settings::project().preset("Pawn")));
auto inside = world.overlap(Shape::box({1, 1, 1}), Pose{center}, Query::onChannel(Visibility));
// キャラクターを動かす（壁に沿ってすべる）
World::MoveResult moved = world.moveAndSlide(bodyId, delta);
// イベント
std::vector<Event> events;
world.step(events);            // BeginOverlap / EndOverlap / Hit
```

タグ（インスペクターの「タグ」、`,` で区切る）は `Body::hasTag("enemy")` で見分けに使えます。

## コンソール（ウィンドウなしの確認用）

| コマンド | すること |
|---|---|
| `collision` | 当たり判定の形の数 |
| `collision show on` / `off` | ビューに形を出す・やめる |
| `trace X0 Y0 Z0 X1 Y1 Z1 [チャンネル]` | 線を飛ばして何に当たるか（チャンネルを省くと Visibility）。2D は `trace2d`（Z は 0） |
| `player X Y Z` | プレイ中、プレイヤーをそこへ動かす（途中の壁には止められる） |
| `events` | このプレイで起きたイベントの一覧 |
| `expect trace ... チャンネル パス` | そのノードに当たらなければ失敗（当たらないはずなら `none`） |
| `expect overlap A B [false]` | 2 つのノードの形が重なっていなければ（いれば）失敗 |
| `expect event 文字...` | その文字を全部含むイベントが起きていなければ失敗 |
| `expect near パス X Y Z 距離` | ノードがその場所から距離以内にいなければ失敗 |

## しくみ（コードを読む人向け）

```
engine/modules/collision/
  include/devibe/collision/collision.h   全部の入口（設定・形・ワールド・ノード）
  src/shapes.cpp     形と形の距離（GJK）・めり込みの抜け方・レイ・形を動かす判定（少しずつ進める方法）
  src/settings.cpp   チャンネル・プリセット・collision.json
  src/world.cpp      トレース・スイープ・重なり・moveAndSlide・イベント
  src/nodes.cpp      ノードの種類と、ノードの木から形を作る SceneCollision
sandbox/collision_editor.cpp   インスペクターの応答の表と、プロジェクト設定の画面
tests/test_collision.cpp       単体テスト（GPU なし）
```

- 形は「芯＋丸み」で持ちます（球＝点＋半径、カプセル＝線＋半径、箱＝箱）。離れているときの距離は芯どうしを GJK で測るので、球・カプセルは正確です。
- めり込んでいるときは、両方の形の軸などの候補の向きの中で、いちばん短く抜けられる向きを選びます（箱どうしは正確、ほかは近い値。その向きに動かせば必ず離れます）。
- 2D の形は Z = 0 の平面にある 3D の形として同じ計算を使います。抜ける向きは平面から出ません。
