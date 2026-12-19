#include "input.hpp"

#include <cstring>
#include <string>

namespace zordak {
namespace {

Key map_scancode(SDL_Scancode scancode) {
  switch (scancode) {
    case SDL_SCANCODE_A:
      return Key::A;
    case SDL_SCANCODE_B:
      return Key::B;
    case SDL_SCANCODE_C:
      return Key::C;
    case SDL_SCANCODE_D:
      return Key::D;
    case SDL_SCANCODE_E:
      return Key::E;
    case SDL_SCANCODE_F:
      return Key::F;
    case SDL_SCANCODE_G:
      return Key::G;
    case SDL_SCANCODE_H:
      return Key::H;
    case SDL_SCANCODE_I:
      return Key::I;
    case SDL_SCANCODE_J:
      return Key::J;
    case SDL_SCANCODE_K:
      return Key::K;
    case SDL_SCANCODE_L:
      return Key::L;
    case SDL_SCANCODE_M:
      return Key::M;
    case SDL_SCANCODE_N:
      return Key::N;
    case SDL_SCANCODE_O:
      return Key::O;
    case SDL_SCANCODE_P:
      return Key::P;
    case SDL_SCANCODE_Q:
      return Key::Q;
    case SDL_SCANCODE_R:
      return Key::R;
    case SDL_SCANCODE_S:
      return Key::S;
    case SDL_SCANCODE_T:
      return Key::T;
    case SDL_SCANCODE_U:
      return Key::U;
    case SDL_SCANCODE_V:
      return Key::V;
    case SDL_SCANCODE_W:
      return Key::W;
    case SDL_SCANCODE_X:
      return Key::X;
    case SDL_SCANCODE_Y:
      return Key::Y;
    case SDL_SCANCODE_Z:
      return Key::Z;
    case SDL_SCANCODE_0:
      return Key::Digit0;
    case SDL_SCANCODE_1:
      return Key::Digit1;
    case SDL_SCANCODE_2:
      return Key::Digit2;
    case SDL_SCANCODE_3:
      return Key::Digit3;
    case SDL_SCANCODE_4:
      return Key::Digit4;
    case SDL_SCANCODE_5:
      return Key::Digit5;
    case SDL_SCANCODE_6:
      return Key::Digit6;
    case SDL_SCANCODE_7:
      return Key::Digit7;
    case SDL_SCANCODE_8:
      return Key::Digit8;
    case SDL_SCANCODE_9:
      return Key::Digit9;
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
    case SDL_SCANCODE_F1:
      return Key::F1;
    case SDL_SCANCODE_F2:
      return Key::F2;
    case SDL_SCANCODE_F3:
      return Key::F3;
    case SDL_SCANCODE_F4:
      return Key::F4;
    case SDL_SCANCODE_F5:
      return Key::F5;
    case SDL_SCANCODE_F6:
      return Key::F6;
    case SDL_SCANCODE_F7:
      return Key::F7;
    case SDL_SCANCODE_F8:
      return Key::F8;
    case SDL_SCANCODE_F9:
      return Key::F9;
    case SDL_SCANCODE_F10:
      return Key::F10;
    case SDL_SCANCODE_F11:
      return Key::F11;
    case SDL_SCANCODE_F12:
      return Key::F12;
    case SDL_SCANCODE_KP_0:
      return Key::Numpad0;
    case SDL_SCANCODE_KP_1:
      return Key::Numpad1;
    case SDL_SCANCODE_KP_2:
      return Key::Numpad2;
    case SDL_SCANCODE_KP_3:
      return Key::Numpad3;
    case SDL_SCANCODE_KP_4:
      return Key::Numpad4;
    case SDL_SCANCODE_KP_5:
      return Key::Numpad5;
    case SDL_SCANCODE_KP_6:
      return Key::Numpad6;
    case SDL_SCANCODE_KP_7:
      return Key::Numpad7;
    case SDL_SCANCODE_KP_8:
      return Key::Numpad8;
    case SDL_SCANCODE_KP_9:
      return Key::Numpad9;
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
  switch (key) {
    case Key::A:
      return 'a';
    case Key::B:
      return 'b';
    case Key::C:
      return 'c';
    case Key::D:
      return 'd';
    case Key::E:
      return 'e';
    case Key::F:
      return 'f';
    case Key::G:
      return 'g';
    case Key::H:
      return 'h';
    case Key::I:
      return 'i';
    case Key::J:
      return 'j';
    case Key::K:
      return 'k';
    case Key::L:
      return 'l';
    case Key::M:
      return 'm';
    case Key::N:
      return 'n';
    case Key::O:
      return 'o';
    case Key::P:
      return 'p';
    case Key::Q:
      return 'q';
    case Key::R:
      return 'r';
    case Key::S:
      return 's';
    case Key::T:
      return 't';
    case Key::U:
      return 'u';
    case Key::V:
      return 'v';
    case Key::W:
      return 'w';
    case Key::X:
      return 'x';
    case Key::Y:
      return 'y';
    case Key::Z:
      return 'z';
    case Key::Digit0:
      return '0';
    case Key::Digit1:
      return '1';
    case Key::Digit2:
      return '2';
    case Key::Digit3:
      return '3';
    case Key::Digit4:
      return '4';
    case Key::Digit5:
      return '5';
    case Key::Digit6:
      return '6';
    case Key::Digit7:
      return '7';
    case Key::Digit8:
      return '8';
    case Key::Digit9:
      return '9';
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
  return std::string(1, ch);
}

}  // namespace

bool is_quit_shortcut(const SDL_KeyboardEvent& event) {
  const bool ctrl = (event.keysym.mod & KMOD_CTRL) != 0;
  const bool shift = (event.keysym.mod & KMOD_SHIFT) != 0;
  return ctrl && shift && (event.keysym.sym == SDLK_q || event.keysym.scancode == SDL_SCANCODE_Q);
}

bool is_printable_key(Key key) {
  switch (key) {
    case Key::A:
      return true;
    case Key::B:
      return true;
    case Key::C:
      return true;
    case Key::D:
      return true;
    case Key::E:
      return true;
    case Key::F:
      return true;
    case Key::G:
      return true;
    case Key::H:
      return true;
    case Key::I:
      return true;
    case Key::J:
      return true;
    case Key::K:
      return true;
    case Key::L:
      return true;
    case Key::M:
      return true;
    case Key::N:
      return true;
    case Key::O:
      return true;
    case Key::P:
      return true;
    case Key::Q:
      return true;
    case Key::R:
      return true;
    case Key::S:
      return true;
    case Key::T:
      return true;
    case Key::U:
      return true;
    case Key::V:
      return true;
    case Key::W:
      return true;
    case Key::X:
      return true;
    case Key::Y:
      return true;
    case Key::Z:
      return true;
    case Key::Digit0:
      return true;
    case Key::Digit1:
      return true;
    case Key::Digit2:
      return true;
    case Key::Digit3:
      return true;
    case Key::Digit4:
      return true;
    case Key::Digit5:
      return true;
    case Key::Digit6:
      return true;
    case Key::Digit7:
      return true;
    case Key::Digit8:
      return true;
    case Key::Digit9:
      return true;
    case Key::Backquote:
      return true;
    case Key::Backslash:
      return true;
    case Key::BracketLeft:
      return true;
    case Key::BracketRight:
      return true;
    case Key::Comma:
      return true;
    case Key::Equal:
      return true;
    case Key::Minus:
      return true;
    case Key::Period:
      return true;
    case Key::Quote:
      return true;
    case Key::Semicolon:
      return true;
    case Key::Slash:
      return true;
    case Key::Space:
      return true;
    default:
      return false;
  }
}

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
