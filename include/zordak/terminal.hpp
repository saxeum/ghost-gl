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

  /// Scrolls the viewport by delta rows (negative scrolls up into scrollback).
  void scroll_viewport_delta(std::intptr_t delta_rows);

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

  [[nodiscard]] std::uint16_t cols() const;
  [[nodiscard]] std::uint16_t rows() const;
  [[nodiscard]] std::size_t scrollback_rows() const;

  /// Dumps the active screen as plain text (formatter defaults: trailing spaces
  /// trimmed).
  [[nodiscard]] std::string plain_text() const;

 private:
  friend class RenderState;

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
