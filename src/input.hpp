#pragma once

#include <SDL.h>

#include "zordak/terminal.hpp"

namespace zordak {

/// App quit shortcut: Ctrl+Shift+Q (never steals plain Esc or Ctrl+Q).
[[nodiscard]] bool is_quit_shortcut(const SDL_KeyboardEvent& event);

/// Maps an SDL key event to a libghostty-vt key event (press/repeat/release).
[[nodiscard]] KeyEvent map_sdl_key_event(const SDL_KeyboardEvent& event, bool release);

/// Maps SDL_TEXTINPUT/IME text to an unidentified key event carrying UTF-8.
[[nodiscard]] KeyEvent map_sdl_text_event(const SDL_TextInputEvent& event);

[[nodiscard]] bool is_printable_key(Key key);
[[nodiscard]] bool has_text_modifier(const KeyMods& mods);

/// Maps SDL modifier flags to flat modifier state.
[[nodiscard]] KeyMods map_sdl_mods(Uint16 mod, SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN);

/// Maps an SDL mouse button number to the terminal mouse button.
[[nodiscard]] MouseButton map_sdl_mouse_button(Uint8 button);

}  // namespace zordak
