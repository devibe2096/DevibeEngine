# Devibe Engine: AI エージェントの決まり

## ブランチごとの作業用コピー（git worktree）

- worktree は DevibeEngine の外（例: `C:\_github\dev\DevibeEngine-companion`）ではなく、DevibeEngine の中の専用フォルダー `DevibeEngine\_worktrees\<名前>` に作る。
  - 例: `git worktree add _worktrees/companion -b feature/companion`
- `_worktrees` は `.gitignore` に入っているので、本体のリポジトリには入らない。
- 作業が main に入ったら、その worktree は `git worktree remove _worktrees/<名前>` で片付ける。
