#include "app.hpp"
#include "input.hpp"

#include <SDL.h>

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>

namespace {

int failures = 0;
bool watch = false;
int watch_delay_ms = 250;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

void expect_bytes(const std::string& actual, std::string_view expected, const char* what) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected", what);
    for (const char ch : expected) {
      std::fprintf(stderr, " %02x", static_cast<unsigned char>(ch));
    }
    std::fprintf(stderr, ", got");
    for (const char ch : actual) {
      std::fprintf(stderr, " %02x", static_cast<unsigned char>(ch));
    }
    std::fprintf(stderr, "\n");
    ++failures;
  }
}

SDL_KeyboardEvent make_key(SDL_Scancode scancode, SDL_Keycode sym, Uint16 mod = 0,
                           bool repeat = false) {
  SDL_KeyboardEvent event{};
  event.type = SDL_KEYDOWN;
  event.keysym.scancode = scancode;
  event.keysym.sym = sym;
  event.keysym.mod = mod;
  event.repeat = repeat ? 1 : 0;
  event.state = SDL_PRESSED;
  return event;
}

SDL_TextInputEvent make_text(const char* text) {
  SDL_TextInputEvent event{};
  event.type = SDL_TEXTINPUT;
  std::strncpy(event.text, text, sizeof(event.text) - 1);
  return event;
}

std::string encode_event(zordak::KeyEncoder& encoder, const zordak::Terminal& terminal,
                         const zordak::KeyEvent& event) {
  encoder.sync_from_terminal(terminal);
  return encoder.encode(event);
}

std::string encode_sdl_key(zordak::KeyEncoder& encoder, const zordak::Terminal& terminal,
                           SDL_Scancode scancode, SDL_Keycode sym, Uint16 mod = 0,
                           bool release = false, bool repeat = false) {
  const SDL_KeyboardEvent key = make_key(scancode, sym, mod, repeat);
  return encode_event(encoder, terminal, zordak::map_sdl_key_event(key, release));
}

void test_encoding_bytes() {
  zordak::Terminal terminal(80, 24);
  zordak::KeyEncoder encoder;

  // Letters and UTF-8/IME text arrive through SDL_TEXTINPUT.
  expect_bytes(encode_event(encoder, terminal, zordak::map_sdl_text_event(make_text("a"))), "a",
               "text 'a'");
  expect_bytes(encode_event(encoder, terminal, zordak::map_sdl_text_event(make_text("A"))), "A",
               "text 'A'");
  expect_bytes(encode_event(encoder, terminal,
                            zordak::map_sdl_text_event(make_text("h\xc3\xa9llo \xf0\x9f\x98\x80"))),
               "h\xc3\xa9llo \xf0\x9f\x98\x80", "UTF-8 text input");

  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_RETURN, SDLK_RETURN), "\r", "Enter");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_BACKSPACE, SDLK_BACKSPACE), "\x7f",
               "Backspace");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_TAB, SDLK_TAB), "\t", "Tab");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_ESCAPE, SDLK_ESCAPE), "\x1b",
               "Escape");

  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_UP, SDLK_UP), "\x1b[A", "Arrow Up");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_DOWN, SDLK_DOWN), "\x1b[B",
               "Arrow Down");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_RIGHT, SDLK_RIGHT), "\x1b[C",
               "Arrow Right");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_LEFT, SDLK_LEFT), "\x1b[D",
               "Arrow Left");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_HOME, SDLK_HOME), "\x1b[H", "Home");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_END, SDLK_END), "\x1b[F", "End");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_PAGEUP, SDLK_PAGEUP), "\x1b[5~",
               "Page Up");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN), "\x1b[6~",
               "Page Down");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_DELETE, SDLK_DELETE), "\x1b[3~",
               "Delete");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_INSERT, SDLK_INSERT), "\x1b[2~",
               "Insert");

  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_C, SDLK_c, KMOD_LCTRL), "\x03",
               "Ctrl+C");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_Q, SDLK_q, KMOD_LCTRL), "\x11",
               "Ctrl+Q sent to PTY");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_X, SDLK_x, KMOD_LALT), "\x1bx",
               "Alt+x");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_X, SDLK_x, KMOD_LALT | KMOD_LSHIFT),
               "\x1bX", "Alt+Shift+X");

  const zordak::KeyEvent mapped =
      zordak::map_sdl_key_event(make_key(SDL_SCANCODE_A, SDLK_a), false);
  expect(mapped.key == zordak::Key::A && mapped.unshifted_codepoint == 'a',
         "map key A with unshifted codepoint");

  // Kitty keyboard protocol enabled by the terminal.
  terminal.vt_write("\x1b[>3u");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_UP, SDLK_UP), "\x1b[1;1:1A",
               "kitty arrow press");
  expect_bytes(encode_sdl_key(encoder, terminal, SDL_SCANCODE_UP, SDLK_UP, 0, true), "\x1b[1;1:3A",
               "kitty arrow release");

  // Quit shortcut selection.
  const SDL_KeyboardEvent esc = make_key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
  expect(!zordak::is_quit_shortcut(esc), "Escape is not quit shortcut");
  expect(!zordak::is_quit_shortcut(make_key(SDL_SCANCODE_Q, SDLK_q, KMOD_LCTRL)),
         "Ctrl+Q is not quit shortcut");
  expect(zordak::is_quit_shortcut(make_key(SDL_SCANCODE_Q, SDLK_q, KMOD_CTRL | KMOD_SHIFT)),
         "Ctrl+Shift+Q is quit shortcut");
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
  error = "timeout waiting for typed line";
  return false;
}

void send_text(zordak::App& app, const char* text) {
  SDL_Event event{};
  event.type = SDL_TEXTINPUT;
  std::strncpy(event.text.text, text, sizeof(event.text.text) - 1);
  expect(app.handle_event(event), "text input handled");
}

void send_key(zordak::App& app, SDL_Scancode scancode, SDL_Keycode sym, Uint16 mod = 0) {
  SDL_Event event{};
  event.type = SDL_KEYDOWN;
  event.key.keysym.scancode = scancode;
  event.key.keysym.sym = sym;
  event.key.keysym.mod = mod;
  event.key.state = SDL_PRESSED;
  expect(app.handle_event(event), "keydown handled");

  SDL_Event up{};
  up.type = SDL_KEYUP;
  up.key.keysym.scancode = scancode;
  up.key.keysym.sym = sym;
  up.key.keysym.mod = mod;
  up.key.state = SDL_RELEASED;
  expect(app.handle_event(up), "keyup handled");
}

void test_app_keyboard_to_pty() {
  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = true;
  options.command = {
      "/bin/sh", "-c",
      "stty -echo; while IFS= read -r line; do printf 'LINE:%s\\r\\n' \"$line\"; done"};
  std::string error;
  if (!app.init(options, error)) {
    std::fprintf(stderr, "app init failed: %s\n", error.c_str());
    ++failures;
    return;
  }

  send_text(app, "hello");
  send_key(app, SDL_SCANCODE_RETURN, SDLK_RETURN);
  const bool got_hello = pump_until_text(app, "LINE:hello", error);
  expect(got_hello, "typed hello + Enter reaches shell");
  if (!got_hello) {
    std::fprintf(stderr, "pump error: %s text=[%s]\n", error.c_str(), app.terminal_text().c_str());
  }
  if (watch) {
    std::fprintf(stderr, "[watch] typed hello\\r -> LINE:hello\n");
    std::fflush(stderr);
    SDL_Delay(static_cast<Uint32>(watch_delay_ms * 2));
  }

  send_text(app, "world");
  send_key(app, SDL_SCANCODE_RETURN, SDLK_RETURN);
  const bool got_world = pump_until_text(app, "LINE:world", error);
  expect(got_world, "typed world + Enter reaches shell");
  if (watch) {
    std::fprintf(stderr, "[watch] typed world\\r -> LINE:world\n");
    std::fflush(stderr);
    SDL_Delay(static_cast<Uint32>(watch_delay_ms * 2));
  }

  // Ctrl+Shift+Q is the app quit shortcut.
  SDL_Event quit{};
  quit.type = SDL_KEYDOWN;
  quit.key.keysym.scancode = SDL_SCANCODE_Q;
  quit.key.keysym.sym = SDLK_q;
  quit.key.keysym.mod = KMOD_CTRL | KMOD_SHIFT;
  expect(!app.handle_event(quit), "Ctrl+Shift+Q quits the app");
  app.shutdown();
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--watch") {
      watch = true;
    } else if (arg == "--delay-ms") {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--delay-ms requires a value\n");
        return 1;
      }
      const std::string_view value_text = argv[++i];
      int value = 0;
      const auto [end, ec] =
          std::from_chars(value_text.data(), value_text.data() + value_text.size(), value);
      if (ec != std::errc{} || end != value_text.data() + value_text.size() || value < 0 ||
          value > 60000) {
        std::fprintf(stderr, "invalid --delay-ms value: %s\n", argv[i]);
        return 1;
      }
      watch_delay_ms = value;
    } else {
      std::fprintf(stderr, "usage: %s [--watch] [--delay-ms N]\n",
                   argc > 0 ? argv[0] : "zordak_keyboard_tests");
      return 1;
    }
  }

  test_encoding_bytes();
  test_app_keyboard_to_pty();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all keyboard tests passed\n");
  return 0;
}
