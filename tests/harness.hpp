#pragma once

// Shared helpers for the zordak tests: failure accounting, an App constructed
// with the options tests care about, offscreen frame pumping, framebuffer
// probes, and synthetic SDL events.

#include <SDL.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "app.hpp"

namespace test {

inline int failures = 0;

inline void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

inline void expect_eq(std::string_view actual, std::string_view expected, const char* what) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected \"%.*s\", got \"%.*s\"\n", what,
                 static_cast<int>(expected.size()), expected.data(),
                 static_cast<int>(actual.size()), actual.data());
    ++failures;
  }
}

inline void expect_eq(long long actual, long long expected, const char* what) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %lld, got %lld\n", what, expected, actual);
    ++failures;
  }
}

inline void expect_near(float actual, float expected, const char* what, float tolerance = 0.01f) {
  if (actual < expected - tolerance || actual > expected + tolerance) {
    std::fprintf(stderr, "FAIL %s: expected %g, got %g\n", what, expected, actual);
    ++failures;
  }
}

inline void expect_bytes(std::string_view actual, std::string_view expected, const char* what) {
  if (actual == expected) {
    return;
  }
  std::fprintf(stderr, "FAIL %s: expected", what);
  for (const char ch : expected) std::fprintf(stderr, " %02x", static_cast<unsigned char>(ch));
  std::fprintf(stderr, ", got");
  for (const char ch : actual) std::fprintf(stderr, " %02x", static_cast<unsigned char>(ch));
  std::fprintf(stderr, "\n");
  ++failures;
}

/// Prints a one-line verdict and returns the process exit status.
[[nodiscard]] inline int report(const char* suite) {
  if (failures != 0) {
    std::fprintf(stderr, "%s: %d failure(s)\n", suite, failures);
    return EXIT_FAILURE;
  }
  std::printf("%s: all checks passed\n", suite);
  return EXIT_SUCCESS;
}

/// Window size used by the static (no PTY) rendering tests.
struct AppSpec {
  int width = 800;
  int height = 600;
  /// Command for the PTY child. The default is a placeholder that sleeps, so a
  /// test must set this to something that prints when it wants visible content.
  std::vector<std::string> command = {"/bin/sh", "-c", "sleep 30"};
  bool load_config = false;
  std::string config_path;
  int zoom_px = zordak::kDefaultTerminalFontPx;
};

[[nodiscard]] inline zordak::AppOptions options_for(const AppSpec& spec) {
  zordak::AppOptions options;
  options.window_width = spec.width;
  options.window_height = spec.height;
  options.log_events = false;
  options.command = spec.command;
  options.load_config = spec.load_config;
  options.config_path = spec.config_path;
  options.initial_zoom_px = spec.zoom_px;
  return options;
}

/// Initialises an offscreen App; reports a failure and returns false when init
/// fails, so callers can bail out early.
inline bool init_app(zordak::App& app, const AppSpec& spec, const char* what) {
  std::string error;
  if (app.init(options_for(spec), error)) {
    return true;
  }
  std::fprintf(stderr, "FAIL %s: init failed: %s\n", what, error.c_str());
  ++failures;
  return false;
}

/// SDL event pump: handles pending events, runs app.update(), draws and swaps.
inline bool pump(zordak::App& app, std::string& error) {
  SDL_Event event;
  while (SDL_PollEvent(&event) != 0) {
    if (!app.handle_event(event)) {
      error = "unexpected quit event";
      return false;
    }
  }
  if (!app.update(error)) {
    return false;
  }
  app.draw();
  app.present();
  return true;
}

/// Pumps frames until `done` returns true or the timeout expires.
template <typename Predicate>
bool pump_until(zordak::App& app, Predicate done, std::string& error, const char* what,
                int timeout_ms = 4000) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
    if (!pump(app, error)) {
      return false;
    }
    if (done(app)) {
      return true;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      error = std::string("timeout waiting for ") + what;
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

/// Pumps frames for `budget_ms` of wall clock, giving a PTY child time to
/// respond. Use this when the expected outcome is that nothing arrives.
inline void pump_for(zordak::App& app, int budget_ms, std::string& error) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(budget_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    expect(pump(app, error), "pump frame");
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

/// Pumps until the terminal's plain text contains `needle`.
inline bool pump_until_text(zordak::App& app, std::string_view needle, std::string& error) {
  const std::string label(needle);
  return pump_until(
      app,
      [needle](const zordak::App& a) {
        return a.terminal_text().find(needle) != std::string::npos;
      },
      error, label.c_str());
}

/// Renders one frame without polling SDL events (for already-quiesced states).
inline bool render(zordak::App& app, std::vector<std::uint8_t>& rgb, int& width, int& height,
                   std::string& error) {
  if (!app.update(error)) {
    return false;
  }
  app.draw();
  if (!app.read_pixels(rgb, width, height, error)) {
    return false;
  }
  app.present();
  return true;
}

struct Rgb {
  int r = 0;
  int g = 0;
  int b = 0;
  friend bool operator==(const Rgb&, const Rgb&) = default;
};

[[nodiscard]] inline Rgb pixel_at(const std::vector<std::uint8_t>& rgb, int width, int x, int y) {
  const auto index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)) *
                     3;
  return Rgb{rgb[index], rgb[index + 1], rgb[index + 2]};
}

/// True when every interior pixel of the cell has the same colour, which is
/// reported through `color`. Interior-only so glyph antialiasing at the edges
/// and neighbouring cells cannot poison the check.
[[nodiscard]] inline bool uniform_cell(const std::vector<std::uint8_t>& rgb, int width, int height,
                                       int col, int row, int cell_w, int cell_h, Rgb& color) {
  const int x0 = col * cell_w;
  const int y0 = row * cell_h;
  if (x0 < 0 || y0 < 0 || x0 + cell_w > width || y0 + cell_h > height || cell_w < 8 || cell_h < 8) {
    return false;
  }
  color = pixel_at(rgb, width, x0 + cell_w / 2, y0 + cell_h / 2);
  for (int y = y0 + 3; y < y0 + cell_h - 3; ++y) {
    for (int x = x0 + 3; x < x0 + cell_w - 3; ++x) {
      if (!(pixel_at(rgb, width, x, y) == color)) {
        return false;
      }
    }
  }
  return true;
}

/// Raw pixel bytes of one cell, for comparing two cells' rendering.
[[nodiscard]] inline std::vector<std::uint8_t> cell_bitmap(const std::vector<std::uint8_t>& rgb,
                                                           int width, int col, int row, int cell_w,
                                                           int cell_h) {
  std::vector<std::uint8_t> out;
  out.reserve(static_cast<std::size_t>(cell_w) * static_cast<std::size_t>(cell_h) * 3);
  for (int y = row * cell_h; y < (row + 1) * cell_h; ++y) {
    for (int x = col * cell_w; x < (col + 1) * cell_w; ++x) {
      const Rgb px = pixel_at(rgb, width, x, y);
      out.push_back(static_cast<std::uint8_t>(px.r));
      out.push_back(static_cast<std::uint8_t>(px.g));
      out.push_back(static_cast<std::uint8_t>(px.b));
    }
  }
  return out;
}

/// Number of pixels in a cell that differ from `background`.
[[nodiscard]] inline int cell_ink(const std::vector<std::uint8_t>& rgb, int width, int height,
                                  int col, int row, int cell_w, int cell_h, Rgb background) {
  const int x0 = col * cell_w;
  const int y0 = row * cell_h;
  int count = 0;
  for (int y = y0; y < y0 + cell_h && y < height; ++y) {
    for (int x = x0; x < x0 + cell_w && x < width; ++x) {
      if (!(pixel_at(rgb, width, x, y) == background)) ++count;
    }
  }
  return count;
}

inline void send_event(zordak::App& app, const SDL_Event& event, const char* what) {
  expect(app.handle_event(event), what);
}

inline void send_text(zordak::App& app, const char* text) {
  SDL_Event event{};
  event.type = SDL_TEXTINPUT;
  std::snprintf(event.text.text, sizeof(event.text.text), "%s", text);
  send_event(app, event, "text input handled");
}

inline SDL_KeyboardEvent key_event(SDL_Scancode scancode, SDL_Keycode sym, Uint16 mod = 0,
                                   bool down = true, bool repeat = false) {
  SDL_KeyboardEvent event{};
  event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
  event.keysym.scancode = scancode;
  event.keysym.sym = sym;
  event.keysym.mod = mod;
  event.repeat = repeat ? 1 : 0;
  event.state = down ? SDL_PRESSED : SDL_RELEASED;
  return event;
}

/// Sends a key press followed by its release.
inline void send_key(zordak::App& app, SDL_Scancode scancode, SDL_Keycode sym, Uint16 mod = 0) {
  SDL_Event down{};
  down.key = key_event(scancode, sym, mod);
  send_event(app, down, "keydown handled");
  SDL_Event up{};
  up.key = key_event(scancode, sym, mod, false);
  send_event(app, up, "keyup handled");
}

/// Presses or releases a modifier key (used for Ctrl+wheel / Ctrl+0 chords).
inline void send_modifier(zordak::App& app, SDL_Scancode scancode, SDL_Keycode sym, bool down,
                          Uint16 mod) {
  SDL_Event event{};
  event.key = key_event(scancode, sym, mod, down);
  send_event(app, event, down ? "modifier down handled" : "modifier up handled");
}

inline void send_mouse_button(zordak::App& app, Uint32 type, Uint8 button, int x, int y) {
  SDL_Event event{};
  event.type = type;
  event.button.button = button;
  event.button.x = x;
  event.button.y = y;
  event.button.clicks = 1;
  send_event(app, event, "mouse button handled");
}

/// Sends a mouse motion event. `button_mask` is the SDL button mask held during
/// the move (e.g. `SDL_BUTTON_LMASK` for a drag), matching what SDL reports.
inline void send_mouse_motion(zordak::App& app, int x, int y, Uint32 button_mask = 0) {
  SDL_Event event{};
  event.type = SDL_MOUSEMOTION;
  event.motion.x = x;
  event.motion.y = y;
  event.motion.state = button_mask;
  send_event(app, event, "mouse motion handled");
}

inline void send_wheel(zordak::App& app, int x, int y, int mouse_x = 0, int mouse_y = 0) {
  SDL_Event event{};
  event.type = SDL_MOUSEWHEEL;
  event.wheel.x = x;
  event.wheel.y = y;
  event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
  event.wheel.mouseX = mouse_x;
  event.wheel.mouseY = mouse_y;
  send_event(app, event, "wheel handled");
}

inline void send_focus(zordak::App& app, bool gained) {
  SDL_Event event{};
  event.type = SDL_WINDOWEVENT;
  event.window.event = gained ? SDL_WINDOWEVENT_FOCUS_GAINED : SDL_WINDOWEVENT_FOCUS_LOST;
  send_event(app, event, "focus event handled");
}

/// First line of a multi-line text blob.
[[nodiscard]] inline std::string first_line(const std::string& text) {
  const std::size_t newline = text.find('\n');
  return text.substr(0, newline == std::string::npos ? text.size() : newline);
}

/// The ANSI fixture used by the static rendering tests: coloured text, a blue
/// background run, styles, and a cursor parked on a blank cell (row 5, col 9).
/// Written to the PTY child so the app renders it like any other shell output.
inline constexpr std::string_view kAnsiSample =
    "\x1b[2J\x1b[H"
    "\x1b[1;32mzordak\x1b[0m \x1b[36mterminal grid\x1b[0m\r\n"
    "\x1b[44;97m BLUE BG \x1b[0m plain text\r\n"
    "\x1b[31mred\x1b[0m \x1b[33myellow\x1b[0m \x1b[35mmagenta\x1b[0m\r\n"
    "\x1b[2mfaint\x1b[0m \x1b[4munderline\x1b[0m \x1b[7minverse\x1b[0m\r\n"
    " \x1b[9mstrike\x1b[0m \x1b[8minvisible\x1b[0m \x1b[4:3mcurly\x1b[0m "
    "\x1b[48;2;20;40;60m rgb \x1b[0m\r\n"
    "\x1b[6;10H";

/// A POSIX-quoted `printf` command that makes the PTY child emit `bytes`.
[[nodiscard]] inline std::vector<std::string> printf_command(std::string_view bytes) {
  std::string quoted = "'";
  for (const char ch : bytes) {
    if (ch == '\'') {
      quoted += "'\\''";
    } else {
      quoted.push_back(ch);
    }
  }
  quoted += "'";
  return {"/bin/sh", "-c", "printf %s " + quoted};
}

/// Renders `rows` lines of "lineNN" content followed by a cursor home escape.
[[nodiscard]] inline std::string numbered_lines(int rows, int start = 0) {
  std::string content = "\x1b[2J\x1b[H";
  for (int i = 0; i < rows; ++i) {
    char line[16];
    std::snprintf(line, sizeof(line), "line%02d", start + i);
    if (i != 0) content += "\r\n";
    content += line;
  }
  return content;
}

}  // namespace test
