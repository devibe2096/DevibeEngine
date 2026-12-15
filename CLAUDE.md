# Devibe Engine: AI が作業するときの決まり

R はエディター（`build\default` の exe）を開いたまま使っていることがある。そのため:

- ビルド・テスト・画面確認は `scripts\dev.ps1 dev / test / screenshot / console` だけを使う（`build\dev` と `build\asan` に書く）。
- `run.bat` と `dev.ps1 build`・`relaunch` は R 用。AI は使わない。R のエディターを閉じない。
- 確認はウィンドウなし（`--hidden` / `--console` / `--run`）で行う。R の画面に窓を出さない。
- コンソールのコマンドと使い方は `docs/background-dev.md`。
