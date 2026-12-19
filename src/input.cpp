#include "input.hpp"

#include <cstring>
#include <string>

namespace zordak {
namespace {

Key map_scancode(SDL_Scancode scancode) {
  // SDL numbers the letters A..Z and the digits 1..0 contiguously; the Key enum
  // mirrors that ordering, so both ranges map arithmetically.
  if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) {
    const auto offset = static_cast<std::uint8_t>(scancode - SDL_SCANCODE_A);
    return static_cast<Key>(static_cast<std::uint8_t>(Key::A) + offset);
  }
  if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9) {
    const auto offset = static_cast<std::uint8_t>(scancode - SDL_SCANCODE_1);
    return static_cast<Key>(static_cast<std::uint8_t>(Key::Digit1) + offset);
  }
  if (scancode == SDL_SCANCODE_0) {
    return Key::Digit0;
  }
  switch (scancode) {
    case SDL_SCANCODE_GRAVE:
      return Key::Backquote;
    case SDL_SCANCODE_BACKSLASH:
      return Key::Backslash;
    case SDL_SCANCODE_LEFTBRACKET:
      return Key::BracketLeft;
    case SDL_SCANCODE_RIGHTBRACKET:
      return Key::BracketRight;
    case SDL_SCANCODE_COMMA:
      return Key::Comma;
    case SDL_SCANCODE_EQUALS:
      return Key::Equal;
    case SDL_SCANCODE_MINUS:
      return Key::Minus;
    case SDL_SCANCODE_PERIOD:
      return Key::Period;
    case SDL_SCANCODE_APOSTROPHE:
      return Key::Quote;
    case SDL_SCANCODE_SEMICOLON:
      return Key::Semicolon;
    case SDL_SCANCODE_SLASH:
      return Key::Slash;
    case SDL_SCANCODE_SPACE:
      return Key::Space;
    case SDL_SCANCODE_LALT:
      return Key::AltLeft;
    case SDL_SCANCODE_RALT:
      return Key::AltRight;
    case SDL_SCANCODE_BACKSPACE:
      return Key::Backspace;
    case SDL_SCANCODE_CAPSLOCK:
      return Key::CapsLock;
    case SDL_SCANCODE_APPLICATION:
      return Key::ContextMenu;
    case SDL_SCANCODE_LCTRL:
      return Key::ControlLeft;
    case SDL_SCANCODE_RCTRL:
      return Key::ControlRight;
    case SDL_SCANCODE_RETURN:
      return Key::Enter;
    case SDL_SCANCODE_LGUI:
      return Key::MetaLeft;
    case SDL_SCANCODE_RGUI:
      return Key::MetaRight;
    case SDL_SCANCODE_LSHIFT:
      return Key::ShiftLeft;
    case SDL_SCANCODE_RSHIFT:
      return Key::ShiftRight;
    case SDL_SCANCODE_TAB:
      return Key::Tab;
    case SDL_SCANCODE_DELETE:
      return Key::Delete;
    case SDL_SCANCODE_END:
      return Key::End;
    case SDL_SCANCODE_HOME:
      return Key::Home;
    case SDL_SCANCODE_INSERT:
      return Key::Insert;
    case SDL_SCANCODE_PAGEDOWN:
      return Key::PageDown;
    case SDL_SCANCODE_PAGEUP:
      return Key::PageUp;
    case SDL_SCANCODE_DOWN:
      return Key::ArrowDown;
    case SDL_SCANCODE_LEFT:
      return Key::ArrowLeft;
    case SDL_SCANCODE_RIGHT:
      return Key::ArrowRight;
    case SDL_SCANCODE_UP:
      return Key::ArrowUp;
    case SDL_SCANCODE_ESCAPE:
      return Key::Escape;
    case SDL_SCANCODE_PRINTSCREEN:
      return Key::PrintScreen;
    case SDL_SCANCODE_SCROLLLOCK:
      return Key::ScrollLock;
    case SDL_SCANCODE_PAUSE:
      return Key::Pause;
    case SDL_SCANCODE_NUMLOCKCLEAR:
      return Key::NumLock;
    default:
      break;
  }
  // F1..F12 and the numeric keypad are contiguous in SDL and in the Key enum.
  if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12) {
    const auto offset = static_cast<std::uint8_t>(scancode - SDL_SCANCODE_F1);
    return static_cast<Key>(static_cast<std::uint8_t>(Key::F1) + offset);
  }
  if (scancode >= SDL_SCANCODE_KP_1 && scancode <= SDL_SCANCODE_KP_9) {
    const auto offset = static_cast<std::uint8_t>(scancode - SDL_SCANCODE_KP_1);
    return static_cast<Key>(static_cast<std::uint8_t>(Key::Numpad1) + offset);
  }
  if (scancode == SDL_SCANCODE_KP_0) {
    return Key::Numpad0;
  }
  switch (scancode) {
    case SDL_SCANCODE_KP_PLUS:
      return Key::NumpadAdd;
    case SDL_SCANCODE_KP_MINUS:
      return Key::NumpadSubtract;
    case SDL_SCANCODE_KP_MULTIPLY:
      return Key::NumpadMultiply;
    case SDL_SCANCODE_KP_DIVIDE:
      return Key::NumpadDivide;
    case SDL_SCANCODE_KP_PERIOD:
      return Key::NumpadDecimal;
    case SDL_SCANCODE_KP_ENTER:
      return Key::NumpadEnter;
    case SDL_SCANCODE_KP_EQUALS:
      return Key::NumpadEqual;
    default:
      return Key::Unidentified;
  }
}

KeyMods map_mods(Uint16 mod, SDL_Scancode scancode) {
  KeyMods out;
  out.shift = (mod & KMOD_SHIFT) != 0;
  out.ctrl = (mod & KMOD_CTRL) != 0;
  out.alt = (mod & KMOD_ALT) != 0;
  out.super = (mod & KMOD_GUI) != 0;
  out.caps_lock = (mod & KMOD_CAPS) != 0;
  out.num_lock = (mod & KMOD_NUM) != 0;
  out.shift_right = (mod & KMOD_RSHIFT) != 0 || scancode == SDL_SCANCODE_RSHIFT;
  out.ctrl_right = (mod & KMOD_RCTRL) != 0 || scancode == SDL_SCANCODE_RCTRL;
  out.alt_right = (mod & KMOD_RALT) != 0 || scancode == SDL_SCANCODE_RALT;
  out.super_right = (mod & KMOD_RGUI) != 0 || scancode == SDL_SCANCODE_RGUI;
  return out;
}

std::uint32_t unshifted_codepoint(Key key) {
  const auto value = static_cast<std::uint8_t>(key);
  if (key >= Key::A && key <= Key::Z) {
    return static_cast<std::uint32_t>('a' + (value - static_cast<std::uint8_t>(Key::A)));
  }
  if (key >= Key::Digit0 && key <= Key::Digit9) {
    // The enum runs Digit0..Digit9; the codepoints run '0'..'9'.
    return static_cast<std::uint32_t>('0' + (value - static_cast<std::uint8_t>(Key::Digit0)));
  }
  switch (key) {
    case Key::Backquote:
      return '`';
    case Key::Backslash:
      return '\\';
    case Key::BracketLeft:
      return '[';
    case Key::BracketRight:
      return ']';
    case Key::Comma:
      return ',';
    case Key::Equal:
      return '=';
    case Key::Minus:
      return '-';
    case Key::Period:
      return '.';
    case Key::Quote:
      return '\'';
    case Key::Semicolon:
      return ';';
    case Key::Slash:
      return '/';
    case Key::Space:
      return ' ';
    default:
      return 0;
  }
}

char shifted_ascii(char ch, char base) {
  switch (ch) {
    case '`':
      return '~';
    case '1':
      return '!';
    case '2':
      return '@';
    case '3':
      return '#';
    case '4':
      return '$';
    case '5':
      return '%';
    case '6':
      return '^';
    case '7':
      return '&';
    case '8':
      return '*';
    case '9':
      return '(';
    case '0':
      return ')';
    case '-':
      return '_';
    case '=':
      return '+';
    case '[':
      return '{';
    case ']':
      return '}';
    case '\\':
      return '|';
    case ';':
      return ':';
    case '\'':
      return '"';
    case ',':
      return '<';
    case '.':
      return '>';
    case '/':
      return '?';
    default:
      if (ch >= 'a' && ch <= 'z') {
        return static_cast<char>(ch - 'a' + 'A');
      }
      return base;
  }
}

std::string key_text(Key key, bool shift) {
  const std::uint32_t codepoint = unshifted_codepoint(key);
  if (codepoint == 0 || codepoint > 0x7f) {
    return {};
  }
  auto ch = static_cast<char>(codepoint);
  if (shift) {
    ch = shifted_ascii(ch, ch);
  }
  return {ch};
}

}  // namespace

bool is_quit_shortcut(const SDL_KeyboardEvent& event) {
  const bool ctrl = (event.keysym.mod & KMOD_CTRL) != 0;
  const bool shift = (event.keysym.mod & KMOD_SHIFT) != 0;
  return ctrl && shift && (event.keysym.sym == SDLK_q || event.keysym.scancode == SDL_SCANCODE_Q);
}

// A printable key is one SDL delivers as text through SDL_TEXTINPUT: the
// letters, digits, punctuation and space. Everything else (arrows, function
// keys, Enter, ...) must be forwarded by the encoder on keydown alone.
bool is_printable_key(Key key) { return unshifted_codepoint(key) != 0; }

bool has_text_modifier(const KeyMods& mods) { return mods.ctrl || mods.alt || mods.super; }

KeyEvent map_sdl_key_event(const SDL_KeyboardEvent& event, bool release) {
  KeyEvent out;
  out.key = map_scancode(event.keysym.scancode);
  out.action = release ? KeyAction::Release : (event.repeat ? KeyAction::Repeat : KeyAction::Press);
  out.mods = map_mods(event.keysym.mod, event.keysym.scancode);
  out.unshifted_codepoint = unshifted_codepoint(out.key);
  if (!release && is_printable_key(out.key)) {
    out.text = key_text(out.key, out.mods.shift);
  }
  return out;
}

KeyEvent map_sdl_text_event(const SDL_TextInputEvent& event) {
  KeyEvent out;
  out.key = Key::Unidentified;
  out.action = KeyAction::Press;
  out.text.assign(event.text);
  return out;
}

KeyMods map_sdl_mods(Uint16 mod, SDL_Scancode scancode) { return map_mods(mod, scancode); }

MouseButton map_sdl_mouse_button(Uint8 button) {
  switch (button) {
    case SDL_BUTTON_LEFT:
      return MouseButton::Left;
    case SDL_BUTTON_RIGHT:
      return MouseButton::Right;
    case SDL_BUTTON_MIDDLE:
      return MouseButton::Middle;
    case SDL_BUTTON_X1:
      return MouseButton::Four;
    case SDL_BUTTON_X2:
      return MouseButton::Five;
    default:
      return MouseButton::None;
  }
}

}  // namespace zordak
