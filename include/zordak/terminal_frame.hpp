#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "zordak/terminal.hpp"

namespace zordak {

/// Renderer-ready cell: the terminal cell's text and style plus resolved RGB
/// colors. Spacer cells (width SpacerTail/SpacerHead) must not be drawn.
struct FrameCell {
  std::string graphemes;
  CellWidth width = CellWidth::Narrow;
  bool selected = false;
  Style style;

  /// Resolved foreground color: style fg (or default), inverse applied, faint
  /// blended halfway toward bg.
  Color fg{};
  /// Resolved background color: style bg (or default), inverse applied.
  Color bg{};
  /// Resolved underline color; defaults to the resolved foreground color.
  Color underline{};
};

/// One row of a TerminalFrame.
struct FrameRow {
  std::int32_t viewport_y = 0;
  bool dirty = false;
  std::vector<FrameCell> cells;
};

/// Owned CPU grid model for the renderer, built from a RenderSnapshot.
///
/// Conversion contract from RenderSnapshot:
/// - Every cell keeps its UTF-8 graphemes, width class, selection flag, and
///   full Style flags/colors.
/// - fg/bg resolve each StyleColor: None uses colors.foreground/background,
///   Palette uses colors.palette[index], Rgb uses the direct RGB value.
/// - Inverse swaps the resolved fg and bg.
/// - Faint blends the resolved fg halfway toward the resolved bg per channel:
///   (fg + bg + 1) / 2.
/// - Underline color resolves like fg/bg, defaulting to the resolved fg.
struct TerminalFrame {
  std::uint16_t cols = 0;
  std::uint16_t rows = 0;
  RenderDirty dirty = RenderDirty::Clean;
  Colors colors;
  Cursor cursor;
  std::vector<FrameRow> grid;

  /// True when the renderer should redraw the whole frame.
  [[nodiscard]] bool full_redraw() const { return dirty == RenderDirty::Full; }

  /// Converts a render snapshot into a renderer-ready frame.
  [[nodiscard]] static TerminalFrame from_snapshot(const RenderSnapshot& snapshot);
};

}  // namespace zordak
