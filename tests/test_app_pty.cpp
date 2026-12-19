#include "app.hpp"

#include <SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

struct Rgb {
  int r = 0;
  int g = 0;
  int b = 0;
  friend bool operator==(const Rgb&, const Rgb&) = default;
};

Rgb pixel_at(const std::vector<std::uint8_t>& rgb, int width, int x, int y) {
  const auto index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)) *
                     3;
  return Rgb{rgb[index], rgb[index + 1], rgb[index + 2]};
}

int cell_ink(const std::vector<std::uint8_t>& rgb, int width, int height, int col, int row,
             int cell_w, int cell_h, Rgb background) {
  const int x0 = col * cell_w;
  const int y0 = row * cell_h;
  int count = 0;
  for (int y = y0; y < y0 + cell_h && y < height; ++y) {
    for (int x = x0; x < x0 + cell_w && x < width; ++x) {
      if (!(pixel_at(rgb, width, x, y) == background)) {
        ++count;
      }
    }
  }
  return count;
}

bool pump_until(zordak::App& app, bool watch, const char* label,
                bool (*predicate)(const zordak::App&), std::vector<std::uint8_t>& rgb, int& width,
                int& height, std::string& error, int timeout_ms = 3000) {
  (void)watch;
  (void)label;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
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
    if (!app.read_pixels(rgb, width, height, error)) {
      return false;
    }
    app.present();
    if (predicate(app)) {
      return true;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      error = std::string("timeout waiting for ") + label;
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

bool has_text(const zordak::App& app, const char* needle) {
  return app.terminal_text().find(needle) != std::string::npos;
}

bool init_app(zordak::App& app, std::vector<std::string> command, std::string& error) {
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = true;
  options.command = std::move(command);
  return app.init(options, error);
}

void test_pty_output_rendered() {
  zordak::App app;
  std::string error;
  if (!init_app(app, {"/bin/sh", "-c", "printf 'hello from pty'"}, error)) {
    std::fprintf(stderr, "app init failed: %s\n", error.c_str());
    ++failures;
    return;
  }
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  const bool got_text = pump_until(
      app, false, "PTY output", [](const zordak::App& a) { return has_text(a, "hello from pty"); },
      rgb, width, height, error);
  expect(got_text, "PTY output appears in terminal text");
  if (!got_text) {
    std::fprintf(stderr, "pump error: %s\n", error.c_str());
  }
  expect(width > 0 && height > 0, "rendered frame has size");
  // The first cell should contain the glyph 'h' over the default background.
  const Rgb background = pixel_at(rgb, width, 0, 0);
  expect(cell_ink(rgb, width, height, 0, 0, app.cell_width(), app.cell_height(), background) > 0,
         "PTY output glyph pixels are rendered");

  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (!app.should_close() && std::chrono::steady_clock::now() < deadline) {
    if (!app.update(error)) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  expect(app.should_close(), "app reports should_close after child exit and EOF");
  expect(app.window_title() == "zordak - 30 px", "default title before OSC title change");
  app.shutdown();
}

void test_osc_title_and_bell() {
  zordak::App app;
  std::string error;
  if (!init_app(app, {"/bin/sh", "-c", "printf '\\033]0;pty title\\007'; printf '\\007bell'"},
                error)) {
    std::fprintf(stderr, "app init failed: %s\n", error.c_str());
    ++failures;
    return;
  }
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  const bool got = pump_until(
      app, false, "title and bell",
      [](const zordak::App& a) {
        return a.window_title() == "pty title - 30 px" && has_text(a, "bell");
      },
      rgb, width, height, error);
  expect(got, "OSC title and bell output processed");
  expect(app.window_title() == "pty title - 30 px", "window title updated by OSC 0");
  expect(app.bell_count() == 1, "bell callback counted");
  app.shutdown();
}

void test_dsr_reply_reaches_pty() {
  zordak::App app;
  std::string error;
  const std::vector<std::string> command{"/bin/sh", "-c",
                                         "stty -icanon -echo min 1 time 0; printf '\\033[6n'; "
                                         "reply=$(dd bs=1 count=6 2>/dev/null | od -An -tx1); "
                                         "printf 'GOT:%s' \"$reply\""};
  if (!init_app(app, command, error)) {
    std::fprintf(stderr, "app init failed: %s\n", error.c_str());
    ++failures;
    return;
  }
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  const bool got = pump_until(
      app, false, "DSR reply", [](const zordak::App& a) { return has_text(a, "GOT:"); }, rgb, width,
      height, error);
  expect(got, "DSR reply reaches the child PTY");
  if (!got) {
    std::fprintf(stderr, "pump error: %s; text=%s\n", error.c_str(), app.terminal_text().c_str());
  }
  const std::string text = app.terminal_text();
  expect(text.find("1b 5b 31 3b 31 52") != std::string::npos,
         "DSR reply is cursor position report ESC[1;1R");
  app.shutdown();
}

}  // namespace

int main() {
  test_pty_output_rendered();
  test_osc_title_and_bell();
  test_dsr_reply_reaches_pty();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all PTY app tests passed\n");
  return 0;
}
