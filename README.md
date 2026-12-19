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
- FreeType development files (`libfreetype-dev` on Ubuntu/Debian)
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
make test        # build and run the whole suite (headless + offscreen)
make inspect SUITE=render   # run one visual suite on screen (render/input/layout/session)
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

## Font quality

Rasterisation quality is measured rather than eyeballed. `make metrics` prints a
report for the shipped faces: per-face metrics, ink overflow past the cell box,
atlas packing health, summed glyph coverage, the FreeType loading-mode and
interpreter-version comparisons behind the hinting policy (including the
normalization-free solid/partial ink classification), the gap between sRGB-space
and linear-light coverage blending, and what a cache costs when a frame's working
set does not fit the atlas.

```sh
make metrics FONT=assets/MonofurNerdFontMono-Regular.ttf SIZES=12,16,24,30
make metrics FONT=assets/MonofurNerdFontMono-Regular.ttf SIZES=30 ATLAS=512
```

Bold and Italic siblings are derived from `FONT`; pass `--bold`/`--italic` to
override. `--json <path>` emits the same numbers machine-readably. On this tree
at 30 px the report shows five things worth knowing:

- **Cross-face metrics.** The face table compares each style against Regular,
  which is the face the grid pitch is measured from. Italic reports a taller
  line height and higher ascender (32/26 vs 30/25 at 30 px), so it is flagged as
  diverging and a mixed-style row can shift an italic glyph against the grid.

- **Hinting policy.** Glyphs are rasterised with an explicit FreeType target,
  `FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL` (grayscale antialiasing with the
  face's native hinter), rather than the bare `FT_LOAD_RENDER` that only happens
  to mean the same thing. The report's "FreeType loading modes" table compares
  the alternatives over printable ASCII; `soft%` is the share of ink pixels at
  partial coverage, so lower is crisper. At 30 px:

  ```
  mode              ink   mean/ink   soft%
  TARGET_NORMAL    9800      166.3   38.0   <- chosen
  TARGET_LIGHT     9671      165.0   38.2
  NO_HINTING      10001      159.1   43.3
  TARGET_MONO      6770      255.0    0.0
  FORCE_AUTOHINT   8764      182.2   32.3
  ```

  Hinting sharpens (unhinted stems land off the pixel grid, so `NO_HINTING` is
  softer at every offered size); `TARGET_LIGHT` is not crisper and moves glyph
  heights at some sizes; `TARGET_MONO` thresholds to 1-bit edges and thins the
  strokes; `FORCE_AUTOHINT` is the *opposite* of a fallback — FreeType already
  prefers a native hinter, so forcing the auto-hinter overrides a better hint
  set. The policy is therefore plain `TARGET_NORMAL` at every size, with no
  config key: the size-dependent switch the issue floated had no winner to
  switch to, and the auto-hinter fallback for faces without native hints is
  already what FreeType does. Rasterisation is byte-identical to the previous
  implicit default (`make golden` confirms it), so this pins behaviour rather
  than changing it.

- **Interpreter version.** The other half of the sharpness story. FreeType's
  TrueType interpreter version decides how hard the bytecode hinter grid-fits
  stems, and its default (v40, the modern ClearType-era "natural widths" setting)
  hints conservatively: stems stop short of the pixel grid and much of the ink
  lands at partial coverage, which is the grey fuzz that reads as soft. The older
  v35 grid-fitter is more aggressive and snaps stems onto pixels, so more ink is
  fully solid.

  `make metrics` prints the comparison as a **normalization-free classification of
  ink pixels** — the share that are fully solid, and how much is left partly
  see-through. That is the honest metric; raw edge gradient flatters v35 mainly
  because v35 also draws slightly bolder.

  ```
  raster px   solid ink, v40 -> v35   partial-coverage mass
     12          11.5% -> 33.8%            -17.1 points
     16          15.5% -> 30.8%             -9.6
     20          22.6% -> 31.0%            -10.9
     24          36.3% -> 49.6%             -9.9
     32          46.3% -> 54.5%             -8.1
     40          54.4% -> 65.1%             -7.0
     48          57.8% -> 67.8%             -8.8
     64          68.9% -> 74.3%             -5.3
     80          71.8% -> 77.6%             -4.1
     96          80.5% -> 81.1%             -0.3
    200          87.5% -> 90.3%             -2.2
  ```

  v35 is crisper at every size, but the gain is large through ~80 px raster and
  collapses above it, where the grid-fitter has little left to snap and the
  versions nearly converge on the same bitmap. So the aggressive version covers
  text up to **80 px raster** and FreeType's default is kept for display sizes.
  That threshold matters because "small" depends on display scale: on a 2x HiDPI
  panel the 20-40 px zoom levels the app opens at rasterise at 40-80 px, at the
  top of the aggressive range, while on a 1x panel the same zooms are well inside
  it.

  ASCII advances are identical between the two versions at every size (asserted in
  the tests), so the monospace grid does not move, and cell overflow is unchanged —
  this does not disturb the #53 containment invariant. Fidelity against a
  supersampled unhinted reference is a wash, with the two versions trading small
  wins by size, so this is a rendering-quality call rather than an accuracy one.
  Only faces carrying TrueType bytecode are affected; MonofurNerdFontMono has
  `fpgm`/`prep`/`cvt`, so it applies. One threshold, no config key: the same size
  always renders the same way, and pinning the version explicitly also removes a
  silent dependency on FreeType's changing default.

- **Blending space.** Glyph coverage is a linear-light quantity, so it must be
  blended in linear light: the renderer asks for an sRGB framebuffer and decodes
  vertex colours in the fragment shader, which makes the fixed-function
  `GL_SRC_ALPHA`/`GL_ONE_MINUS_SRC_ALPHA` blend operate on linear intensities
  (issue #51). Blending the same coverage as an sRGB-space alpha instead is wrong
  by up to 57/255 at mid coverage — that is what the harness's two columns
  measure — and would render antialiased text too light. The two spaces agree at
  zero and full coverage, so solid cells (backgrounds, cursor, decorations) are
  byte-identical either way. See `assets/README.md` for the fallback when no
  sRGB framebuffer is available.
- **Cell containment.** Ink can reach up to 1 px outside its cell for some
  glyphs (`(`, box drawing, Powerline, some icons).
- **Cache effectiveness.** A 2048² atlas holds a large mixed-glyph working set
  with no evictions and warm frames far cheaper than cold; a 512² atlas cannot,
  and every frame re-rasterises from scratch.

The invariants behind those observations are checked by
`zordak_font_quality_tests` (part of `make test`), which asserts *properties*
(packing never collides, ink overhang stays bounded, cell metrics agree across
faces, hinting is crisper than not, small text uses the aggressive interpreter,
warm frames stay cheap) rather than exact coverage values, so a FreeType
or font version bump does not fail the build spuriously.

For deliberate before/after comparisons of a rasterisation change there is a
coverage recording, which is **not** part of `make test`:

```sh
make golden FONT=assets/MonofurNerdFontMono-Regular.ttf MODE=write OUT=/tmp/coverage.txt
# ...make a change...
make golden FONT=assets/MonofurNerdFontMono-Regular.ttf MODE=check OUT=/tmp/coverage.txt
```

It records per-glyph geometry and summed coverage for a fixed codepoint set.
Geometry is compared exactly; coverage within a tolerance, because a hinting or
FreeType change is expected to move it slightly and that should read as a visible
delta rather than a red build. It compares FreeType coverage rather than
framebuffer screenshots, which vary across GPU drivers.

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
  Windows ConPTY). Text rendering has known approximations too, all measurable
  with `make metrics` (see **Font quality**): glyph ink can overhang its cell by
  up to 1 px, and cell metrics come from the Regular face only, so the taller
  Italic face can shift baselines slightly within a mixed-style row. (Coverage
  blending is correct in linear light when the platform hands us an sRGB
  framebuffer; on one that does not, the renderer falls back to the old
  sRGB-space blend and says so on stderr.)

## Layout

```
CMakeLists.txt              zordak_lib + zordak + tests
assets/MonofurNerdFontMono-{Regular,Bold,Italic}.ttf  fonts loaded at runtime
assets/Monofur-LICENSE.txt  monofur freeware license text
assets/README.md            font attribution, fallback chain, shaping scope
include/zordak/text.hpp     FreeType metrics, dynamic GlyphCache
tools/font_metrics.cpp      headless font-quality metrics report (make metrics)
tools/font_quality_golden.cpp  on-demand glyph coverage recording (make golden)
tests/font_quality.hpp      shared measurement helpers for both of the above
include/zordak/zoom.hpp     discrete zoom steps
include/zordak/terminal.hpp RAII libghostty-vt terminal + render state wrapper
include/zordak/terminal_frame.hpp renderer-ready grid model with resolved colors
src/text.cpp                FreeType metrics, GlyphCache, atlas packing/eviction
src/zoom.cpp                zoom levels
src/terminal.cpp            libghostty-vt C API isolation
src/terminal_frame.cpp      snapshot -> TerminalFrame conversion
src/pty.hpp / src/pty.cpp   POSIX PTY spawn, nonblocking I/O, resize, reaping
src/config.hpp / src/config.cpp user config.toml loader (theme fg/bg)
src/input.hpp / src/input.cpp SDL keyboard/text/mouse event mapping
src/gl.hpp / src/gl.cpp     runtime loader for the GL functions used
src/app.hpp / src/app.cpp   SDL window, terminal grid rendering, input, draw loop
src/main.cpp                CLI flag parsing and main loop
tests/harness.hpp           shared test helpers (App setup, pump, pixel probes)
tests/test_terminal.cpp     headless: libghostty-vt wrapper + snapshots
tests/test_frame.cpp        headless: snapshot -> frame conversion
tests/test_glyph_cache.cpp  headless: glyph cache, faces, eviction
tests/test_pty.cpp          headless: PTY spawn/read/write/resize/status
tests/test_input.cpp        offscreen: key/mouse/focus encoding into a PTY child
tests/test_render.cpp       offscreen: grid/glyph/style/cursor pixel checks,
                            mid-coverage gamma-correct blending
tests/test_layout.cpp       offscreen: resize reflow, zoom, scrollback, winsize
tests/test_session.cpp      offscreen: PTY output, DSR, paste, OSC 52, config
tests/test_cli.cpp          end-to-end: runs the built ./zordak binary
```

`zordak_lib` has no SDL or OpenGL dependency (it uses FreeType on the CPU), so
its tests run headless. `make` copies the font next to the executable; the
program locates it with `SDL_GetBasePath()`. See `assets/README.md` for font
attribution.

The suite is mutation-checked: deliberate bugs (wrong paste mode, dropped
Kitty-protocol sync, unhighlighted selection, removed 1x1 grid clamp, and so on)
each make at least one test fail.
