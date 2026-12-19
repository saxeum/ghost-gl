# Agent notes for zordak

Universal rules live in `~/.pi/agent/AGENTS.md`; this file is only what is true of this repo.

## Work in Herdr worktrees

Use Herdr worktrees for all work on this project; do not run plain `git worktree add`.

```sh
herdr worktree create --cwd /home/george/soper/principia/ghost-gl \
  --branch <type>/<slug> --base master --label <slug> --no-focus
```

Read the checkout path from `.result.worktree.path` and work there. Inspect them with
`herdr worktree list` and remove them with `herdr worktree remove --workspace <id>`.
The shared checkout at `/home/george/soper/principia/ghost-gl` stays clean on `master`.
