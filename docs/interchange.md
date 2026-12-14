# 他のエンジンへ渡す（データの受け渡し）

Devibe Engine のシーンや数値は、エンジン専用でない普通の形式で、部品ごとに書き出せる。
編集画面の「他のエンジンへ渡す」→「書き出す」で `exports/<シーン名>/` に次ができる。

| ファイル | 中身 | 形式 | 開けるもの |
|---|---|---|---|
| scene.gltf | シーン全体（地面・置いた物・色・絵） | glTF 2.0（1ファイルに全部入り） | Godot / Unity（glTFast）/ Unreal / Blender / three.js |
| selected.gltf | 選んでいる物だけ | glTF 2.0 | 同上 |
| parts/*.gltf | 置ける物を1つずつ（原点に置いた部品） | glTF 2.0 | 同上 |
| objects.csv | 置いた物の一覧（種類・場所・向き・大きさ・色） | CSV | Excel / スプレッドシート / どのエンジンでも読める |
| parameters.json | カメラ・速さ・マス目の数値 | JSON（説明書: schemas/parameters.schema.json） | どこでも |

## 決まりごと

- 単位はメートルと度。Y が上、右手系（glTF・Godot と同じ）
- 物の「立っている点」は底の中心（場所 = 置いた点）
- 紙の人・木は、四角い板に絵を貼ったもの（透明部分は切り抜き、両面）。Devibe ではいつもカメラの方を向くので、
  他のエンジンでも同じにしたいときはビルボード設定にする（`extras.devibe.billboard = true` が目印）
- glTF の各ノードには `extras.devibe` に種類などが入る（説明書: schemas/gltf-extras.schema.json）。
  Godot では読み込むとノードのメタデータ `extras` になる

## 読み戻し

「読み込む」で exports フォルダの .gltf / .csv / .json を選ぶ。
- .gltf / .csv: 置いた物を入れ替える（Ctrl+Z で戻せる）。他のツールで動かした場所・向き・大きさはそのまま使う。
  `extras.devibe.kind` の無い物（他のツールで足した照明など）は飛ばして数を知らせる
- .json: 数値だけ入れ替える。書いていない数値は今のまま

## 確かめていること（自動テスト）

- `interchange` テスト: glTF の形式チェック、glTF / CSV / 数値の往復、他ツールで動かした物の読み戻し、壊れたファイル、Excel 形式の CSV、三角形の表裏
- `sandbox_export` テスト: 実際のエディタで書き出し → 読み戻して同じになるか
- Godot 4.8 で scene.gltf を読み込み、物の数・種類（extras）・絵・材質が全部読めることを確認済み（2026-12-15）
