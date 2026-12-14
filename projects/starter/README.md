# このフォルダーについて（Devibe Engine のプロジェクト）

ファイルの種類ごとに置き場所が決まっています。探すときは、その種類のフォルダーだけを見れば足ります。

| フォルダー | 入れるもの |
|---|---|
| scenes/ | シーン（*.scene.json）。main.scene.json がはじめに開く |
| ui/ | 画面の UI（*.ui.json、Canvas Conductor の形式） |
| images/ | 画像（png, jpg …） |
| models/ | 3D モデル（gltf, glb） |
| audio/ | 音（wav, ogg, mp3） |
| scripts/ | ゲームのコード |
| fonts/ | フォント（ttf, otf） |
| data/ | 表や数値（json, csv） |
| input.json | キーとコントローラーの割り当て |
| exports/ | 他のエンジン向けに書き出したもの（git には入れない） |

project.devibe.json がプロジェクトの目印です（名前、はじめに開くシーン）。
