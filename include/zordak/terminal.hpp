#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zordak {

/// 8-bit RGB color.
struct Color {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;

  friend bool operator==(const Color&, const Color&) = default;
};

/// Where a style color comes from.
enum class ColorSource : std::uint8_t { None, Palette, Rgb };

/// A style color: unset, a palette index, or a direct RGB value.
struct StyleColor {
  ColorSource source = ColorSource::None;
  std::uint8_t palette = 0;
  Color rgb{};

  friend bool operator==(const StyleColor&, const StyleColor&) = default;
};

enum class UnderlineStyle : std::uint8_t { None, Single, Double, Curly, Dotted, Dashed };

/// Visual style of a terminal cell.
struct Style {
  StyleColor fg;
  StyleColor bg;
  StyleColor underline_color;
  bool bold = false;
  bool italic = false;
  bool faint = false;
  bool blink = false;
  bool inverse = false;
  bool invisible = false;
  bool strikethrough = false;
  bool overline = false;
  UnderlineStyle underline = UnderlineStyle::None;
};

/// How a cell occupies columns in the grid.
enum class CellWidth : std::uint8_t {
  /// Normal single-column cell.
  Narrow,
  /// First cell of a double-width character.
  Wide,
  /// Padding cell after a wide character; do not draw it.
  SpacerTail,
  /// Padding cell at the end of a soft-wrapped line; do not draw it.
  SpacerHead,
};

/// One terminal cell: its UTF-8 grapheme cluster (empty when blank), style,
/// width class, and selection state.
struct Cell {
  std::string graphemes;
  Style style;
  CellWidth width = CellWidth::Narrow;
  bool selected = false;
};

/// A row of cells captured from the render state.
struct Row {
  /// Position relative to the top of the viewport (negative for overscan rows).
  std::int32_t viewport_y = 0;
  bool dirty = false;
  std::vector<Cell> cells;
};

enum class CursorStyle : std::uint8_t { Bar, Block, Underline, HollowBlock };

struct Cursor {
  /// Whether the cursor is inside the viewport; x/y are only meaningful if so.
  bool viewport_has_value = false;
  std::uint16_t x = 0;
  std::uint16_t y = 0;
  bool wide_tail = false;
  bool visible = false;
  bool blinking = false;
  bool password_input = false;
  CursorStyle style = CursorStyle::Block;
};

/// Terminal colors for the frame: defaults, optional explicit cursor color,
/// and the active 256-color palette.
struct Colors {
  Color background{};
  Color foreground{};
  std::optional<Color> cursor;
  std::array<Color, 256> palette{};
};

enum class RenderDirty : std::uint8_t { Clean, Partial, Full };

/// Owned copy of one rendered frame. Independent of the terminal and render
/// state it was captured from.
struct RenderSnapshot {
  std::uint16_t cols = 0;
  std::uint16_t rows = 0;
  RenderDirty dirty = RenderDirty::Clean;
  Colors colors;
  Cursor cursor;
  std::vector<Row> grid;
};

/// RAII wrapper around a libghostty-vt terminal emulator.
///
/// Keeps the C library isolated: callers only see the plain C++ types above.
class Terminal {
 public:
  /// Creates a terminal with the given grid size. Throws std::runtime_error on
  /// allocation failure.
  Terminal(std::uint16_t cols, std::uint16_t rows);
  ~Terminal();

  Terminal(Terminal&&) noexcept;
  Terminal& operator=(Terminal&&) noexcept;
  Terminal(const Terminal&) = delete;
  Terminal& operator=(const Terminal&) = delete;

  /// Feeds raw VT bytes into the terminal parser.
  void vt_write(std::string_view bytes);

  /// Resizes the grid; reflows the primary screen and updates pixel dimensions.
  void resize(std::uint16_t cols, std::uint16_t rows, std::uint32_t cell_width_px = 0,
              std::uint32_t cell_height_px = 0);

  /// Resets terminal state, keeping the current dimensions.
  void reset();

  /// Sets the cursor shape restored by DECSCUSR 0 (default cursor style).
  void set_default_cursor_style(CursorStyle style);

  /// Overrides the terminal's default foreground/background colors.
  void set_foreground_color(Color color);
  void set_background_color(Color color);

  /// Scrolls the viewport by delta rows (negative scrolls up into scrollback).
  void scroll_viewport_delta(std::intptr_t delta_rows);

  /// Whether a DEC private (or ANSI) mode is currently enabled.
  [[nodiscard]] bool mode_enabled(std::uint16_t mode, bool ansi = false) const;

  /// Whether any mouse tracking mode (X10/normal/button/any) is enabled.
  [[nodiscard]] bool mouse_tracking_enabled() const;

  /// Whether the alternate screen buffer is active.
  [[nodiscard]] bool alternate_screen_active() const;

  /// Callback for terminal responses written back to the PTY (DSR, DA, etc.).
  void set_write_pty_callback(std::function<void(std::string_view)> callback);

  /// Callback when the terminal receives BEL.
  void set_bell_callback(std::function<void()> callback);

  /// Callback when OSC 0/2 changes the title; receives the current title.
  void set_title_changed_callback(std::function<void(std::string_view)> callback);

  /// Callback for XTWINOPS size queries / mode 2048 reports. Return true and
  /// fill the outputs to answer; false ignores the query.
  using SizeCallback = std::function<bool(std::uint16_t& rows, std::uint16_t& cols,
                                          std::uint32_t& cell_width, std::uint32_t& cell_height)>;
  void set_size_callback(SizeCallback callback);

  enum class ClipboardLocation : std::uint8_t { Standard, Selection, Primary };
  struct ClipboardContent {
    std::string mime;
    std::string data;
  };

  /// Clipboard read callback: return true and fill `out` if the requested MIME
  /// representation is available.
  using ClipboardReadCallback = std::function<bool(std::string_view mime, std::string& out)>;
  /// Clipboard write callback: empty `contents` clears the destination; return
  /// true on success.
  using ClipboardWriteCallback = std::function<bool(ClipboardLocation location,
                                                    const std::vector<ClipboardContent>& contents)>;
  void set_clipboard_read_callback(ClipboardReadCallback callback);
  void set_clipboard_write_callback(ClipboardWriteCallback callback);

  enum class PasteOutcome : std::uint8_t { Pasted, Empty, UnsafeRejected, Error };
  /// Pastes text through the terminal's modes (bracketed paste, Kitty paste
  /// events) by streaming encoded output to the write_pty callback.
  [[nodiscard]] PasteOutcome paste(std::string_view text, bool allow_unsafe = false);

  /// Sets/replaces the active selection using viewport cell coordinates.
  void set_selection(int start_col, int start_row, int end_col, int end_row,
                     bool rectangle = false);
  void clear_selection();
  [[nodiscard]] bool has_selection() const;
  /// Plain text of the active selection (empty when none).
  [[nodiscard]] std::string selection_text() const;

  [[nodiscard]] std::uint16_t cols() const;
  [[nodiscard]] std::uint16_t rows() const;
  [[nodiscard]] std::size_t scrollback_rows() const;

  /// Dumps the active screen as plain text (formatter defaults: trailing spaces
  /// trimmed).
  [[nodiscard]] std::string plain_text() const;

 private:
  friend class RenderState;
  friend class KeyEncoder;
  friend class MouseEncoder;

  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// Key event phase.
enum class KeyAction : std::uint8_t { Press, Repeat, Release };

/// Keyboard modifier state (with optional right-side bits).
struct KeyMods {
  bool shift = false;
  bool ctrl = false;
  bool alt = false;
  bool super = false;
  bool caps_lock = false;
  bool num_lock = false;
  bool shift_right = false;
  bool ctrl_right = false;
  bool alt_right = false;
  bool super_right = false;
};

/// Layout-independent physical keys mapped to libghostty-vt keys.
enum class Key : std::uint8_t {
  Unidentified,
  A,
  B,
  C,
  D,
  E,
  F,
  G,
  H,
  I,
  J,
  K,
  L,
  M,
  N,
  O,
  P,
  Q,
  R,
  S,
  T,
  U,
  V,
  W,
  X,
  Y,
  Z,
  Digit0,
  Digit1,
  Digit2,
  Digit3,
  Digit4,
  Digit5,
  Digit6,
  Digit7,
  Digit8,
  Digit9,
  Backquote,
  Backslash,
  BracketLeft,
  BracketRight,
  Comma,
  Equal,
  IntlBackslash,
  IntlRo,
  IntlYen,
  Minus,
  Period,
  Quote,
  Semicolon,
  Slash,
  Space,
  AltLeft,
  AltRight,
  Backspace,
  CapsLock,
  ContextMenu,
  ControlLeft,
  ControlRight,
  Enter,
  MetaLeft,
  MetaRight,
  ShiftLeft,
  ShiftRight,
  Tab,
  Delete,
  End,
  Home,
  Insert,
  PageDown,
  PageUp,
  ArrowDown,
  ArrowLeft,
  ArrowRight,
  ArrowUp,
  Escape,
  PrintScreen,
  ScrollLock,
  Pause,
  NumLock,
  F1,
  F2,
  F3,
  F4,
  F5,
  F6,
  F7,
  F8,
  F9,
  F10,
  F11,
  F12,
  Numpad0,
  Numpad1,
  Numpad2,
  Numpad3,
  Numpad4,
  Numpad5,
  Numpad6,
  Numpad7,
  Numpad8,
  Numpad9,
  NumpadAdd,
  NumpadSubtract,
  NumpadMultiply,
  NumpadDivide,
  NumpadDecimal,
  NumpadEnter,
  NumpadEqual,
};

/// Key event passed to the terminal key encoder.
struct KeyEvent {
  Key key = Key::Unidentified;
  KeyAction action = KeyAction::Press;
  KeyMods mods;
  /// UTF-8 text associated with the key (TextInput/IME or Alt combos).
  std::string text;
  /// Unshifted Unicode codepoint for the physical key, 0 if unknown.
  std::uint32_t unshifted_codepoint = 0;
};

/// RAII wrapper around libghostty-vt's terminal key encoder.
class KeyEncoder {
 public:
  KeyEncoder();
  ~KeyEncoder();

  KeyEncoder(KeyEncoder&&) noexcept;
  KeyEncoder& operator=(KeyEncoder&&) noexcept;
  KeyEncoder(const KeyEncoder&) = delete;
  KeyEncoder& operator=(const KeyEncoder&) = delete;

  /// Refreshes encoder options from the terminal's current input modes.
  void sync_from_terminal(const Terminal& terminal);

  /// Encodes a key event into bytes to write to the PTY (empty if none).
  [[nodiscard]] std::string encode(const KeyEvent& event) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// Encodes focus gained/lost (mode 1004) sequences: CSI I / CSI O.
[[nodiscard]] std::string encode_focus_event(bool gained);

enum class MouseAction : std::uint8_t { Press, Release, Motion };

enum class MouseButton : std::uint8_t {
  None,
  Left,
  Right,
  Middle,
  Four,
  Five,
  Six,
  Seven,
  Eight,
  Nine,
  Ten,
  Eleven,
};

/// Mouse event in surface-space pixels, with keyboard modifiers.
struct MouseEvent {
  MouseAction action = MouseAction::Press;
  MouseButton button = MouseButton::None;
  KeyMods mods;
  float x = 0.0f;
  float y = 0.0f;
};

/// RAII wrapper around libghostty-vt's mouse encoder.
class MouseEncoder {
 public:
  MouseEncoder();
  ~MouseEncoder();

  MouseEncoder(MouseEncoder&&) noexcept;
  MouseEncoder& operator=(MouseEncoder&&) noexcept;
  MouseEncoder(const MouseEncoder&) = delete;
  MouseEncoder& operator=(const MouseEncoder&) = delete;

  /// Refreshes tracking mode and output format from the terminal.
  void sync_from_terminal(const Terminal& terminal);

  /// Sets the surface/cell geometry used to map pixels to cells.
  void set_size(std::uint32_t screen_width, std::uint32_t screen_height, std::uint32_t cell_width,
                std::uint32_t cell_height);

  /// Whether any mouse button is currently pressed (for drag/motion events).
  void set_any_button_pressed(bool pressed);

  /// Whether to skip motion events that stay in the same cell.
  void set_track_last_cell(bool enabled);

  /// Drops the remembered motion cell.
  void reset();

  /// Encodes a mouse event into bytes for the PTY (empty if not reported).
  [[nodiscard]] std::string encode(const MouseEvent& event);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// RAII wrapper around a libghostty-vt render state. Owns the row and cell
/// iterators used to read snapshots.
class RenderState {
 public:
  /// Allocates an empty render state. Throws std::runtime_error on failure.
  RenderState();
  ~RenderState();

  RenderState(RenderState&&) noexcept;
  RenderState& operator=(RenderState&&) noexcept;
  RenderState(const RenderState&) = delete;
  RenderState& operator=(const RenderState&) = delete;

  /// Updates the render state from the terminal's current screen.
  void update(const Terminal& terminal);

  /// Copies the current rows, cells, colors, and cursor into plain C++ values.
  [[nodiscard]] RenderSnapshot snapshot() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace zordak
