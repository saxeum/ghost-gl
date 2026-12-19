# Milestone 1 — libghostty-vt foundation

Started 2026-12-19. Tracks Epic 1 (#1): get `libghostty-vt` pinned and callable from
CMake/CI before any renderer or PTY work starts.

## First deliverable (testable today)

**#6 — Add pinned libghostty-vt build dependency.**

A branch/PR that changes no existing zordak behavior but makes a clean checkout
configure and build with libghostty-vt pinned, plus a headless smoke test that
creates and frees a terminal.

### Pins verified before coding

| Item | Pin | Notes |
| --- | --- | --- |
| libghostty-vt source | `vt-1.1.0` | https://release.files.ghostty.org/libghostty-vt/1.1.0/libghostty-vt-1.1.0.tar.gz |
| Source SHA256 | `e6bc7f1299b57c74c61fbf8d8a05cc102974d0a848731dae568bb7a362eee570` | matches issue #6 candidate and downloaded tarball |
| Zig (from `build.zig.zon`) | `minimum_zig_version = "0.17.0"` | major/minor must match 0.17; patch may be newer |
| Zig 0.17.0 CI tarball | `zig-x86_64-linux-0.17.0.tar.xz` SHA256 `1cbe9df9f27e6b78d14ccbca43b6703a404ef79ef1c463de901d7f088d4e2026` | pinned download in CI |

### Acceptance / how the human tests it

From a clean checkout of the PR branch (README lists the Zig 0.17 prerequisite):

```sh
cmake -S . -B build -DZORDAK_WARNINGS_AS_ERRORS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Expected: existing 6 tests plus `zordak_vt_smoke` pass. The smoke test calls
`ghostty_terminal_new()` and `ghostty_terminal_free()` via the static
`ghostty-vt-static` target; nothing else in the app links the library yet.

CI: same matrix (g++/clang++, Debug/Release), with pinned Zig 0.17.0 installed.

## Order for the next few hours

Critical path is #6 -> #7 -> #8 -> #9. #11 (POSIX PTY layer) is the fallback and
parallel track because its code does not depend on libghostty-vt.

1. **Hour 0-0:45 — #6 libghostty-vt dependency**
   - Pin tarball/SHA in `FetchContent`; link static `ghostty-vt-static`.
   - Add `tests/test_vt_smoke.cpp` and CI Zig install; document Zig prereq in README.
   - **Decision point at 45 min:** if the Zig/CMake wrapper will not cooperate,
     stop and switch to the fallback (#11) instead of sinking the session.

2. **Hour 0:45-2:15 — #7 `GhosttyTerminal` C++ wrapper + headless tests**
   - RAII wrapper (`GhosttyTerminal`, `GhosttyRenderState`, row/cell access).
   - `tests/test_terminal.cpp`: SGR, cursor movement, alt screen, scrollback,
     plain-text dump, clean destruction.

3. **Hour 2:15-3:45 — #8 `TerminalFrame` from `GhosttyRenderState`**
   - CPU grid model: cell grapheme bytes, width, style flags, resolved RGB,
     cursor state, dirty hints.
   - `tests/test_terminal_frame.cpp`; no OpenGL changes yet.

4. **Hour 3:45-4:30 — start #9** if #8 lands early
   - FreeType cell metrics + grid layout; background/glyph quads can slip to
     the next session.

### Parallel / fallback track

- **#11 POSIX PTY layer** (`src/pty.hpp/.cpp`, `tests/test_pty.cpp`) can run
  alongside Track A despite its ticket dependency on #7: `forkpty`/`openpt`,
  nonblocking drain, partial-write handling, `TIOCSWINSZ` resize, child reaping.
  If #6 blocks, #11 is the guaranteed testable deliverable today:
  `ctest -R pty`.

### Not today

- #9/#10 renderer integration after #8.
- #12+ PTY wiring, input encoders, fonts, zoom.
- PR #21's non-blocking review notes (atlas-width guard, stuck modifiers on
  focus loss, Ctrl+O doc mismatch, CI format/lint step, bundled font license)
  fold into #20 or a small cleanup PR.

## Guardrails

- Work happens on `feat/libghostty-vt-dependency` in its own worktree off
  `master`; primary checkout stays clean on `master`.
- Agents do not merge or close; the human merges `main`.
- A review needs a non-author verifier comment naming the checked SHA.
