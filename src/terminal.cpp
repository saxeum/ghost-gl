#include "zordak/terminal.hpp"

#include <ghostty/vt.h>

#include <stdexcept>
#include <utility>

namespace zordak {
namespace {

void check(GhosttyResult result, const char* what) {
  if (result != GHOSTTY_SUCCESS) {
    throw std::runtime_error(std::string(what) + " failed: " + std::to_string(result));
  }
}

Color to_color(GhosttyColorRgb rgb) { return Color{rgb.r, rgb.g, rgb.b}; }

StyleColor to_style_color(GhosttyStyleColor color) {
  StyleColor out;
  switch (color.tag) {
    case GHOSTTY_STYLE_COLOR_PALETTE:
      out.source = ColorSource::Palette;
      out.palette = color.value.palette;
      break;
    case GHOSTTY_STYLE_COLOR_RGB:
      out.source = ColorSource::Rgb;
      out.rgb = to_color(color.value.rgb);
      break;
    case GHOSTTY_STYLE_COLOR_NONE:
    default:
      out.source = ColorSource::None;
      break;
  }
  return out;
}

UnderlineStyle to_underline(int underline) {
  switch (underline) {
    case GHOSTTY_SGR_UNDERLINE_SINGLE:
      return UnderlineStyle::Single;
    case GHOSTTY_SGR_UNDERLINE_DOUBLE:
      return UnderlineStyle::Double;
    case GHOSTTY_SGR_UNDERLINE_CURLY:
      return UnderlineStyle::Curly;
    case GHOSTTY_SGR_UNDERLINE_DOTTED:
      return UnderlineStyle::Dotted;
    case GHOSTTY_SGR_UNDERLINE_DASHED:
      return UnderlineStyle::Dashed;
    case GHOSTTY_SGR_UNDERLINE_NONE:
    default:
      return UnderlineStyle::None;
  }
}

Style to_style(GhosttyStyle style) {
  Style out;
  out.fg = to_style_color(style.fg_color);
  out.bg = to_style_color(style.bg_color);
  out.underline_color = to_style_color(style.underline_color);
  out.bold = (style.flags & GHOSTTY_STYLE_FLAG_BOLD) != 0;
  out.italic = (style.flags & GHOSTTY_STYLE_FLAG_ITALIC) != 0;
  out.faint = (style.flags & GHOSTTY_STYLE_FLAG_FAINT) != 0;
  out.blink = (style.flags & GHOSTTY_STYLE_FLAG_BLINK) != 0;
  out.inverse = (style.flags & GHOSTTY_STYLE_FLAG_INVERSE) != 0;
  out.invisible = (style.flags & GHOSTTY_STYLE_FLAG_INVISIBLE) != 0;
  out.strikethrough = (style.flags & GHOSTTY_STYLE_FLAG_STRIKETHROUGH) != 0;
  out.overline = (style.flags & GHOSTTY_STYLE_FLAG_OVERLINE) != 0;
  out.underline = to_underline(GHOSTTY_STYLE_UNDERLINE(style));
  return out;
}

CellWidth to_cell_width(GhosttyCellWide wide) {
  switch (wide) {
    case GHOSTTY_CELL_WIDE_WIDE:
      return CellWidth::Wide;
    case GHOSTTY_CELL_WIDE_SPACER_TAIL:
      return CellWidth::SpacerTail;
    case GHOSTTY_CELL_WIDE_SPACER_HEAD:
      return CellWidth::SpacerHead;
    case GHOSTTY_CELL_WIDE_NARROW:
    default:
      return CellWidth::Narrow;
  }
}

GhosttyCursorStyle from_cursor_style(CursorStyle style) {
  switch (style) {
    case CursorStyle::Bar:
      return GHOSTTY_CURSOR_STYLE_BAR;
    case CursorStyle::Underline:
      return GHOSTTY_CURSOR_STYLE_UNDERLINE;
    case CursorStyle::HollowBlock:
      return GHOSTTY_CURSOR_STYLE_BLOCK_HOLLOW;
    case CursorStyle::Block:
    default:
      return GHOSTTY_CURSOR_STYLE_BLOCK;
  }
}

CursorStyle to_cursor_style(GhosttyCursorStyle style) {
  switch (style) {
    case GHOSTTY_CURSOR_STYLE_BAR:
      return CursorStyle::Bar;
    case GHOSTTY_CURSOR_STYLE_UNDERLINE:
      return CursorStyle::Underline;
    case GHOSTTY_CURSOR_STYLE_BLOCK_HOLLOW:
      return CursorStyle::HollowBlock;
    case GHOSTTY_CURSOR_STYLE_BLOCK:
    default:
      return CursorStyle::Block;
  }
}

std::string cell_text(GhosttyRenderStateRowCells cells) {
  GhosttyBuffer buf{};
  GhosttyResult result = ghostty_render_state_row_cells_get(
      cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_UTF8, &buf);
  if (result == GHOSTTY_SUCCESS && buf.len == 0) return {};
  if (result != GHOSTTY_OUT_OF_SPACE) {
    throw std::runtime_error("reading cell graphemes failed: " + std::to_string(result));
  }
  std::string text(buf.len, '\0');
  GhosttyBuffer out{reinterpret_cast<std::uint8_t*>(text.data()), text.size(), 0};
  check(ghostty_render_state_row_cells_get(
            cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_UTF8, &out),
        "reading cell graphemes");
  text.resize(out.len);
  return text;
}

GhosttyKey to_ghostty_key(Key key) {
  switch (key) {
    case Key::A:
      return GHOSTTY_KEY_A;
    case Key::B:
      return GHOSTTY_KEY_B;
    case Key::C:
      return GHOSTTY_KEY_C;
    case Key::D:
      return GHOSTTY_KEY_D;
    case Key::E:
      return GHOSTTY_KEY_E;
    case Key::F:
      return GHOSTTY_KEY_F;
    case Key::G:
      return GHOSTTY_KEY_G;
    case Key::H:
      return GHOSTTY_KEY_H;
    case Key::I:
      return GHOSTTY_KEY_I;
    case Key::J:
      return GHOSTTY_KEY_J;
    case Key::K:
      return GHOSTTY_KEY_K;
    case Key::L:
      return GHOSTTY_KEY_L;
    case Key::M:
      return GHOSTTY_KEY_M;
    case Key::N:
      return GHOSTTY_KEY_N;
    case Key::O:
      return GHOSTTY_KEY_O;
    case Key::P:
      return GHOSTTY_KEY_P;
    case Key::Q:
      return GHOSTTY_KEY_Q;
    case Key::R:
      return GHOSTTY_KEY_R;
    case Key::S:
      return GHOSTTY_KEY_S;
    case Key::T:
      return GHOSTTY_KEY_T;
    case Key::U:
      return GHOSTTY_KEY_U;
    case Key::V:
      return GHOSTTY_KEY_V;
    case Key::W:
      return GHOSTTY_KEY_W;
    case Key::X:
      return GHOSTTY_KEY_X;
    case Key::Y:
      return GHOSTTY_KEY_Y;
    case Key::Z:
      return GHOSTTY_KEY_Z;
    case Key::Digit0:
      return GHOSTTY_KEY_DIGIT_0;
    case Key::Digit1:
      return GHOSTTY_KEY_DIGIT_1;
    case Key::Digit2:
      return GHOSTTY_KEY_DIGIT_2;
    case Key::Digit3:
      return GHOSTTY_KEY_DIGIT_3;
    case Key::Digit4:
      return GHOSTTY_KEY_DIGIT_4;
    case Key::Digit5:
      return GHOSTTY_KEY_DIGIT_5;
    case Key::Digit6:
      return GHOSTTY_KEY_DIGIT_6;
    case Key::Digit7:
      return GHOSTTY_KEY_DIGIT_7;
    case Key::Digit8:
      return GHOSTTY_KEY_DIGIT_8;
    case Key::Digit9:
      return GHOSTTY_KEY_DIGIT_9;
    case Key::Backquote:
      return GHOSTTY_KEY_BACKQUOTE;
    case Key::Backslash:
      return GHOSTTY_KEY_BACKSLASH;
    case Key::BracketLeft:
      return GHOSTTY_KEY_BRACKET_LEFT;
    case Key::BracketRight:
      return GHOSTTY_KEY_BRACKET_RIGHT;
    case Key::Comma:
      return GHOSTTY_KEY_COMMA;
    case Key::Equal:
      return GHOSTTY_KEY_EQUAL;
    case Key::IntlBackslash:
      return GHOSTTY_KEY_INTL_BACKSLASH;
    case Key::IntlRo:
      return GHOSTTY_KEY_INTL_RO;
    case Key::IntlYen:
      return GHOSTTY_KEY_INTL_YEN;
    case Key::Minus:
      return GHOSTTY_KEY_MINUS;
    case Key::Period:
      return GHOSTTY_KEY_PERIOD;
    case Key::Quote:
      return GHOSTTY_KEY_QUOTE;
    case Key::Semicolon:
      return GHOSTTY_KEY_SEMICOLON;
    case Key::Slash:
      return GHOSTTY_KEY_SLASH;
    case Key::Space:
      return GHOSTTY_KEY_SPACE;
    case Key::AltLeft:
      return GHOSTTY_KEY_ALT_LEFT;
    case Key::AltRight:
      return GHOSTTY_KEY_ALT_RIGHT;
    case Key::Backspace:
      return GHOSTTY_KEY_BACKSPACE;
    case Key::CapsLock:
      return GHOSTTY_KEY_CAPS_LOCK;
    case Key::ContextMenu:
      return GHOSTTY_KEY_CONTEXT_MENU;
    case Key::ControlLeft:
      return GHOSTTY_KEY_CONTROL_LEFT;
    case Key::ControlRight:
      return GHOSTTY_KEY_CONTROL_RIGHT;
    case Key::Enter:
      return GHOSTTY_KEY_ENTER;
    case Key::MetaLeft:
      return GHOSTTY_KEY_META_LEFT;
    case Key::MetaRight:
      return GHOSTTY_KEY_META_RIGHT;
    case Key::ShiftLeft:
      return GHOSTTY_KEY_SHIFT_LEFT;
    case Key::ShiftRight:
      return GHOSTTY_KEY_SHIFT_RIGHT;
    case Key::Tab:
      return GHOSTTY_KEY_TAB;
    case Key::Delete:
      return GHOSTTY_KEY_DELETE;
    case Key::End:
      return GHOSTTY_KEY_END;
    case Key::Home:
      return GHOSTTY_KEY_HOME;
    case Key::Insert:
      return GHOSTTY_KEY_INSERT;
    case Key::PageDown:
      return GHOSTTY_KEY_PAGE_DOWN;
    case Key::PageUp:
      return GHOSTTY_KEY_PAGE_UP;
    case Key::ArrowDown:
      return GHOSTTY_KEY_ARROW_DOWN;
    case Key::ArrowLeft:
      return GHOSTTY_KEY_ARROW_LEFT;
    case Key::ArrowRight:
      return GHOSTTY_KEY_ARROW_RIGHT;
    case Key::ArrowUp:
      return GHOSTTY_KEY_ARROW_UP;
    case Key::Escape:
      return GHOSTTY_KEY_ESCAPE;
    case Key::PrintScreen:
      return GHOSTTY_KEY_PRINT_SCREEN;
    case Key::ScrollLock:
      return GHOSTTY_KEY_SCROLL_LOCK;
    case Key::Pause:
      return GHOSTTY_KEY_PAUSE;
    case Key::NumLock:
      return GHOSTTY_KEY_NUM_LOCK;
    case Key::F1:
      return GHOSTTY_KEY_F1;
    case Key::F2:
      return GHOSTTY_KEY_F2;
    case Key::F3:
      return GHOSTTY_KEY_F3;
    case Key::F4:
      return GHOSTTY_KEY_F4;
    case Key::F5:
      return GHOSTTY_KEY_F5;
    case Key::F6:
      return GHOSTTY_KEY_F6;
    case Key::F7:
      return GHOSTTY_KEY_F7;
    case Key::F8:
      return GHOSTTY_KEY_F8;
    case Key::F9:
      return GHOSTTY_KEY_F9;
    case Key::F10:
      return GHOSTTY_KEY_F10;
    case Key::F11:
      return GHOSTTY_KEY_F11;
    case Key::F12:
      return GHOSTTY_KEY_F12;
    case Key::Numpad0:
      return GHOSTTY_KEY_NUMPAD_0;
    case Key::Numpad1:
      return GHOSTTY_KEY_NUMPAD_1;
    case Key::Numpad2:
      return GHOSTTY_KEY_NUMPAD_2;
    case Key::Numpad3:
      return GHOSTTY_KEY_NUMPAD_3;
    case Key::Numpad4:
      return GHOSTTY_KEY_NUMPAD_4;
    case Key::Numpad5:
      return GHOSTTY_KEY_NUMPAD_5;
    case Key::Numpad6:
      return GHOSTTY_KEY_NUMPAD_6;
    case Key::Numpad7:
      return GHOSTTY_KEY_NUMPAD_7;
    case Key::Numpad8:
      return GHOSTTY_KEY_NUMPAD_8;
    case Key::Numpad9:
      return GHOSTTY_KEY_NUMPAD_9;
    case Key::NumpadAdd:
      return GHOSTTY_KEY_NUMPAD_ADD;
    case Key::NumpadSubtract:
      return GHOSTTY_KEY_NUMPAD_SUBTRACT;
    case Key::NumpadMultiply:
      return GHOSTTY_KEY_NUMPAD_MULTIPLY;
    case Key::NumpadDivide:
      return GHOSTTY_KEY_NUMPAD_DIVIDE;
    case Key::NumpadDecimal:
      return GHOSTTY_KEY_NUMPAD_DECIMAL;
    case Key::NumpadEnter:
      return GHOSTTY_KEY_NUMPAD_ENTER;
    case Key::NumpadEqual:
      return GHOSTTY_KEY_NUMPAD_EQUAL;
    case Key::Unidentified:
    default:
      return GHOSTTY_KEY_UNIDENTIFIED;
  }
}

GhosttyMods to_ghostty_mods(const KeyMods& mods) {
  GhosttyMods out = 0;
  if (mods.shift) out |= GHOSTTY_MODS_SHIFT;
  if (mods.ctrl) out |= GHOSTTY_MODS_CTRL;
  if (mods.alt) out |= GHOSTTY_MODS_ALT;
  if (mods.super) out |= GHOSTTY_MODS_SUPER;
  if (mods.caps_lock) out |= GHOSTTY_MODS_CAPS_LOCK;
  if (mods.num_lock) out |= GHOSTTY_MODS_NUM_LOCK;
  if (mods.shift && mods.shift_right) out |= GHOSTTY_MODS_SHIFT_SIDE;
  if (mods.ctrl && mods.ctrl_right) out |= GHOSTTY_MODS_CTRL_SIDE;
  if (mods.alt && mods.alt_right) out |= GHOSTTY_MODS_ALT_SIDE;
  if (mods.super && mods.super_right) out |= GHOSTTY_MODS_SUPER_SIDE;
  return out;
}

GhosttyMouseAction to_ghostty_mouse_action(MouseAction action) {
  switch (action) {
    case MouseAction::Release:
      return GHOSTTY_MOUSE_ACTION_RELEASE;
    case MouseAction::Motion:
      return GHOSTTY_MOUSE_ACTION_MOTION;
    case MouseAction::Press:
    default:
      return GHOSTTY_MOUSE_ACTION_PRESS;
  }
}

GhosttyMouseButton to_ghostty_mouse_button(MouseButton button) {
  switch (button) {
    case MouseButton::Left:
      return GHOSTTY_MOUSE_BUTTON_LEFT;
    case MouseButton::Right:
      return GHOSTTY_MOUSE_BUTTON_RIGHT;
    case MouseButton::Middle:
      return GHOSTTY_MOUSE_BUTTON_MIDDLE;
    case MouseButton::Four:
      return GHOSTTY_MOUSE_BUTTON_FOUR;
    case MouseButton::Five:
      return GHOSTTY_MOUSE_BUTTON_FIVE;
    case MouseButton::Six:
      return GHOSTTY_MOUSE_BUTTON_SIX;
    case MouseButton::Seven:
      return GHOSTTY_MOUSE_BUTTON_SEVEN;
    case MouseButton::Eight:
      return GHOSTTY_MOUSE_BUTTON_EIGHT;
    case MouseButton::Nine:
      return GHOSTTY_MOUSE_BUTTON_NINE;
    case MouseButton::Ten:
      return GHOSTTY_MOUSE_BUTTON_TEN;
    case MouseButton::Eleven:
      return GHOSTTY_MOUSE_BUTTON_ELEVEN;
    case MouseButton::None:
    default:
      return GHOSTTY_MOUSE_BUTTON_UNKNOWN;
  }
}

GhosttyKeyAction to_ghostty_action(KeyAction action) {
  switch (action) {
    case KeyAction::Release:
      return GHOSTTY_KEY_ACTION_RELEASE;
    case KeyAction::Repeat:
      return GHOSTTY_KEY_ACTION_REPEAT;
    case KeyAction::Press:
    default:
      return GHOSTTY_KEY_ACTION_PRESS;
  }
}

}  // namespace

struct Terminal::Impl {
  GhosttyTerminal handle = nullptr;
  std::function<void(std::string_view)> write_pty;
  std::function<void()> bell;
  std::function<void(std::string_view)> title_changed;
  Terminal::SizeCallback size;
  Terminal::ClipboardReadCallback clipboard_read;
  Terminal::ClipboardWriteCallback clipboard_write;

  ~Impl() {
    if (handle != nullptr) ghostty_terminal_free(handle);
  }

  static void on_write_pty(GhosttyTerminal, void* userdata, const std::uint8_t* data,
                           std::size_t len) {
    auto* self = static_cast<Impl*>(userdata);
    if (!self->write_pty || data == nullptr || len == 0) return;
    self->write_pty(std::string_view(reinterpret_cast<const char*>(data), len));
  }

  static void on_bell(GhosttyTerminal, void* userdata) {
    auto* self = static_cast<Impl*>(userdata);
    if (self->bell) self->bell();
  }

  static void on_title_changed(GhosttyTerminal terminal, void* userdata) {
    auto* self = static_cast<Impl*>(userdata);
    if (!self->title_changed) return;
    GhosttyString title{};
    if (ghostty_terminal_get(terminal, GHOSTTY_TERMINAL_DATA_TITLE, &title) == GHOSTTY_SUCCESS &&
        title.ptr != nullptr) {
      self->title_changed(std::string_view(reinterpret_cast<const char*>(title.ptr), title.len));
    } else {
      self->title_changed(std::string_view{});
    }
  }

  static Terminal::ClipboardLocation from_clipboard_location(GhosttyClipboardLocation loc) {
    switch (loc) {
      case GHOSTTY_CLIPBOARD_LOCATION_SELECTION:
        return Terminal::ClipboardLocation::Selection;
      case GHOSTTY_CLIPBOARD_LOCATION_PRIMARY:
        return Terminal::ClipboardLocation::Primary;
      case GHOSTTY_CLIPBOARD_LOCATION_STANDARD:
      default:
        return Terminal::ClipboardLocation::Standard;
    }
  }

  static void on_clipboard_write(GhosttyTerminal, void* userdata,
                                 const GhosttyClipboardWrite* write) {
    auto* self = static_cast<Impl*>(userdata);
    if (write == nullptr) return;
    std::vector<Terminal::ClipboardContent> contents;
    contents.reserve(write->contents_len);
    for (std::size_t i = 0; i < write->contents_len; ++i) {
      const GhosttyClipboardContent& content = write->contents[i];
      Terminal::ClipboardContent copy;
      if (content.mime.ptr != nullptr) {
        copy.mime.assign(reinterpret_cast<const char*>(content.mime.ptr), content.mime.len);
      }
      if (content.data.ptr != nullptr) {
        copy.data.assign(reinterpret_cast<const char*>(content.data.ptr), content.data.len);
      }
      contents.push_back(std::move(copy));
    }
    bool ok = false;
    if (self->clipboard_write) {
      ok = self->clipboard_write(from_clipboard_location(write->location), contents);
    }
    if (write->reply != nullptr) {
      GhosttyClipboardWriteReply reply = GHOSTTY_INIT_SIZED(GhosttyClipboardWriteReply);
      reply.result = ok ? GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS
                        : (self->clipboard_write ? GHOSTTY_CLIPBOARD_WRITE_RESULT_DENIED
                                                 : GHOSTTY_CLIPBOARD_WRITE_RESULT_UNSUPPORTED);
      reply.remember = false;
      write->reply(write, &reply);
    }
  }

  static void on_clipboard_read(GhosttyTerminal, void* userdata, const GhosttyClipboardRead* read) {
    auto* self = static_cast<Impl*>(userdata);
    if (read == nullptr) return;
    std::vector<std::string> mimes;
    std::vector<std::string> datas;
    if (self->clipboard_read && read->mimes_len > 0) {
      for (std::size_t i = 0; i < read->mimes_len; ++i) {
        const GhosttyString& mime = read->mimes[i];
        const std::string_view mime_view =
            mime.ptr != nullptr
                ? std::string_view(reinterpret_cast<const char*>(mime.ptr), mime.len)
                : std::string_view{};
        std::string data;
        if (self->clipboard_read(mime_view, data)) {
          mimes.emplace_back(mime_view);
          datas.push_back(std::move(data));
        }
      }
    }
    std::vector<GhosttyClipboardContent> contents;
    contents.reserve(mimes.size());
    for (std::size_t i = 0; i < mimes.size(); ++i) {
      GhosttyClipboardContent content{};
      content.mime.ptr = reinterpret_cast<const std::uint8_t*>(mimes[i].data());
      content.mime.len = mimes[i].size();
      content.data.ptr = reinterpret_cast<const std::uint8_t*>(datas[i].data());
      content.data.len = datas[i].size();
      contents.push_back(content);
    }
    static constexpr char kTextMime[] = "text/plain";
    GhosttyString available{};
    available.ptr = reinterpret_cast<const std::uint8_t*>(kTextMime);
    available.len = sizeof(kTextMime) - 1;
    if (read->reply != nullptr) {
      GhosttyClipboardReadReply reply = GHOSTTY_INIT_SIZED(GhosttyClipboardReadReply);
      reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_SUCCESS;
      reply.contents = contents.empty() ? nullptr : contents.data();
      reply.contents_len = contents.size();
      reply.available = read->list ? &available : nullptr;
      reply.available_len = read->list ? 1 : 0;
      reply.remember = false;
      read->reply(read, &reply);
    }
  }

  static bool on_size(GhosttyTerminal, void* userdata, GhosttySizeReportSize* out) {
    auto* self = static_cast<Impl*>(userdata);
    if (!self->size || out == nullptr) return false;
    std::uint16_t rows = 0;
    std::uint16_t cols = 0;
    std::uint32_t cell_width = 0;
    std::uint32_t cell_height = 0;
    if (!self->size(rows, cols, cell_width, cell_height)) return false;
    out->rows = rows;
    out->columns = cols;
    out->cell_width = cell_width;
    out->cell_height = cell_height;
    return true;
  }

  static bool on_device_attributes(GhosttyTerminal, void*, GhosttyDeviceAttributes*) {
    // Return false so the library answers with its default VT220 attributes.
    return false;
  }

  static GhosttyString on_xtversion(GhosttyTerminal, void*) {
    static constexpr char kVersion[] = "zordak 0.1.0";
    GhosttyString result{};
    result.ptr = reinterpret_cast<const std::uint8_t*>(kVersion);
    result.len = sizeof(kVersion) - 1;
    return result;
  }

  static bool on_color_scheme(GhosttyTerminal, void*, GhosttyColorScheme* out_scheme) {
    if (out_scheme != nullptr) *out_scheme = GHOSTTY_COLOR_SCHEME_DARK;
    return true;
  }
};

Terminal::Terminal(std::uint16_t cols, std::uint16_t rows) : impl_(std::make_unique<Impl>()) {
  check(ghostty_terminal_new(nullptr, &impl_->handle, cols, rows), "ghostty_terminal_new");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_USERDATA, impl_.get()),
        "ghostty_terminal_set(userdata)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_WRITE_PTY,
                             reinterpret_cast<const void*>(&Impl::on_write_pty)),
        "ghostty_terminal_set(write_pty)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_BELL,
                             reinterpret_cast<const void*>(&Impl::on_bell)),
        "ghostty_terminal_set(bell)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_TITLE_CHANGED,
                             reinterpret_cast<const void*>(&Impl::on_title_changed)),
        "ghostty_terminal_set(title_changed)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_SIZE,
                             reinterpret_cast<const void*>(&Impl::on_size)),
        "ghostty_terminal_set(size)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_DEVICE_ATTRIBUTES,
                             reinterpret_cast<const void*>(&Impl::on_device_attributes)),
        "ghostty_terminal_set(device_attributes)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_XTVERSION,
                             reinterpret_cast<const void*>(&Impl::on_xtversion)),
        "ghostty_terminal_set(xtversion)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_COLOR_SCHEME,
                             reinterpret_cast<const void*>(&Impl::on_color_scheme)),
        "ghostty_terminal_set(color_scheme)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_CLIPBOARD_WRITE,
                             reinterpret_cast<const void*>(&Impl::on_clipboard_write)),
        "ghostty_terminal_set(clipboard_write)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_CLIPBOARD_READ,
                             reinterpret_cast<const void*>(&Impl::on_clipboard_read)),
        "ghostty_terminal_set(clipboard_read)");
}

Terminal::~Terminal() = default;
Terminal::Terminal(Terminal&&) noexcept = default;
Terminal& Terminal::operator=(Terminal&&) noexcept = default;

void Terminal::vt_write(std::string_view bytes) {
  if (bytes.empty()) return;
  ghostty_terminal_vt_write(impl_->handle, reinterpret_cast<const std::uint8_t*>(bytes.data()),
                            bytes.size());
}

void Terminal::resize(std::uint16_t cols, std::uint16_t rows, std::uint32_t cell_width_px,
                      std::uint32_t cell_height_px) {
  check(ghostty_terminal_resize(impl_->handle, cols, rows, cell_width_px, cell_height_px),
        "ghostty_terminal_resize");
}

void Terminal::reset() { ghostty_terminal_reset(impl_->handle); }

void Terminal::scroll_viewport_delta(std::intptr_t delta_rows) {
  GhosttyTerminalScrollViewport behavior{};
  behavior.tag = GHOSTTY_TERMINAL_SCROLL_VIEWPORT_DELTA;
  behavior.value.delta = delta_rows;
  check(ghostty_terminal_scroll_viewport(impl_->handle, behavior),
        "ghostty_terminal_scroll_viewport(delta)");
}

bool Terminal::mode_enabled(std::uint16_t mode, bool ansi) const {
  GhosttyTerminalModeConfig config{};
  config.mode = ghostty_mode_new(mode, ansi);
  config.value = false;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_MODE, &config),
        "ghostty_terminal_get(mode)");
  return config.value;
}

bool Terminal::mouse_tracking_enabled() const {
  bool value = false;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_MOUSE_TRACKING, &value),
        "ghostty_terminal_get(mouse_tracking)");
  return value;
}

bool Terminal::alternate_screen_active() const {
  GhosttyTerminalScreen screen = GHOSTTY_TERMINAL_SCREEN_PRIMARY;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_ACTIVE_SCREEN, &screen),
        "ghostty_terminal_get(active_screen)");
  return screen == GHOSTTY_TERMINAL_SCREEN_ALTERNATE;
}

void Terminal::set_clipboard_read_callback(ClipboardReadCallback callback) {
  impl_->clipboard_read = std::move(callback);
}

void Terminal::set_clipboard_write_callback(ClipboardWriteCallback callback) {
  impl_->clipboard_write = std::move(callback);
}

Terminal::PasteOutcome Terminal::paste(std::string_view text, bool allow_unsafe) {
  struct ReaderContext {
    std::string_view text;
  } context{text};
  const GhosttyMimeReader reader{
      +[](void* userdata, GhosttyString, GhosttyWriter writer) -> bool {
        const auto* ctx = static_cast<const ReaderContext*>(userdata);
        if (ctx->text.empty()) return true;
        return writer.write(writer.userdata,
                            reinterpret_cast<const std::uint8_t*>(ctx->text.data()),
                            ctx->text.size());
      },
      &context,
  };
  static constexpr char kTextMime[] = "text/plain";
  GhosttyString mime{};
  mime.ptr = reinterpret_cast<const std::uint8_t*>(kTextMime);
  mime.len = sizeof(kTextMime) - 1;

  GhosttyPaste paste = GHOSTTY_INIT_SIZED(GhosttyPaste);
  paste.location = GHOSTTY_CLIPBOARD_LOCATION_STANDARD;
  paste.source = GHOSTTY_PASTE_SOURCE_CLIPBOARD;
  paste.mimes = &mime;
  paste.mimes_len = 1;
  paste.reader = reader;
  paste.allow_unsafe = allow_unsafe;
  bool pasted = false;
  const GhosttyResult result = ghostty_terminal_paste(impl_->handle, &paste, &pasted);
  if (result == GHOSTTY_SUCCESS) {
    return pasted ? PasteOutcome::Pasted : PasteOutcome::Empty;
  }
  if (result == GHOSTTY_REJECTED) {
    return PasteOutcome::UnsafeRejected;
  }
  return PasteOutcome::Error;
}

void Terminal::set_selection(int start_col, int start_row, int end_col, int end_row,
                             bool rectangle) {
  GhosttyPoint start{};
  start.tag = GHOSTTY_POINT_TAG_VIEWPORT;
  start.value.coordinate.x = static_cast<std::uint16_t>(std::max(0, start_col));
  start.value.coordinate.y = static_cast<std::uint32_t>(std::max(0, start_row));
  GhosttyPoint end{};
  end.tag = GHOSTTY_POINT_TAG_VIEWPORT;
  end.value.coordinate.x = static_cast<std::uint16_t>(std::max(0, end_col));
  end.value.coordinate.y = static_cast<std::uint32_t>(std::max(0, end_row));

  GhosttySelection selection{};
  check(ghostty_terminal_grid_ref(impl_->handle, start, &selection.start),
        "ghostty_terminal_grid_ref(selection start)");
  check(ghostty_terminal_grid_ref(impl_->handle, end, &selection.end),
        "ghostty_terminal_grid_ref(selection end)");
  selection.rectangle = rectangle;
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_SELECTION, &selection),
        "ghostty_terminal_set(selection)");
}

void Terminal::clear_selection() {
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_SELECTION, nullptr),
        "ghostty_terminal_set(clear selection)");
}

bool Terminal::has_selection() const {
  GhosttySelection selection{};
  const GhosttyResult result =
      ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_SELECTION, &selection);
  if (result == GHOSTTY_NO_VALUE) return false;
  check(result, "ghostty_terminal_get(selection)");
  return true;
}

std::string Terminal::selection_text() const {
  GhosttySelection selection{};
  const GhosttyResult result =
      ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_SELECTION, &selection);
  if (result == GHOSTTY_NO_VALUE) return {};
  check(result, "ghostty_terminal_get(selection)");

  GhosttyFormatter formatter = nullptr;
  check(ghostty_formatter_terminal_new(nullptr, &formatter, impl_->handle),
        "ghostty_formatter_terminal_new");
  struct Guard {
    GhosttyFormatter formatter;
    ~Guard() {
      if (formatter != nullptr) ghostty_formatter_free(formatter);
    }
  } guard{formatter};
  check(ghostty_formatter_set(formatter, GHOSTTY_FORMATTER_OPT_SELECTION, &selection),
        "ghostty_formatter_set(selection)");
  const bool unwrap = true;
  check(ghostty_formatter_set(formatter, GHOSTTY_FORMATTER_OPT_UNWRAP, &unwrap),
        "ghostty_formatter_set(unwrap)");

  std::uint8_t* ptr = nullptr;
  std::size_t len = 0;
  check(ghostty_formatter_format_alloc(formatter, nullptr, &ptr, &len),
        "ghostty_formatter_format_alloc");
  std::string text;
  if (ptr != nullptr) {
    text.assign(reinterpret_cast<const char*>(ptr), len);
    ghostty_free(nullptr, ptr, len);
  }
  return text;
}

void Terminal::set_foreground_color(Color color) {
  const GhosttyColorRgb rgb{color.r, color.g, color.b};
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_COLOR_FOREGROUND, &rgb),
        "ghostty_terminal_set(foreground_color)");
}

void Terminal::set_background_color(Color color) {
  const GhosttyColorRgb rgb{color.r, color.g, color.b};
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_COLOR_BACKGROUND, &rgb),
        "ghostty_terminal_set(background_color)");
}

void Terminal::set_default_cursor_style(CursorStyle style) {
  const GhosttyCursorStyle cursor_style = from_cursor_style(style);
  check(
      ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_DEFAULT_CURSOR_STYLE, &cursor_style),
      "ghostty_terminal_set(default_cursor_style)");
}

void Terminal::set_write_pty_callback(std::function<void(std::string_view)> callback) {
  impl_->write_pty = std::move(callback);
}

void Terminal::set_bell_callback(std::function<void()> callback) {
  impl_->bell = std::move(callback);
}

void Terminal::set_title_changed_callback(std::function<void(std::string_view)> callback) {
  impl_->title_changed = std::move(callback);
}

void Terminal::set_size_callback(SizeCallback callback) { impl_->size = std::move(callback); }

std::uint16_t Terminal::cols() const {
  std::uint16_t value = 0;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_COLS, &value),
        "ghostty_terminal_get(cols)");
  return value;
}

std::uint16_t Terminal::rows() const {
  std::uint16_t value = 0;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_ROWS, &value),
        "ghostty_terminal_get(rows)");
  return value;
}

std::size_t Terminal::scrollback_rows() const {
  std::size_t value = 0;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_SCROLLBACK_ROWS, &value),
        "ghostty_terminal_get(scrollback_rows)");
  return value;
}

std::string Terminal::plain_text() const {
  GhosttyFormatter formatter = nullptr;
  check(ghostty_formatter_terminal_new(nullptr, &formatter, impl_->handle),
        "ghostty_formatter_terminal_new");
  std::uint8_t* ptr = nullptr;
  std::size_t len = 0;
  const GhosttyResult result = ghostty_formatter_format_alloc(formatter, nullptr, &ptr, &len);
  ghostty_formatter_free(formatter);
  check(result, "ghostty_formatter_format_alloc");
  std::string text;
  if (ptr != nullptr) {
    text.assign(reinterpret_cast<const char*>(ptr), len);
    ghostty_free(nullptr, ptr, len);
  }
  return text;
}

struct RenderState::Impl {
  GhosttyRenderState state = nullptr;
  GhosttyRenderStateRowIterator rows = nullptr;
  GhosttyRenderStateRowCells cells = nullptr;

  ~Impl() {
    if (cells != nullptr) ghostty_render_state_row_cells_free(cells);
    if (rows != nullptr) ghostty_render_state_row_iterator_free(rows);
    if (state != nullptr) ghostty_render_state_free(state);
  }
};

RenderState::RenderState() : impl_(std::make_unique<Impl>()) {
  check(ghostty_render_state_new(nullptr, &impl_->state), "ghostty_render_state_new");
  check(ghostty_render_state_row_iterator_new(nullptr, &impl_->rows),
        "ghostty_render_state_row_iterator_new");
  check(ghostty_render_state_row_cells_new(nullptr, &impl_->cells),
        "ghostty_render_state_row_cells_new");
}

RenderState::~RenderState() = default;
RenderState::RenderState(RenderState&&) noexcept = default;
RenderState& RenderState::operator=(RenderState&&) noexcept = default;

void RenderState::update(const Terminal& terminal) {
  check(ghostty_render_state_update(impl_->state, terminal.impl_->handle),
        "ghostty_render_state_update");
}

RenderSnapshot RenderState::snapshot() const {
  RenderSnapshot snapshot;
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_COLS, &snapshot.cols),
        "render_state_get(cols)");
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_ROWS, &snapshot.rows),
        "render_state_get(rows)");

  GhosttyRenderStateDirty dirty = GHOSTTY_RENDER_STATE_DIRTY_FALSE;
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_DIRTY, &dirty),
        "render_state_get(dirty)");
  switch (dirty) {
    case GHOSTTY_RENDER_STATE_DIRTY_PARTIAL:
      snapshot.dirty = RenderDirty::Partial;
      break;
    case GHOSTTY_RENDER_STATE_DIRTY_FULL:
      snapshot.dirty = RenderDirty::Full;
      break;
    case GHOSTTY_RENDER_STATE_DIRTY_FALSE:
    default:
      snapshot.dirty = RenderDirty::Clean;
      break;
  }

  GhosttyRenderStateColors colors = GHOSTTY_INIT_SIZED(GhosttyRenderStateColors);
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_COLORS, &colors),
        "render_state_get(colors)");
  snapshot.colors.background = to_color(colors.background);
  snapshot.colors.foreground = to_color(colors.foreground);
  if (colors.cursor_has_value) snapshot.colors.cursor = to_color(colors.cursor);
  for (std::size_t i = 0; i < snapshot.colors.palette.size(); ++i) {
    snapshot.colors.palette[i] = to_color(colors.palette[i]);
  }

  GhosttyRenderStateCursor cursor = GHOSTTY_INIT_SIZED(GhosttyRenderStateCursor);
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_CURSOR, &cursor),
        "render_state_get(cursor)");
  snapshot.cursor.viewport_has_value = cursor.viewport_has_value;
  if (cursor.viewport_has_value) {
    snapshot.cursor.x = cursor.viewport_x;
    snapshot.cursor.y = cursor.viewport_y;
    snapshot.cursor.wide_tail = cursor.wide_tail;
  }
  snapshot.cursor.visible = cursor.visible;
  snapshot.cursor.blinking = cursor.blinking;
  snapshot.cursor.password_input = cursor.password_input;
  snapshot.cursor.style = to_cursor_style(cursor.visual_style);

  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_ROW_ITERATOR,
                                 static_cast<void*>(&impl_->rows)),
        "render_state_get(row_iterator)");

  while (ghostty_render_state_row_iterator_next(impl_->rows)) {
    Row row;
    bool row_dirty = false;
    check(ghostty_render_state_row_get(impl_->rows, GHOSTTY_RENDER_STATE_ROW_DATA_VIEWPORT_Y,
                                       &row.viewport_y),
          "render_state_row_get(viewport_y)");
    check(
        ghostty_render_state_row_get(impl_->rows, GHOSTTY_RENDER_STATE_ROW_DATA_DIRTY, &row_dirty),
        "render_state_row_get(dirty)");
    row.dirty = row_dirty;
    check(ghostty_render_state_row_get(impl_->rows, GHOSTTY_RENDER_STATE_ROW_DATA_CELLS,
                                       static_cast<void*>(&impl_->cells)),
          "render_state_row_get(cells)");
    while (ghostty_render_state_row_cells_next(impl_->cells)) {
      Cell cell;
      GhosttyStyle style{};
      check(ghostty_render_state_row_cells_get(impl_->cells,
                                               GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_STYLE, &style),
            "render_state_row_cells_get(style)");
      cell.style = to_style(style);
      GhosttyCell raw = 0;
      check(ghostty_render_state_row_cells_get(impl_->cells,
                                               GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_RAW, &raw),
            "render_state_row_cells_get(raw)");
      GhosttyCellWide wide = GHOSTTY_CELL_WIDE_NARROW;
      check(ghostty_cell_get(raw, GHOSTTY_CELL_DATA_WIDE, &wide), "ghostty_cell_get(wide)");
      cell.width = to_cell_width(wide);
      bool selected = false;
      check(ghostty_render_state_row_cells_get(
                impl_->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_SELECTED, &selected),
            "render_state_row_cells_get(selected)");
      cell.selected = selected;
      cell.graphemes = cell_text(impl_->cells);
      row.cells.push_back(std::move(cell));
    }
    snapshot.grid.push_back(std::move(row));
  }

  return snapshot;
}

struct KeyEncoder::Impl {
  GhosttyKeyEncoder encoder = nullptr;

  ~Impl() {
    if (encoder != nullptr) ghostty_key_encoder_free(encoder);
  }
};

KeyEncoder::KeyEncoder() : impl_(std::make_unique<Impl>()) {
  check(ghostty_key_encoder_new(nullptr, &impl_->encoder), "ghostty_key_encoder_new");
}

KeyEncoder::~KeyEncoder() = default;
KeyEncoder::KeyEncoder(KeyEncoder&&) noexcept = default;
KeyEncoder& KeyEncoder::operator=(KeyEncoder&&) noexcept = default;

void KeyEncoder::sync_from_terminal(const Terminal& terminal) {
  check(ghostty_key_encoder_set_from_terminal(impl_->encoder, terminal.impl_->handle),
        "ghostty_key_encoder_set_from_terminal");
}

std::string KeyEncoder::encode(const KeyEvent& event) const {
  GhosttyKeyEvent key_event = nullptr;
  check(ghostty_key_event_new(nullptr, &key_event), "ghostty_key_event_new");
  struct Guard {
    GhosttyKeyEvent event;
    ~Guard() {
      if (event != nullptr) ghostty_key_event_free(event);
    }
  } guard{key_event};

  check(ghostty_key_event_set_key(key_event, to_ghostty_key(event.key)), "key_event_set_key");
  check(ghostty_key_event_set_action(key_event, to_ghostty_action(event.action)),
        "key_event_set_action");
  check(ghostty_key_event_set_mods(key_event, to_ghostty_mods(event.mods)), "key_event_set_mods");
  if (!event.text.empty()) {
    const GhosttyString text{reinterpret_cast<const std::uint8_t*>(event.text.data()),
                             event.text.size()};
    check(ghostty_key_event_set_utf8(key_event, text), "key_event_set_utf8");
  }
  if (event.unshifted_codepoint != 0) {
    check(ghostty_key_event_set_unshifted_codepoint(key_event, event.unshifted_codepoint),
          "key_event_set_unshifted_codepoint");
  }

  std::size_t needed = 0;
  GhosttyResult result = ghostty_key_encoder_encode(impl_->encoder, key_event, nullptr, 0, &needed);
  if (result == GHOSTTY_SUCCESS) {
    return {};
  }
  if (result != GHOSTTY_OUT_OF_SPACE) {
    check(result, "ghostty_key_encoder_encode(size)");
  }
  std::string out(needed, '\0');
  std::size_t written = 0;
  check(
      ghostty_key_encoder_encode(impl_->encoder, key_event,
                                 reinterpret_cast<std::uint8_t*>(out.data()), out.size(), &written),
      "ghostty_key_encoder_encode");
  out.resize(written);
  return out;
}

std::string encode_focus_event(bool gained) {
  const GhosttyFocusEvent event = gained ? GHOSTTY_FOCUS_GAINED : GHOSTTY_FOCUS_LOST;
  std::size_t needed = 0;
  GhosttyResult result = ghostty_focus_encode(event, nullptr, 0, &needed);
  if (result == GHOSTTY_SUCCESS) {
    return {};
  }
  if (result != GHOSTTY_OUT_OF_SPACE) {
    check(result, "ghostty_focus_encode(size)");
  }
  std::string out(needed, '\0');
  std::size_t written = 0;
  check(ghostty_focus_encode(event, reinterpret_cast<std::uint8_t*>(out.data()), out.size(),
                             &written),
        "ghostty_focus_encode");
  out.resize(written);
  return out;
}

struct MouseEncoder::Impl {
  GhosttyMouseEncoder encoder = nullptr;

  ~Impl() {
    if (encoder != nullptr) ghostty_mouse_encoder_free(encoder);
  }
};

MouseEncoder::MouseEncoder() : impl_(std::make_unique<Impl>()) {
  check(ghostty_mouse_encoder_new(nullptr, &impl_->encoder), "ghostty_mouse_encoder_new");
}

MouseEncoder::~MouseEncoder() = default;
MouseEncoder::MouseEncoder(MouseEncoder&&) noexcept = default;
MouseEncoder& MouseEncoder::operator=(MouseEncoder&&) noexcept = default;

void MouseEncoder::sync_from_terminal(const Terminal& terminal) {
  check(ghostty_mouse_encoder_set_from_terminal(impl_->encoder, terminal.impl_->handle),
        "ghostty_mouse_encoder_set_from_terminal");
}

void MouseEncoder::set_size(std::uint32_t screen_width, std::uint32_t screen_height,
                            std::uint32_t cell_width, std::uint32_t cell_height) {
  GhosttyMouseEncoderSize size = GHOSTTY_INIT_SIZED(GhosttyMouseEncoderSize);
  size.screen_width = screen_width;
  size.screen_height = screen_height;
  size.cell_width = cell_width;
  size.cell_height = cell_height;
  size.padding_top = 0;
  size.padding_bottom = 0;
  size.padding_left = 0;
  size.padding_right = 0;
  check(ghostty_mouse_encoder_set(impl_->encoder, GHOSTTY_MOUSE_ENCODER_OPT_SIZE, &size),
        "ghostty_mouse_encoder_set(size)");
}

void MouseEncoder::set_any_button_pressed(bool pressed) {
  check(ghostty_mouse_encoder_set(impl_->encoder, GHOSTTY_MOUSE_ENCODER_OPT_ANY_BUTTON_PRESSED,
                                  &pressed),
        "ghostty_mouse_encoder_set(any_button_pressed)");
}

void MouseEncoder::set_track_last_cell(bool enabled) {
  check(ghostty_mouse_encoder_set(impl_->encoder, GHOSTTY_MOUSE_ENCODER_OPT_TRACK_LAST_CELL,
                                  &enabled),
        "ghostty_mouse_encoder_set(track_last_cell)");
}

void MouseEncoder::reset() {
  check(ghostty_mouse_encoder_reset(impl_->encoder), "ghostty_mouse_encoder_reset");
}

std::string MouseEncoder::encode(const MouseEvent& event) {
  GhosttyMouseEvent mouse_event = nullptr;
  check(ghostty_mouse_event_new(nullptr, &mouse_event), "ghostty_mouse_event_new");
  struct Guard {
    GhosttyMouseEvent event;
    ~Guard() {
      if (event != nullptr) ghostty_mouse_event_free(event);
    }
  } guard{mouse_event};

  check(ghostty_mouse_event_set_action(mouse_event, to_ghostty_mouse_action(event.action)),
        "mouse_event_set_action");
  if (event.button == MouseButton::None) {
    check(ghostty_mouse_event_clear_button(mouse_event), "mouse_event_clear_button");
  } else {
    check(ghostty_mouse_event_set_button(mouse_event, to_ghostty_mouse_button(event.button)),
          "mouse_event_set_button");
  }
  check(ghostty_mouse_event_set_mods(mouse_event, to_ghostty_mods(event.mods)),
        "mouse_event_set_mods");
  const GhosttyMousePosition position{event.x, event.y};
  check(ghostty_mouse_event_set_position(mouse_event, position), "mouse_event_set_position");

  std::size_t needed = 0;
  GhosttyResult result =
      ghostty_mouse_encoder_encode(impl_->encoder, mouse_event, nullptr, 0, &needed);
  if (result == GHOSTTY_SUCCESS) {
    return {};
  }
  if (result != GHOSTTY_OUT_OF_SPACE) {
    check(result, "ghostty_mouse_encoder_encode(size)");
  }
  std::string out(needed, '\0');
  std::size_t written = 0;
  check(ghostty_mouse_encoder_encode(impl_->encoder, mouse_event,
                                     reinterpret_cast<std::uint8_t*>(out.data()), out.size(),
                                     &written),
        "ghostty_mouse_encoder_encode");
  out.resize(written);
  return out;
}

}  // namespace zordak
