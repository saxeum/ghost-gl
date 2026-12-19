# Agent notes for zordak

Universal rules live in `~/.config/phlaude/AGENTS.md`; this file is only what is true of this repo.

## Work in Herdr worktrees

Use Herdr worktrees for all work on this project; do not run plain `git worktree add`.

```sh
herdr worktree create --cwd /home/george/soper/principia/zordak \
  --branch <type>/<slug> --base master --label <slug> --no-focus
```

Read the checkout path from `.result.worktree.path` and work there. Inspect them with
`herdr worktree list` and remove them with `herdr worktree remove --workspace <id>`.
The shared checkout at `/home/george/soper/principia/zordak` stays clean on `master`.

## This environment, exactly

Do not guess or generalise about the display stack. Verified on this machine:

- **Arch Linux**, kernel `linux 7.3.6-arch1-1`.
- **GNOME Shell 51.1 on Wayland.** `XDG_SESSION_TYPE=wayland`,
  `WAYLAND_DISPLAY=wayland-0`. `DISPLAY=:0` exists because of **XWayland**; it is
  *not* an X11 session.
- **SDL is `sdl2-compat 2.32.74`** (a shim over **SDL3 3.4.20**). Its runtime
  video drivers are `wayland, x11, KMSDRM, offscreen, dummy, evdev`.
  - **The running app uses the `wayland` driver** (confirmed by probing
    `SDL_GetCurrentVideoDriver()` in the live session). It does not force a
    driver; it inherits GNOME's Wayland session.
  - The `x11` driver is reachable only under **XWayland** — it is a different
    code path from the one the app runs in production. `SDL_VIDEODRIVER=x11`
    and Xvfb harnesses therefore do **not** reproduce the shipping behaviour and
    must not be used as evidence about rendering, input, or frame pacing.
- `SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY=0` is set in `src/app.cpp`, so the window
  is not scaled-to-display; keep that in mind for any coordinate/scale reasoning.

### Choosing a test harness

- **Real Wayland session** (`make run`): the only faithful check of window,
  render, input and present/timing behaviour.
- **`SDL_VIDEODRIVER=offscreen`** (what `make test` uses): fine for pure
  grid/logic assertions, but it has **no compositor and no frame callbacks**, so
  it cannot reproduce present/pacing/timing bugs.
- **Xvfb / `SDL_VIDEODRIVER=x11`**: exercises the XWayland path only. Not the
  shipping path.
- **Nested compositor** (weston/sway headless): acceptable only if the user
  agrees; it still is not the real session.

### Never inject synthetic input into the live session

Do not drive the user's desktop with `xdotool`, `ydotool`, a `uinput` virtual
pointer, or the GNOME RemoteDesktop DBus API to reproduce a bug. It writes into a
**shared session that hosts other agents' panes**, can change persistent user
settings, and has side effects (world-writable sockets, loosened `/dev/uinput`
permissions). If a bug needs real pointer/keyboard input, **ask the user to run
the app and report what they see** — that costs them seconds and is correct.

## Build and test

```sh
make            # build; copies the font next to the executable
make test       # full suite (headless + offscreen)
make run        # open the window in the real Wayland session
```

Tests run with `SDL_VIDEODRIVER=offscreen` (see `CMakeLists.txt`), so they are
display-independent. `zordak_lib` has no SDL/OpenGL dependency.
