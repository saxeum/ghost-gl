#include "app.hpp"

#include <SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "zordak/terminal.hpp"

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

bool init_static_app(zordak::App& app, int width, int height, std::string& error) {
  zordak::AppOptions options;
  options.window_width = width;
  options.window_height = height;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;
  return app.init(options, error);
}

bool init_pty_app(zordak::App& app, int width, int height, std::vector<std::string> command,
                  std::string& error) {
  zordak::AppOptions options;
  options.window_width = width;
  options.window_height = height;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = true;
  options.command = std::move(command);
  return app.init(options, error);
}

std::string first_line(const std::string& text) {
  const std::size_t newline = text.find('\n');
  return text.substr(0, newline == std::string::npos ? text.size() : newline);
}

void send_mouse_button(zordak::App& app, Uint32 type, Uint8 button, int x, int y) {
  SDL_Event event{};
  event.type = type;
  event.button.button = button;
  event.button.x = x;
  event.button.y = y;
  event.button.clicks = 1;
  expect(app.handle_event(event), "handle mouse button event");
}

void send_wheel(zordak::App& app, int x, int y, int mouse_x, int mouse_y) {
  SDL_Event event{};
  event.type = SDL_MOUSEWHEEL;
  event.wheel.x = x;
  event.wheel.y = y;
  event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
  event.wheel.mouseX = mouse_x;
  event.wheel.mouseY = mouse_y;
  expect(app.handle_event(event), "handle wheel event");
}

void test_terminal_modes_and_focus_encoding() {
  zordak::Terminal terminal(80, 24);
  expect(!terminal.mouse_tracking_enabled(), "mouse tracking off by default");
  terminal.vt_write("\x1b[?1000h");
  expect(terminal.mouse_tracking_enabled(), "mouse tracking enabled by DECSET 1000");
  terminal.vt_write("\x1b[?1000l");
  expect(!terminal.mouse_tracking_enabled(), "mouse tracking disabled by DECRST 1000");
  expect(!terminal.mode_enabled(1004), "focus reporting off by default");
  terminal.vt_write("\x1b[?1004h");
  expect(terminal.mode_enabled(1004), "focus reporting enabled by DECSET 1004");
  expect(zordak::encode_focus_event(true) == "\x1b[I", "focus gained sequence");
  expect(zordak::encode_focus_event(false) == "\x1b[O", "focus lost sequence");
}

void test_wheel_scrollback_without_tracking() {
  zordak::App app;
  std::string error;
  expect(init_static_app(app, 800, 600, error), "init scrollback app");
  std::string content = "\x1b[2J\x1b[H";
  for (int i = 0; i < 30; ++i) {
    char line[16];
    std::snprintf(line, sizeof(line), "line%02d", i);
    if (i != 0) {
      content += "\r\n";
    }
    content += line;
  }
  app.feed(content);
  expect(pump_frame(app, error), "render scrollback initial frame");
  expect(app.grid_rows() == 20, "grid rows 20 at 800x600");
  expect(first_line(app.viewport_text()).starts_with("line10"), "viewport starts at line10");
  std::vector<std::uint8_t> before_rgb;
  int before_w = 0;
  int before_h = 0;
  expect(app.read_pixels(before_rgb, before_w, before_h, error), "read before pixels");

  send_wheel(app, 0, 1, 100, 100);
  expect(pump_frame(app, error), "render after wheel up");
  expect(first_line(app.viewport_text()).starts_with("line07"),
         "wheel up scrolls viewport back three rows");
  std::vector<std::uint8_t> after_rgb;
  int after_w = 0;
  int after_h = 0;
  expect(app.read_pixels(after_rgb, after_w, after_h, error), "read after pixels");
  expect(after_rgb != before_rgb, "rendered viewport updates after scrollback wheel");

  send_wheel(app, 0, -1, 100, 100);
  expect(pump_frame(app, error), "render after wheel down");
  expect(first_line(app.viewport_text()).starts_with("line10"),
         "wheel down scrolls back to bottom");
  app.shutdown();
}

void test_mouse_tracking_click_and_wheel_encoded() {
  zordak::App app;
  std::string error;
  const std::vector<std::string> command{
      "/bin/sh", "-c",
      "stty -icanon -echo min 1 time 0; printf '\\033[?1000h\\033[?1006hREADY'; "
      "dd bs=1 count=28 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  expect(init_pty_app(app, 1200, 600, command, error), "init mouse tracking app");
  expect(pump_until_text(app, "READY", error), "mouse tracking app ready");
  if (!error.empty()) {
    std::fprintf(stderr, "mouse tracking init error: %s\n", error.c_str());
  }

  send_mouse_button(app, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, 25, 45);
  send_mouse_button(app, SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, 25, 45);
  send_wheel(app, 0, 1, 25, 45);
  const bool done = pump_until_text(app, "END", error);
  expect(done, "mouse tracking child received events");
  if (!done) {
    std::fprintf(stderr, "mouse tracking error: %s text=[%s]\n", error.c_str(),
                 app.terminal_text().c_str());
  }
  const std::string text = app.terminal_text();
  expect(text.find("1b5b3c303b323b324d") != std::string::npos, "left press SGR encoded");
  expect(text.find("1b5b3c303b323b326d") != std::string::npos, "left release SGR encoded");
  expect(text.find("1b5b3c36343b323b324d") != std::string::npos, "wheel up SGR encoded");
  app.shutdown();
}

void test_wheel_scrollback_with_pty_output() {
  zordak::App app;
  std::string error;
  const std::vector<std::string> command{
      "/bin/sh", "-c",
      "i=0; while [ $i -lt 50 ]; do i=$((i+1)); printf 'line%02d\\n' $i; done; sleep 2"};
  expect(init_pty_app(app, 800, 600, command, error), "init PTY scrollback app");
  expect(pump_until_text(app, "line50", error), "PTY long output arrives");
  expect(pump_frame(app, error), "render PTY scrollback frame");
  const std::string before = first_line(app.viewport_text());
  expect(before.starts_with("line"), "viewport top has a line");
  send_wheel(app, 0, 1, 100, 100);
  expect(pump_frame(app, error), "render PTY wheel up");
  const std::string after = first_line(app.viewport_text());
  expect(after != before && after.starts_with("line"), "PTY wheel up scrolls viewport");
  send_wheel(app, 0, -1, 100, 100);
  expect(pump_frame(app, error), "render PTY wheel down");
  expect(first_line(app.viewport_text()) == before, "PTY wheel down returns to bottom");
  app.shutdown();
}

void test_alternate_scroll_sends_cursor_keys() {
  zordak::App app;
  std::string error;
  const std::vector<std::string> command{
      "/bin/sh", "-c",
      "stty -icanon -echo min 1 time 0; "
      "printf '\\033[?1049h\\033[?1007hREADY'; "
      "dd bs=1 count=6 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  expect(init_pty_app(app, 800, 600, command, error), "init alternate scroll app");
  expect(pump_until_text(app, "READY", error), "alternate scroll app ready");
  send_wheel(app, 0, 1, 100, 100);
  send_wheel(app, 0, -1, 100, 100);
  const bool done = pump_until_text(app, "END", error);
  expect(done, "alternate scroll child received cursor keys");
  if (!done) {
    std::fprintf(stderr, "alternate scroll error: %s text=[%s]\n", error.c_str(),
                 app.terminal_text().c_str());
  }
  expect(app.terminal_text().find("1b5b411b5b42") != std::string::npos,
         "alternate scroll wheel up/down sends arrow keys");
  app.shutdown();
}

void test_focus_reporting_sequences() {
  zordak::App app;
  std::string error;
  const std::vector<std::string> command{
      "/bin/sh", "-c",
      "stty -icanon -echo min 1 time 0; printf '\\033[?1004hREADY'; "
      "dd bs=1 count=6 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  expect(init_pty_app(app, 800, 600, command, error), "init focus reporting app");
  expect(pump_until_text(app, "READY", error), "focus reporting app ready");

  SDL_Event lost{};
  lost.type = SDL_WINDOWEVENT;
  lost.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
  expect(app.handle_event(lost), "focus lost handled");
  SDL_Event gained{};
  gained.type = SDL_WINDOWEVENT;
  gained.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
  expect(app.handle_event(gained), "focus gained handled");

  const bool done = pump_until_text(app, "END", error);
  expect(done, "focus child received sequences");
  if (!done) {
    std::fprintf(stderr, "focus error: %s text=[%s]\n", error.c_str(), app.terminal_text().c_str());
  }
  expect(app.terminal_text().find("1b5b4f1b5b49") != std::string::npos,
         "focus lost/gained sequences encoded as CSI O / CSI I");
  app.shutdown();
}

}  // namespace

int main() {
  test_terminal_modes_and_focus_encoding();
  test_wheel_scrollback_without_tracking();
  test_wheel_scrollback_with_pty_output();
  test_mouse_tracking_click_and_wheel_encoded();
  test_alternate_scroll_sends_cursor_keys();
  test_focus_reporting_sequences();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all mouse/focus tests passed\n");
  return 0;
}
