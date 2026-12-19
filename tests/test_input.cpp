// SDL -> terminal input mapping: key/text encoding through libghostty-vt's
// encoder, mouse/focus sequences reaching a real PTY child, and app shortcuts.

#include "harness.hpp"
#include "input.hpp"

#include <SDL.h>

#include <string>

namespace {

using zordak::KeyAction;
using zordak::KeyEncoder;
using zordak::KeyEvent;
using zordak::KeyMods;
using zordak::MouseButton;
using zordak::Terminal;

/// Length in bytes of a hex string, used to tell PTY children exactly how many
/// bytes an encoded event should produce.
constexpr std::size_t hex_len(std::string_view hex) { return hex.size() / 2; }

std::string encode_key(KeyEncoder& encoder, const Terminal& terminal, SDL_Scancode scancode,
                       SDL_Keycode sym, Uint16 mod = 0, bool release = false) {
  encoder.sync_from_terminal(terminal);
  return encoder.encode(
      zordak::map_sdl_key_event(test::key_event(scancode, sym, mod, !release), release));
}

void encoding_matches_terminal_conventions() {
  Terminal terminal(80, 24);
  KeyEncoder encoder;

  // Printable text arrives through SDL_TEXTINPUT, not the key encoder.
  SDL_TextInputEvent text{};
  text.type = SDL_TEXTINPUT;
  std::snprintf(text.text, sizeof(text.text), "%s", "a");
  encoder.sync_from_terminal(terminal);
  test::expect_bytes(encoder.encode(zordak::map_sdl_text_event(text)), "a", "text 'a'");
  std::snprintf(text.text, sizeof(text.text), "%s", "h\xc3\xa9llo \xf0\x9f\x98\x80");
  test::expect_bytes(encoder.encode(zordak::map_sdl_text_event(text)),
                     "h\xc3\xa9llo \xf0\x9f\x98\x80", "UTF-8 text input");

  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_RETURN, SDLK_RETURN), "\r",
                     "Enter");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_BACKSPACE, SDLK_BACKSPACE), "\x7f",
                     "Backspace");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_TAB, SDLK_TAB), "\t", "Tab");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_ESCAPE, SDLK_ESCAPE), "\x1b",
                     "Escape");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_UP, SDLK_UP), "\x1b[A", "Arrow Up");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_DOWN, SDLK_DOWN), "\x1b[B",
                     "Arrow Down");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_HOME, SDLK_HOME), "\x1b[H", "Home");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_PAGEUP, SDLK_PAGEUP), "\x1b[5~",
                     "Page Up");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_DELETE, SDLK_DELETE), "\x1b[3~",
                     "Delete");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_C, SDLK_c, KMOD_LCTRL), "\x03",
                     "Ctrl+C");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_Q, SDLK_q, KMOD_LCTRL), "\x11",
                     "Ctrl+Q reaches the PTY (not the app shortcut)");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_X, SDLK_x, KMOD_LALT), "\x1bx",
                     "Alt+x");

  const KeyEvent mapped = zordak::map_sdl_key_event(test::key_event(SDL_SCANCODE_A, SDLK_a), false);
  test::expect(mapped.key == zordak::Key::A && mapped.unshifted_codepoint == 'a',
               "map key A with unshifted codepoint");
  test::expect(
      zordak::map_sdl_key_event(test::key_event(SDL_SCANCODE_A, SDLK_a, 0, true, true), false)
              .action == KeyAction::Repeat,
      "repeat flag maps to KeyAction::Repeat");

  // Kitty keyboard protocol, enabled by the terminal through CSI > 3 u.
  terminal.vt_write("\x1b[>3u");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_UP, SDLK_UP), "\x1b[1;1:1A",
                     "kitty arrow press");
  test::expect_bytes(encode_key(encoder, terminal, SDL_SCANCODE_UP, SDLK_UP, 0, true),
                     "\x1b[1;1:3A", "kitty arrow release");
}

void sdl_scancodes_map_to_physical_keys() {
  // Letters, digits, function keys and the keypad are the ranges the mapping
  // derives arithmetically; sample both ends of each.
  struct Sample {
    SDL_Scancode scancode;
    zordak::Key key;
    std::uint32_t unshifted;
    const char* text;
  };
  const Sample samples[] = {
      {SDL_SCANCODE_A, zordak::Key::A, 'a', "a"},
      {SDL_SCANCODE_M, zordak::Key::M, 'm', "m"},
      {SDL_SCANCODE_Z, zordak::Key::Z, 'z', "z"},
      {SDL_SCANCODE_1, zordak::Key::Digit1, '1', "1"},
      {SDL_SCANCODE_5, zordak::Key::Digit5, '5', "5"},
      {SDL_SCANCODE_9, zordak::Key::Digit9, '9', "9"},
      {SDL_SCANCODE_0, zordak::Key::Digit0, '0', "0"},
      {SDL_SCANCODE_F1, zordak::Key::F1, 0, ""},
      {SDL_SCANCODE_F7, zordak::Key::F7, 0, ""},
      {SDL_SCANCODE_F12, zordak::Key::F12, 0, ""},
      {SDL_SCANCODE_KP_0, zordak::Key::Numpad0, 0, ""},
      {SDL_SCANCODE_KP_3, zordak::Key::Numpad3, 0, ""},
      {SDL_SCANCODE_KP_9, zordak::Key::Numpad9, 0, ""},
      {SDL_SCANCODE_KP_PLUS, zordak::Key::NumpadAdd, 0, ""},
      {SDL_SCANCODE_GRAVE, zordak::Key::Backquote, '`', "`"},
      {SDL_SCANCODE_SPACE, zordak::Key::Space, ' ', " "},
      {SDL_SCANCODE_LEFT, zordak::Key::ArrowLeft, 0, ""},
      {SDL_SCANCODE_RETURN, zordak::Key::Enter, 0, ""},
  };
  for (const Sample& sample : samples) {
    const KeyEvent pressed =
        zordak::map_sdl_key_event(test::key_event(sample.scancode, SDLK_UNKNOWN), false);
    test::expect(pressed.key == sample.key, "scancode maps to the expected physical key");
    test::expect(pressed.unshifted_codepoint == sample.unshifted,
                 "physical key maps to the expected unshifted codepoint");
    test::expect(pressed.text == sample.text, "printable key carries its unshifted text");
  }

  // Shift produces the shifted character for printable keys.
  const KeyEvent shifted =
      zordak::map_sdl_key_event(test::key_event(SDL_SCANCODE_1, SDLK_UNKNOWN, KMOD_LSHIFT), false);
  test::expect(shifted.text == "!", "Shift+1 yields '!'");
  const KeyEvent shifted_letter =
      zordak::map_sdl_key_event(test::key_event(SDL_SCANCODE_A, SDLK_UNKNOWN, KMOD_LSHIFT), false);
  test::expect(shifted_letter.text == "A", "Shift+A yields 'A'");

  // Kitty protocol reports the unshifted codepoint, so a misaligned table would
  // report the wrong letter here even though ANSI encoding emits nothing.
  zordak::Terminal terminal(80, 24);
  terminal.vt_write("\x1b[>3u");
  KeyEncoder encoder;
  encoder.sync_from_terminal(terminal);
  const auto kitty_bytes = [&](zordak::Key key, std::uint32_t codepoint) {
    zordak::KeyEvent event;
    event.key = key;
    event.action = KeyAction::Press;
    event.unshifted_codepoint = codepoint;
    return encoder.encode(event);
  };
  test::expect_bytes(kitty_bytes(zordak::Key::A, 'a'), "\x1b[97u", "kitty reports 'a' for Key::A");
  test::expect_bytes(kitty_bytes(zordak::Key::B, 'b'), "\x1b[98u", "kitty reports 'b' for Key::B");
  test::expect_bytes(kitty_bytes(zordak::Key::Z, 'z'), "\x1b[122u", "kitty reports 'z' for Key::Z");
  test::expect_bytes(kitty_bytes(zordak::Key::Numpad1, '1'), "\x1b[57400u",
                     "kitty reports the keypad key code for Numpad1");

  // Release events never carry text.
  const KeyEvent released =
      zordak::map_sdl_key_event(test::key_event(SDL_SCANCODE_A, SDLK_UNKNOWN, 0, false), true);
  test::expect(released.action == KeyAction::Release && released.text.empty(),
               "key release carries no text");
}

void physical_keys_encode_to_their_sequences() {
  // These keys have no SDL_TEXTINPUT fallback, so an unexpected byte here means
  // the physical-key table is misaligned.
  struct Expectation {
    zordak::Key key;
    std::string_view bytes;
    const char* what;
  };
  const Expectation expectations[] = {
      {zordak::Key::F1, "\x1bOP", "F1"},
      {zordak::Key::F2, "\x1bOQ", "F2"},
      {zordak::Key::F5, "\x1b[15~", "F5"},
      {zordak::Key::F12, "\x1b[24~", "F12"},
      {zordak::Key::Numpad0, "0", "keypad 0"},
      {zordak::Key::Numpad1, "1", "keypad 1"},
      {zordak::Key::Numpad3, "3", "keypad 3"},
      {zordak::Key::NumpadAdd, "+", "keypad +"},
      {zordak::Key::NumpadEnter, "\r", "keypad Enter"},
      {zordak::Key::Home, "\x1b[H", "Home"},
      {zordak::Key::End, "\x1b[F", "End"},
      {zordak::Key::Insert, "\x1b[2~", "Insert"},
      {zordak::Key::PageUp, "\x1b[5~", "Page Up"},
      {zordak::Key::PageDown, "\x1b[6~", "Page Down"},
      {zordak::Key::ArrowUp, "\x1b[A", "Arrow Up"},
      {zordak::Key::Tab, "\t", "Tab"},
      {zordak::Key::Escape, "\x1b", "Escape"},
  };

  zordak::Terminal terminal(80, 24);
  KeyEncoder encoder;
  encoder.sync_from_terminal(terminal);
  for (const Expectation& expectation : expectations) {
    zordak::KeyEvent event;
    event.key = expectation.key;
    event.action = KeyAction::Press;
    test::expect_bytes(encoder.encode(event), expectation.bytes, expectation.what);
  }
}

void shortcuts_and_mapping_helpers() {
  test::expect(!zordak::is_quit_shortcut(test::key_event(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE)),
               "Escape is not a quit shortcut");
  test::expect(!zordak::is_quit_shortcut(test::key_event(SDL_SCANCODE_Q, SDLK_q, KMOD_LCTRL)),
               "Ctrl+Q is not a quit shortcut");
  test::expect(
      zordak::is_quit_shortcut(test::key_event(SDL_SCANCODE_Q, SDLK_q, KMOD_CTRL | KMOD_SHIFT)),
      "Ctrl+Shift+Q is the quit shortcut");

  test::expect(!zordak::is_printable_key(zordak::Key::Enter), "Enter is not a printable key");
  test::expect(zordak::is_printable_key(zordak::Key::Space), "Space is a printable key");
  test::expect(zordak::has_text_modifier(KeyMods{.ctrl = true}), "Ctrl is a text modifier");
  test::expect(!zordak::has_text_modifier(KeyMods{.shift = true}), "Shift alone is not");

  const KeyMods right = zordak::map_sdl_mods(KMOD_RCTRL | KMOD_RSHIFT, SDL_SCANCODE_RCTRL);
  test::expect(right.ctrl && right.ctrl_right && right.shift && right.shift_right,
               "mods map right-side ctrl/shift bits");

  test::expect(zordak::map_sdl_mouse_button(SDL_BUTTON_LEFT) == MouseButton::Left,
               "SDL button 1 maps to Left");
  test::expect(zordak::map_sdl_mouse_button(SDL_BUTTON_X1) == MouseButton::Four,
               "SDL button X1 maps to Four");
  test::expect(zordak::map_sdl_mouse_button(99) == MouseButton::None,
               "unknown SDL button maps to None");
}

void typed_text_reaches_the_child() {
  zordak::App app;
  test::AppSpec spec;
  spec.width = 800;
  spec.height = 600;
  spec.command = {"/bin/sh", "-c",
                  R"(stty -echo; while IFS= read -r line; do printf 'LINE:%s\r\n' "$line"; done)"};
  if (!test::init_app(app, spec, "keyboard app")) return;

  test::send_text(app, "hello");
  test::send_key(app, SDL_SCANCODE_RETURN, SDLK_RETURN);
  std::string error;
  test::expect(test::pump_until_text(app, "LINE:hello", error),
               "typed text + Enter reaches the shell");
  if (!error.empty())
    std::fprintf(stderr, "  (%s; text=[%s])\n", error.c_str(), app.terminal_text().c_str());

  // A plain arrow key with no text must bypass SDL_TEXTINPUT handling.
  test::send_key(app, SDL_SCANCODE_A, SDLK_a);
  test::expect(app.terminal_text().find("LINE:hello") != std::string::npos,
               "printable keydown does not inject text by itself");
  app.shutdown();
}

void mouse_tracking_and_focus_reach_the_child() {
  // The child enables SGR mouse tracking and focus reporting, then hexdumps
  // exactly the bytes the app is expected to send.
  constexpr std::string_view kPress = "1b5b3c303b323b324d";    // ESC[<0;2;2M
  constexpr std::string_view kRelease = "1b5b3c303b323b326d";  // ESC[<0;2;2m
  constexpr std::string_view kWheel = "1b5b3c36343b323b324d";  // ESC[<64;2;2M
  constexpr std::string_view kFocus = "1b5b4f1b5b49";          // ESC[O ESC[I

  zordak::App app;
  test::AppSpec spec;
  spec.width = 1200;
  spec.height = 600;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; "
                  "printf '\\033[?1000h\\033[?1006h\\033[?1004hREADY'; "
                  "dd bs=1 count=" +
                      std::to_string(hex_len(kPress) + hex_len(kRelease) + hex_len(kWheel)) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; "
                      "dd bs=1 count=" +
                      std::to_string(hex_len(kFocus)) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  if (!test::init_app(app, spec, "mouse tracking app")) return;

  std::string error;
  test::expect(test::pump_until_text(app, "READY", error), "mouse tracking child is ready");
  if (!error.empty())
    std::fprintf(stderr, "  (%s; text=[%s])\n", error.c_str(), app.terminal_text().c_str());

  // Cell metrics at 1200x600/30px are 15x30, so pixel (25,45) is cell (1,1) -> 1-based (2,2).
  test::send_mouse_button(app, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, 25, 45);
  test::send_mouse_button(app, SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, 25, 45);
  test::send_wheel(app, 0, 1, 25, 45);
  test::send_focus(app, false);
  test::send_focus(app, true);

  const bool done = test::pump_until_text(app, "END", error);
  test::expect(done, "mouse/focus child received its byte budget");
  const std::string text = app.terminal_text();
  test::expect(text.find(std::string(kPress)) != std::string::npos, "left press SGR encoded");
  test::expect(text.find(std::string(kRelease)) != std::string::npos, "left release SGR encoded");
  test::expect(text.find(std::string(kWheel)) != std::string::npos, "wheel up SGR encoded");
  test::expect(text.find(std::string(kFocus)) != std::string::npos,
               "focus lost/gained sequences are CSI O / CSI I");
  app.shutdown();
}

void drag_motion_reaches_button_tracking_child() {
  // Regression: under DECSET 1002 (button-event tracking, as vim/nvim use) the
  // child only acts on motion events that carry the held button. Sending motion
  // with no button made the encoder drop every mid-drag move, so a selection
  // only appeared after the button was released.
  constexpr std::string_view kPress = "1b5b3c303b323b324d";      // ESC[<0;2;2M
  constexpr std::string_view kMotion1 = "1b5b3c33323b343b324d";  // ESC[<32;4;2M
  constexpr std::string_view kMotion2 = "1b5b3c33323b353b324d";  // ESC[<32;5;2M
  constexpr std::string_view kMotion3 = "1b5b3c33323b363b324d";  // ESC[<32;6;2M
  constexpr std::string_view kRelease = "1b5b3c303b363b326d";    // ESC[<0;6;2m
  constexpr std::size_t kTotal = hex_len(kPress) + hex_len(kMotion1) + hex_len(kMotion2) +
                                 hex_len(kMotion3) + hex_len(kRelease);

  zordak::App app;
  test::AppSpec spec;
  // Wide enough that the child's hex dump stays on one grid line (no wrap).
  spec.width = 2400;
  spec.height = 600;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; "
                  "printf '\\033[?1002h\\033[?1006hREADY'; "
                  "dd bs=1 count=" +
                      std::to_string(kTotal) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  if (!test::init_app(app, spec, "button tracking drag app")) return;

  std::string error;
  test::expect(test::pump_until_text(app, "READY", error), "button-tracking child is ready");

  // Cell metrics at 1200x600 are 15x30: pixel (25,45) is cell (1,1) -> 1-based (2,2).
  test::send_mouse_button(app, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, 25, 45);
  test::send_mouse_motion(app, 45, 45, SDL_BUTTON_LMASK);
  test::send_mouse_motion(app, 65, 45, SDL_BUTTON_LMASK);
  test::send_mouse_motion(app, 85, 45, SDL_BUTTON_LMASK);
  test::send_mouse_button(app, SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, 85, 45);

  const bool done = test::pump_until_text(app, "END", error);
  test::expect(done, "drag child received its byte budget");
  const std::string text = app.terminal_text();
  test::expect(text.find(std::string(kPress)) != std::string::npos, "left press SGR encoded");
  test::expect(text.find(std::string(kMotion1)) != std::string::npos,
               "first drag motion reports the held button (motion bit set)");
  test::expect(text.find(std::string(kMotion2)) != std::string::npos, "second drag motion sent");
  test::expect(text.find(std::string(kMotion3)) != std::string::npos, "third drag motion sent");
  test::expect(text.find(std::string(kRelease)) != std::string::npos, "left release SGR encoded");
  app.shutdown();
}

void alternate_scroll_sends_cursor_keys() {
  constexpr std::string_view kArrows = "1b5b411b5b42";  // ESC[A ESC[B
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; printf '\\033[?1049h\\033[?1007hREADY'; "
                  "dd bs=1 count=" +
                      std::to_string(hex_len(kArrows)) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  if (!test::init_app(app, spec, "alternate scroll app")) return;

  std::string error;
  test::expect(test::pump_until_text(app, "READY", error), "alternate scroll child is ready");
  test::send_wheel(app, 0, 1, 100, 100);
  test::send_wheel(app, 0, -1, 100, 100);
  test::expect(test::pump_until_text(app, "END", error), "alternate scroll child finished");
  test::expect(app.terminal_text().find(std::string(kArrows)) != std::string::npos,
               "wheel on the alternate screen with mode 1007 sends arrow keys");
  app.shutdown();
}

void copy_shortcut_exits_on_quit_keys() {
  zordak::App app;
  test::AppSpec spec;
  if (!test::init_app(app, spec, "quit app")) return;
  std::string error;
  test::expect(test::pump(app, error), "render app before quit key");

  SDL_Event escape{};
  escape.key = test::key_event(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
  test::expect(app.handle_event(escape), "Escape is forwarded and does not quit");

  SDL_Event quit{};
  quit.key = test::key_event(SDL_SCANCODE_Q, SDLK_q, KMOD_CTRL | KMOD_SHIFT);
  test::expect(!app.handle_event(quit), "Ctrl+Shift+Q quits");
  app.shutdown();
}

void kitty_protocol_is_negotiated_with_the_child() {
  // The child enables the Kitty keyboard protocol (CSI > 3 u) and hexdumps one
  // encoded arrow press + release. The app must sync its encoder from the
  // terminal, otherwise it would send the legacy ESC[A sequence instead.
  constexpr std::string_view kKitty = "1b5b313b313a31411b5b313b313a3341";  // press + release
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; printf '\033[>3uREADY'; "
                  "dd bs=1 count=" +
                      std::to_string(hex_len(kKitty)) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \n'; printf END"};
  if (!test::init_app(app, spec, "kitty app")) return;

  std::string error;
  test::expect(test::pump_until_text(app, "READY", error), "kitty child is ready");
  test::send_key(app, SDL_SCANCODE_UP, SDLK_UP);
  const bool done = test::pump_until_text(app, "END", error);
  test::expect(done, "kitty child received the encoded keys");
  test::expect(app.terminal_text().find(std::string(kKitty)) != std::string::npos,
               "the encoder follows the child's Kitty keyboard protocol mode");
  app.shutdown();
}

void wheel_on_alternate_screen_without_1007_sends_no_cursor_keys() {
  // Alternate screen, alternate-scroll disabled (1049h then 1007l), mouse
  // tracking off: a wheel must scroll the viewport rather than be turned into
  // cursor keys. The child reads exactly the 3 bytes an arrow key would produce,
  // so the read only completes if the app takes the wrong branch.
  constexpr std::string_view kArrow = "1b5b41";
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; "
                  "printf '\\033[?1049h\\033[?1007lREADY'; "
                  "dd bs=1 count=" +
                      std::to_string(hex_len(kArrow)) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  if (!test::init_app(app, spec, "alt scroll off app")) return;

  std::string error;
  test::expect(test::pump_until_text(app, "READY", error), "alternate screen child is ready");
  test::send_wheel(app, 0, 1, 100, 100);
  // Pump for a fixed budget: the correct app sends nothing, so the child's
  // fixed-size read never completes and no hex appears.
  test::pump_for(app, 800, error);
  const std::string text = app.terminal_text();
  test::expect(text.find(std::string(kArrow)) == std::string::npos,
               "a wheel without mode 1007 is not turned into arrow keys");
  app.shutdown();
}

}  // namespace

int main() {
  encoding_matches_terminal_conventions();
  sdl_scancodes_map_to_physical_keys();
  physical_keys_encode_to_their_sequences();
  shortcuts_and_mapping_helpers();
  typed_text_reaches_the_child();
  mouse_tracking_and_focus_reach_the_child();
  drag_motion_reaches_button_tracking_child();
  alternate_scroll_sends_cursor_keys();
  wheel_on_alternate_screen_without_1007_sends_no_cursor_keys();
  kitty_protocol_is_negotiated_with_the_child();
  copy_shortcut_exits_on_quit_keys();
  return test::report("input");
}
