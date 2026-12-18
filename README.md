# ghost-gl

An OpenGL terminal emulator built on **libghostty-vt** (C++20 / SDL2 / FreeType /
OpenGL). Ghostty owns the terminal state (parsing, grid, scrollback, reflow,
styles, modes, input encoding); ghost-gl will own the PTY, window, OpenGL
renderer, and the user interface around it.

> **Current status:** this repository starts from the [`zoom-gl`](https://github.com/saxeum/zoom-gl)
> baseline (an OpenGL specimen viewer with FreeType + zoom). The terminal
> integration is tracked in the GitHub epics and issues on this repository.

## Requirements

- CMake >= 3.20, a C++20 compiler (GCC or Clang), `make`, `pkg-config`
- SDL2 development files (`libsdl2-dev libgl1-mesa-dev pkg-config` on Ubuntu/Debian)
- FreeType development files and libpng (for atlas/specimen test tools)
  (`libfreetype-dev libpng-dev` on Ubuntu/Debian)
- `clang-format` and `clang-tidy` for `make format` / `make lint`

## Usage

```sh
make             # configure + build
make run         # open the window (logs SDL events; LOG_EVENTS=0 make run silences)
make test        # headless tests + atlas/specimen dump checks
make event-test  # synthetic SDL event + framebuffer test (offscreen)
make watch-events # same synthetic event test visibly (WATCH_DELAY_MS=100 default)
make atlas       # write build/atlas_<SIZE>.png (default SIZE=120)
make specimen    # write build/specimen_<SPECIMEN_SIZE>.png (default 40)
make format
make lint
make clean
```

Current baseline controls (specimen viewer, to be replaced by terminal input):

- **Ctrl + mouse wheel** — zoom in/out through discrete sizes (12–200 px)
- **Mouse wheel** — pan vertically; **Shift + mouse wheel** — pan horizontally
- **Arrow keys** — pan; **Ctrl+0** — reset zoom to 40 px and recenter
- **Esc** or **Ctrl+Q** — quit

Event logging: `make run` passes `--log-events` by default; run `./build/ghost_gl`
without the flag for normal silent use, or `LOG_EVENTS=0 make run`.

Useful overrides: `BUILD_TYPE=Release`, `BUILD_DIR=build-release`,
`WARNINGS_AS_ERRORS=ON`, `LOG_EVENTS=0`, `WATCH_DELAY_MS=250`.

## Layout

```
CMakeLists.txt              ghost_gl_lib + ghost_gl + tests/tools
assets/MonofurNerdFontMono-Regular.ttf  font loaded at runtime
include/ghost_gl/text.hpp    FreeType atlas + textured mesh API
include/ghost_gl/specimen.hpp shared specimen text
include/ghost_gl/zoom.hpp    pure zoom-step and pan-clamping helpers
src/text.cpp                glyph baking, shelf packing, layout, UVs
src/zoom.cpp                zoom levels, pan clamp, center preservation
src/gl.hpp / src/gl.cpp     runtime loader for the GL functions used
src/app.hpp / src/app.cpp   SDL window, input, camera, texture + VBO, draw loop
src/main.cpp                CLI flag parsing and main loop
tests/test_text.cpp         headless atlas + geometry assertions
tests/test_zoom.cpp         headless zoom step/clamp/center tests
tests/test_window.cpp       synthetic events + glReadPixels screen checks
tests/test_atlas.cpp        CLI: dumps the full atlas to PNG
tests/test_atlas_image.cpp  CLI: reads the dumped PNG back and verifies it
tests/test_specimen.cpp     CLI: renders the laid-out specimen sheet to PNG
```

`ghost_gl_lib` has no SDL or OpenGL dependency (it uses FreeType on the CPU), so
its tests run headless. `make` copies the font next to the executable; the
program locates it with `SDL_GetBasePath()`. See `assets/README.md` for font
attribution.
