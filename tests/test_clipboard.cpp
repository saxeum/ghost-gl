#include "app.hpp"

#include <SDL.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "zordak/terminal.hpp"
#include "zordak/terminal_frame.hpp"

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

std::string get_clipboard() {
  char* text = SDL_GetClipboardText();
  if (text == nullptr) {
    return {};
  }
  std::string out(text);
  SDL_free(text);
  return out;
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

bool init_static_app(zordak::App& app, std::string& error) {
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;
  return app.init(options, error);
}

bool init_pty_app(zordak::App& app, std::vector<std::string> command, std::string& error) {
  zordak::AppOptions options;
  options.window_width = 1200;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = true;
  options.command = std::move(command);
  return app.init(options, error);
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

void send_keydown(zordak::App& app, SDL_Keycode sym, SDL_Scancode scancode, Uint16 mod) {
  SDL_Event event{};
  event.type = SDL_KEYDOWN;
  event.key.keysym.sym = sym;
  event.key.keysym.scancode = scancode;
  event.key.keysym.mod = mod;
  event.key.state = SDL_PRESSED;
  expect(app.handle_event(event), "keydown handled");
}

void test_clipboard_callbacks_and_osc52() {
  zordak::Terminal terminal(40, 5);
  std::string clipboard = "hello clipboard";
  bool saw_write = false;
  terminal.set_clipboard_read_callback([&](std::string_view mime, std::string& out) {
    if (mime.rfind("text/", 0) != 0) {
      return false;
    }
    out = clipboard;
    return true;
  });
  terminal.set_clipboard_write_callback(
      [&](zordak::Terminal::ClipboardLocation,
          const std::vector<zordak::Terminal::ClipboardContent>& contents) {
        if (contents.empty()) {
          clipboard.clear();
          return true;
        }
        for (const auto& entry : contents) {
          if (entry.mime.rfind("text/", 0) == 0) {
            clipboard = entry.data;
            saw_write = true;
            return true;
          }
        }
        return false;
      });
  std::string replies;
  terminal.set_write_pty_callback([&](std::string_view data) { replies.append(data); });

  // OSC 52 read query: replies with base64 of "hello clipboard".
  terminal.vt_write("\x1b]52;c;?\x07");
  expect(replies.find("aGVsbG8gY2xpcGJvYXJk") != std::string::npos,
         "OSC 52 read reply carries base64 clipboard contents");

  // OSC 52 write: decodes base64 "hello" into the write callback.
  terminal.vt_write("\x1b]52;c;aGVsbG8=\x07");
  expect(saw_write, "OSC 52 write invokes clipboard write callback");
  expect(clipboard == "hello", "OSC 52 write decodes base64 data");
}

void test_paste_modes() {
  zordak::Terminal bracketed(40, 5);
  std::string sent;
  bracketed.set_write_pty_callback([&](std::string_view data) { sent.append(data); });
  bracketed.vt_write("\x1b[?2004h");
  expect(bracketed.paste("line1\nline2") == zordak::Terminal::PasteOutcome::Pasted,
         "bracketed multiline paste succeeds");
  expect(sent == "\x1b[200~line1\nline2\x1b[201~", "bracketed paste framing");

  zordak::Terminal plain(40, 5);
  std::string plain_sent;
  plain.set_write_pty_callback([&](std::string_view data) { plain_sent.append(data); });
  expect(plain.paste("hello") == zordak::Terminal::PasteOutcome::Pasted,
         "plain single-line paste succeeds");
  expect(plain_sent == "hello", "plain paste writes text unchanged");
  plain_sent.clear();
  expect(plain.paste("a\nb") == zordak::Terminal::PasteOutcome::UnsafeRejected,
         "unbracketed multiline paste is rejected");
  expect(plain_sent.empty(), "rejected paste writes nothing");
  expect(plain.paste("a\nb", true) == zordak::Terminal::PasteOutcome::Pasted,
         "unsafe paste allowed with confirmation");
  expect(!plain_sent.empty() && plain_sent.find('\n') == std::string::npos,
         "confirmed multiline paste normalized without newline injection");
  expect(plain.paste("") == zordak::Terminal::PasteOutcome::Empty, "empty paste is a no-op");
}

void test_selection_model() {
  zordak::Terminal terminal(20, 3);
  terminal.vt_write("hello world\r\nsecond line");
  expect(!terminal.has_selection(), "no selection initially");
  expect(terminal.selection_text().empty(), "empty selection text initially");
  terminal.set_selection(0, 0, 4, 0);
  expect(terminal.has_selection(), "selection active after set_selection");
  expect(terminal.selection_text() == "hello", "selection text matches selected cells");

  zordak::RenderState render;
  render.update(terminal);
  const zordak::TerminalFrame frame = zordak::TerminalFrame::from_snapshot(render.snapshot());
  bool selected_0_to_4 = true;
  for (int col = 0; col <= 4; ++col) {
    selected_0_to_4 =
        selected_0_to_4 && frame.grid[0].cells[static_cast<std::size_t>(col)].selected;
  }
  expect(selected_0_to_4, "frame cells 0..4 are marked selected");
  expect(!frame.grid[0].cells[5].selected, "cell outside selection not marked");
  expect(!frame.grid[1].cells[0].selected, "second row not selected");

  terminal.set_selection(0, 0, 5, 1, true);
  expect(terminal.selection_text().find("second") != std::string::npos,
         "rectangular selection includes second row");
  terminal.clear_selection();
  expect(!terminal.has_selection(), "selection cleared");
  expect(terminal.selection_text().empty(), "cleared selection has no text");
}

void test_app_selection_highlight_and_copy() {
  zordak::App app;
  std::string error;
  expect(init_static_app(app, error), "init selection app");
  app.feed("\x1b[2J\x1b[Hhello world\r\nsecond line");
  expect(pump_frame(app, error), "render selection initial");

  std::vector<std::uint8_t> before;
  int width = 0;
  int height = 0;
  expect(app.read_pixels(before, width, height, error), "read pixels before selection");
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  const Rgb before_cell1 = pixel_at(before, width, cell_w + 1, 1);
  const Rgb before_cell5 = pixel_at(before, width, 5 * cell_w + 1, 1);

  // Drag from cell (0,0) to (4,0).
  SDL_Event down{};
  down.type = SDL_MOUSEBUTTONDOWN;
  down.button.button = SDL_BUTTON_LEFT;
  down.button.x = cell_w / 2;
  down.button.y = cell_h / 2;
  expect(app.handle_event(down), "mouse down selection");
  SDL_Event motion{};
  motion.type = SDL_MOUSEMOTION;
  motion.motion.x = 4 * cell_w + cell_w / 2;
  motion.motion.y = cell_h / 2;
  expect(app.handle_event(motion), "mouse drag selection");
  SDL_Event up{};
  up.type = SDL_MOUSEBUTTONUP;
  up.button.button = SDL_BUTTON_LEFT;
  up.button.x = motion.motion.x;
  up.button.y = motion.motion.y;
  expect(app.handle_event(up), "mouse up selection");
  expect(pump_frame(app, error), "render selection frame");
  expect(app.selection_text() == "hello", "app selection text is hello");
  std::vector<std::uint8_t> after;
  int after_w = 0;
  int after_h = 0;
  expect(app.read_pixels(after, after_w, after_h, error), "read pixels after selection");
  const Rgb after_cell1 = pixel_at(after, after_w, cell_w + 1, 1);
  const Rgb after_cell5 = pixel_at(after, after_w, 5 * cell_w + 1, 1);
  expect(!(before_cell1 == after_cell1), "selected cell background highlighted");
  expect(before_cell5 == after_cell5, "unselected cell background unchanged");

  SDL_SetClipboardText("");
  send_keydown(app, SDLK_c, SDL_SCANCODE_C, KMOD_CTRL | KMOD_SHIFT);
  expect(get_clipboard() == "hello", "Ctrl+Shift+C copies selected text to clipboard");
  app.shutdown();
}

void test_app_paste_shortcut_bracketed_and_unsafe() {
  {
    zordak::App app;
    std::string error;
    const std::vector<std::string> command = {
        "/bin/sh", "-c",
        "stty -icanon -echo min 1 time 0; printf '\\033[?2004hREADY'; "
        "dd bs=1 count=23 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
    expect(init_pty_app(app, command, error), "init bracketed paste app");
    expect(pump_until_text(app, "READY", error), "bracketed paste app ready");
    SDL_SetClipboardText("hello\nworld");
    send_keydown(app, SDLK_v, SDL_SCANCODE_V, KMOD_CTRL | KMOD_SHIFT);
    const bool done = pump_until_text(app, "END", error);
    expect(done, "bracketed paste reaches child");
    if (!done) {
      std::fprintf(stderr, "bracketed paste error: %s text=[%s]\n", error.c_str(),
                   app.terminal_text().c_str());
    }
    expect(app.terminal_text().find("1b5b3230307e68656c6c6f0a776f726c641b5b3230317e") !=
               std::string::npos,
           "bracketed paste sends ESC[200~...ESC[201~ around multiline");
    app.shutdown();
  }
  {
    zordak::App app;
    std::string error;
    const std::vector<std::string> command = {
        "/bin/sh", "-c",
        "stty -icanon -echo min 1 time 0; printf 'READY'; "
        "data=$(timeout 0.4 dd bs=1 count=1 2>/dev/null | od -An -tx1 | tr -d ' \\n'); "
        "if [ -z \"$data\" ]; then printf NONEEND; else printf \"GOT:${data}END\"; fi"};
    expect(init_pty_app(app, command, error), "init unsafe paste app");
    expect(pump_until_text(app, "READY", error), "unsafe paste app ready");
    SDL_SetClipboardText("line1\nline2");
    send_keydown(app, SDLK_v, SDL_SCANCODE_V, KMOD_CTRL | KMOD_SHIFT);
    const bool done = pump_until_text(app, "END", error);
    expect(done, "unsafe paste child finishes");
    if (!done) {
      std::fprintf(stderr, "unsafe paste error: %s text=[%s]\n", error.c_str(),
                   app.terminal_text().c_str());
    }
    expect(app.terminal_text().find("NONEEND") != std::string::npos,
           "unsafe unbracketed multiline paste sends nothing");
    app.shutdown();
  }
}

void test_app_osc52_clipboard_wiring() {
  SDL_SetClipboardText("");
  zordak::App app;
  std::string error;
  const std::vector<std::string> command = {
      "/bin/sh", "-c",
      "stty -icanon -echo min 1 time 0; "
      "printf '\\033]52;c;aGVsbG8=\\007'; sleep 0.05; printf 'READY'; "
      "printf '\\033]52;c;?\\007'; "
      "dd bs=1 count=16 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  expect(init_pty_app(app, command, error), "init OSC 52 app");
  expect(pump_until_text(app, "READY", error), "OSC 52 app ready");
  expect(get_clipboard() == "hello", "OSC 52 write updates SDL clipboard");
  const bool done = pump_until_text(app, "END", error);
  expect(done, "OSC 52 read child receives reply");
  if (!done) {
    std::fprintf(stderr, "osc52 error: %s text=[%s]\n", error.c_str(), app.terminal_text().c_str());
  }
  expect(app.terminal_text().find("1b5d35323b633b614756736247383d07") != std::string::npos,
         "OSC 52 read reply encodes clipboard base64 (aGVsbG8=)");
  app.shutdown();
}

}  // namespace

int main() {
  test_clipboard_callbacks_and_osc52();
  test_paste_modes();
  test_selection_model();
  test_app_selection_highlight_and_copy();
  test_app_paste_shortcut_bracketed_and_unsafe();
  test_app_osc52_clipboard_wiring();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all clipboard/selection tests passed\n");
  return 0;
}
