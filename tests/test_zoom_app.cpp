#include "app.hpp"

#include <SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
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

bool pump_frame(zordak::App& app, std::string& error) {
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

bool pump_until_text(zordak::App& app, std::string_view needle, std::string& error,
                     int timeout_ms = 3000) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    if (!pump_frame(app, error)) {
      return false;
    }
    if (app.terminal_text().find(needle) != std::string::npos) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  error = "timeout waiting for text";
  return false;
}

void send_ctrl(zordak::App& app, bool down) {
  SDL_Event event{};
  event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
  event.key.keysym.scancode = SDL_SCANCODE_LCTRL;
  event.key.keysym.sym = SDLK_LCTRL;
  event.key.keysym.mod = KMOD_LCTRL;
  event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
  expect(app.handle_event(event), "control key event handled");
}

void send_wheel(zordak::App& app, int y) {
  SDL_Event event{};
  event.type = SDL_MOUSEWHEEL;
  event.wheel.y = y;
  event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
  event.wheel.mouseX = 100;
  event.wheel.mouseY = 100;
  expect(app.handle_event(event), "wheel event handled");
}

void send_ctrl_zero(zordak::App& app) {
  SDL_Event event{};
  event.type = SDL_KEYDOWN;
  event.key.keysym.scancode = SDL_SCANCODE_0;
  event.key.keysym.sym = SDLK_0;
  event.key.keysym.mod = KMOD_LCTRL;
  event.key.state = SDL_PRESSED;
  expect(app.handle_event(event), "ctrl+0 handled");
}

void test_zoom_changes_font_grid_and_title() {
  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 1200;
  options.window_height = 800;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;
  std::string error;
  expect(app.init(options, error), "init zoom app");
  if (!error.empty()) {
    std::fprintf(stderr, "zoom app init error: %s\n", error.c_str());
  }
  expect(app.zoom_px() == 30, "default zoom is 30 px");
  expect(app.cell_width() == 15 && app.cell_height() == 30, "default cell metrics 15x30");
  expect(app.grid_cols() == 80 && app.grid_rows() == 26, "default grid 80x26");
  expect(app.window_title() == "zordak - 30 px", "initial title includes zoom");
  app.feed("\x1b[2J\x1b[Hrestored text");
  expect(pump_frame(app, error), "render before zoom");

  send_ctrl(app, true);
  send_wheel(app, 1);
  send_ctrl(app, false);
  expect(app.zoom_px() == 32, "Ctrl+wheel up zooms 30 -> 32 px");
  expect(app.window_title() == "zordak - 32 px", "title updates with zoom");
  expect(pump_frame(app, error), "render after zoom in");
  expect(app.cell_width() == 16 && app.cell_height() == 32, "cell metrics grow with zoom");
  expect(app.grid_cols() == 75 && app.grid_rows() == 25, "grid recomputed at new cell size");
  expect(app.terminal_text().find("restored text") != std::string::npos,
         "terminal content preserved across zoom reflow");

  send_ctrl(app, true);
  send_wheel(app, -1);
  send_ctrl(app, false);
  expect(app.zoom_px() == 28, "Ctrl+wheel down zooms 32 -> 28 px");
  expect(pump_frame(app, error), "render after zoom out");
  expect(app.cell_width() == 14 && app.cell_height() == 28, "cell metrics shrink with zoom");
  expect(app.grid_cols() == 85 && app.grid_rows() == 28, "grid recomputed after zoom out");

  send_ctrl_zero(app);
  expect(app.zoom_px() == 30, "Ctrl+0 resets zoom to default");
  expect(app.window_title() == "zordak - 30 px", "title resets with zoom");
  expect(pump_frame(app, error), "render after zoom reset");
  expect(app.cell_width() == 15 && app.cell_height() == 30, "cell metrics restored");
  expect(app.grid_cols() == 80 && app.grid_rows() == 26, "grid restored");
  app.shutdown();
}

void test_zoom_updates_pty_winsize() {
  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = true;
  options.command = {"/bin/sh", "-c", "sleep 0.5; stty size"};
  std::string error;
  expect(app.init(options, error), "init pty zoom app");
  send_ctrl(app, true);
  send_wheel(app, 1);
  send_ctrl(app, false);
  const bool got = pump_until_text(app, "18 50", error);
  expect(got, "PTY child sees resized winsize after zoom (18 50)");
  if (!got) {
    std::fprintf(stderr, "pty zoom error: %s text=[%s]\n", error.c_str(),
                 app.terminal_text().c_str());
  }
  expect(app.zoom_px() == 32 && app.grid_cols() == 50 && app.grid_rows() == 18,
         "pty zoom grid/cell state matches 32 px metrics");
  app.shutdown();
}

void test_zoom_preserves_scrollback_view() {
  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;
  std::string error;
  expect(app.init(options, error), "init scrollback zoom app");
  std::string content = "\x1b[2J\x1b[H";
  for (int i = 0; i < 50; ++i) {
    char line[16];
    std::snprintf(line, sizeof(line), "line%02d", i);
    if (i != 0) content += "\r\n";
    content += line;
  }
  app.feed(content);
  expect(pump_frame(app, error), "render scrollback content");
  send_wheel(app, 1);
  expect(pump_frame(app, error), "scroll back before zoom");
  const std::string before = app.viewport_text();
  expect(before.find("line") != std::string::npos, "scrolled viewport has text");

  send_ctrl(app, true);
  send_wheel(app, 1);
  send_ctrl(app, false);
  expect(pump_frame(app, error), "render scrolled viewport after zoom");
  expect(app.zoom_px() == 32, "zoom applied while scrolled");
  expect(!app.viewport_text().empty(), "scrollback view still renders after zoom");
  expect(app.viewport_text().find("line") != std::string::npos,
         "scrollback view content remains visible/clamped after zoom");
  app.shutdown();
}

}  // namespace

int main() {
  test_zoom_changes_font_grid_and_title();
  test_zoom_updates_pty_winsize();
  test_zoom_preserves_scrollback_view();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all terminal zoom tests passed\n");
  return 0;
}
