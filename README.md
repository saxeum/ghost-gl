# zordak

An OpenGL terminal emulator built on **libghostty-vt** (C++20 / SDL2 / FreeType /
OpenGL). Ghostty owns the terminal state (parsing, grid, scrollback, reflow,
styles, modes, input encoding); zordak owns the PTY, window, OpenGL renderer,
configuration, and the user interface around it.

> **Current status:** the app spawns the user's shell on a POSIX PTY, renders its
> libghostty-vt terminal state on an OpenGL cell grid (FreeType glyph atlas,
> background runs, styles, and cursor shapes), and encodes keyboard input via
> libghostty-vt's key encoder (including Kitty keyboard protocol). Mouse
> clicks/motion/wheel are forwarded through libghostty-vt's mouse encoder when
> the program enables tracking, otherwise wheel scrolls scrollback; focus
> reporting (mode 1004) is wired too. Drag selection, clipboard copy/paste
> (Ctrl+Shift+C/V) and OSC 52 clipboard callbacks are supported. Glyphs are
> rasterised on demand from a bounded Unicode/grapheme atlas cache (Latin-1,
> combining marks, wide/CJK fallback) instead of fixed ASCII baking, with
> separate Regular/Bold/Italic font faces selected from style flags (no
> HarfBuzz/complex shaping yet; see `assets/README.md`).

## Requirements

- CMake >= 3.20, a C++20 compiler (GCC or Clang), `make`, `pkg-config`
- SDL2 development files (`libsdl2-dev libgl1-mesa-dev pkg-config` on Ubuntu/Debian)
- FreeType development files and libpng (for atlas/specimen test tools)
  (`libfreetype-dev libpng-dev` on Ubuntu/Debian)
- Zig 0.17.0 release (`minimum_zig_version = "0.17.0"` in libghostty-vt
  1.1.0; development snapshots before the release lack builtins it uses).
  `libghostty-vt` 1.1.0 is fetched at configure time by URL + SHA256 and
  built through its CMake wrapper with `zig build`, so Zig must be on `PATH`.
- Linux `libutil`/`forkpty` support (provided by libc6-dev; linked automatically)
- `clang-format` and `clang-tidy` for `make format` / `make lint` (not needed for
  a plain build/test)

## Usage

```sh
make             # configure + build
make run         # open the window (logs SDL events; LOG_EVENTS=0 make run silences)
make test        # headless tests + atlas/specimen dump checks
make event-test  # synthetic SDL event + framebuffer test (offscreen)
make watch-events # same synthetic event test visibly (WATCH_DELAY_MS=250 default)
make watch-keyboard # synthetic keyboard-to-PTY watch run (WATCH_DELAY_MS=250)
make atlas       # write build/atlas_<SIZE>.png (default SIZE=120)
make specimen    # write build/specimen_<SPECIMEN_SIZE>.png (default 40)
make format
make lint
make clean
```

Current app behavior:

- Launches the user's shell (`$SHELL`, passwd fallback, `/bin/sh`) on a PTY and
  displays prompt/output live; window title follows OSC title changes. Window
  resize reflows the grid and updates the PTY winsize (clamped to at least 1x1).
- Keyboard input (typing, Enter/Backspace/Tab/Esc, arrows/Home/End/Page keys,
  Ctrl/Alt/Super combos, UTF-8 text, Kitty keyboard protocol) is encoded through
  libghostty-vt and written to the PTY. Plain Esc and Ctrl+Q go to programs
  (useful for `vim`, `cat`).
- Drag with the left mouse button (when mouse tracking is off) to select text;
  **Ctrl+Shift+C** copies the selection, **Ctrl+Shift+V** pastes (honoring
  bracketed paste; unsafe unbracketed multiline pastes are refused). OSC 52
  clipboard read/write uses the SDL clipboard.
- **Ctrl + mouse wheel** — zoom terminal font in/out through discrete levels
  (28/32/40/…; default 30 px); **Ctrl+0** resets to the default size. Zoom
  recomputes cell metrics, reflows terminal/PTY, and updates the window title.
- **Ctrl+Shift+Q** — quit the app.
- Mouse wheel scrolls the scrollback viewport when mouse tracking is off; on the
  alternate screen with alternate-scroll mode (1007) it sends cursor keys
  (so `less`/`vim` scroll), otherwise tracking apps receive mouse events; focus
  gain/loss is reported when mode 1004 is enabled.
Event logging: `make run` passes `--log-events` by default; run `./build/zordak`
without the flag for normal silent use, or `LOG_EVENTS=0 make run`.

Useful overrides: `BUILD_TYPE=Release`, `BUILD_DIR=build-release`,
`WARNINGS_AS_ERRORS=ON`, `LOG_EVENTS=0`, `WATCH_DELAY_MS=250`.

## Configuration

Optional user config lives at `$XDG_CONFIG_HOME/zordak/config.toml` (default
`~/.config/zordak/config.toml`). It uses a small TOML subset for the theme
(unknown sections/keys are ignored; invalid values log a warning and fall back
to Ghostty defaults):

```toml
[theme]
fg = "#c0caf5" # TokyoNight Storm foreground
bg = "#24283b" # TokyoNight Storm background
```

Colors are `#RRGGBB` strings in single or double quotes. Setting `fg`/`bg`
overrides the terminal default foreground/background (and default cursor color
uses the themed foreground); the ANSI palette comes from libghostty-vt's
defaults.

## Architecture & scope

- **libghostty-vt owns terminal state**: parsing, grid/scrollback/reflow, styles,
  modes, selection/clipboard state, and input mode queries. `src/terminal.cpp`
  is the only file touching its C API; `src/terminal_frame.cpp` converts render
  snapshots into the renderer-ready grid with resolved colors.
- **zordak owns the host**: `src/pty.cpp` (POSIX PTY lifecycle and winsize),
  `src/input.cpp` (SDL → key/mouse event mapping), `src/config.cpp` (theme
  config), `src/text.cpp` (FreeType metrics + bounded glyph atlas cache), and
  `src/app.cpp` (SDL window, event loop, OpenGL grid renderer).
- **Known limits**: no HarfBuzz/complex script shaping yet (combining marks are
  composed per codepoint with fallback glyphs); config themes only default
  foreground/background, not the 256-color palette; no Kitty graphics/images,
  hyperlinks, search, tabs/splits, IME composition UI, scrollbar handle, or
  word/line selection gestures; POSIX hosts only (Linux/macOS headers; no
  Windows ConPTY). Specimen/atlas tools remain for font tooling even though the
  app renders the live terminal.

## Layout

```
CMakeLists.txt              zordak_lib + zordak + tests/tools
assets/MonofurNerdFontMono-{Regular,Bold,Italic}.ttf  fonts loaded at runtime
assets/Monofur-LICENSE.txt  monofur freeware license text
assets/README.md           font attribution, fallback chain, shaping scope
include/zordak/text.hpp    FreeType metrics, dynamic GlyphCache, mesh API
include/zordak/zoom.hpp    discrete zoom steps and pan-clamp helpers
include/zordak/terminal.hpp RAII libghostty-vt terminal + render state wrapper
include/zordak/terminal_frame.hpp renderer-ready grid model with resolved colors
include/zordak/specimen.hpp shared specimen text (atlas/specimen tools)
src/text.cpp                FreeType metrics, GlyphCache, atlas packing/eviction, text layout
src/zoom.cpp                zoom levels, pan clamp, center preservation
src/terminal.cpp            libghostty-vt C API isolation
src/terminal_frame.cpp      snapshot -> TerminalFrame conversion
src/pty.hpp / src/pty.cpp   POSIX PTY spawn, nonblocking I/O, resize, reaping
src/config.hpp / src/config.cpp user config.toml loader (theme fg/bg)
src/input.hpp / src/input.cpp SDL keyboard/text/mouse event mapping
src/gl.hpp / src/gl.cpp     runtime loader for the GL functions used
src/app.hpp / src/app.cpp   SDL window, terminal grid rendering, input, draw loop
src/main.cpp                CLI flag parsing and main loop
tests/test_text.cpp         headless atlas + geometry assertions
tests/test_zoom.cpp         headless zoom step/clamp/center tests
tests/test_terminal.cpp     headless terminal/render-state wrapper tests
tests/test_terminal_frame.cpp headless frame conversion/style/color tests
tests/test_window.cpp       offscreen GL grid, text, cursor pixel checks
tests/test_pty.cpp          PTY spawn/read/write/resize/status tests
tests/test_app_pty.cpp      offscreen app + PTY shell output/title/DSR tests
tests/test_resize.cpp       window resize/reflow, PTY winsize, 1x1 clamp tests
tests/test_keyboard.cpp     SDL key encoding + PTY keyboard integration tests
tests/test_mouse.cpp        scrollback wheel, mouse tracking, focus reporting tests
tests/test_clipboard.cpp    OSC 52, paste modes, selection, copy/paste tests
tests/test_glyph_cache.cpp  dynamic glyph cache, eviction, Unicode render tests
tests/test_zoom_app.cpp      Ctrl+wheel zoom, grid reflow, title, PTY winsize tests
tests/test_config.cpp       config.toml parsing, path resolution, theme render tests
tests/test_atlas.cpp        CLI: dumps the full atlas to PNG
tests/test_atlas_image.cpp  CLI: reads the dumped PNG back and verifies it
tests/test_specimen.cpp     CLI: renders the laid-out specimen sheet to PNG
```

`zordak_lib` has no SDL or OpenGL dependency (it uses FreeType on the CPU), so
its tests run headless. `make` copies the font next to the executable; the
program locates it with `SDL_GetBasePath()`. See `assets/README.md` for font
attribution.

`zordak_vt_smoke` links the pinned static `ghostty-vt-static` target and only
creates and frees a terminal; it is the link check for libghostty-vt.
