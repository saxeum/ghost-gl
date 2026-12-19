#include "zordak/terminal_frame.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace zordak {
namespace {

Color resolve(const StyleColor& color, const Colors& colors, Color fallback) {
  switch (color.source) {
    case ColorSource::Palette:
      return colors.palette[color.palette];
    case ColorSource::Rgb:
      return color.rgb;
    case ColorSource::None:
    default:
      return fallback;
  }
}

Color blend_half(Color fg, Color bg) {
  return Color{
      static_cast<std::uint8_t>((static_cast<int>(fg.r) + bg.r + 1) / 2),
      static_cast<std::uint8_t>((static_cast<int>(fg.g) + bg.g + 1) / 2),
      static_cast<std::uint8_t>((static_cast<int>(fg.b) + bg.b + 1) / 2),
  };
}

}  // namespace

TerminalFrame TerminalFrame::from_snapshot(const RenderSnapshot& snapshot) {
  TerminalFrame frame;
  frame.cols = snapshot.cols;
  frame.rows = snapshot.rows;
  frame.dirty = snapshot.dirty;
  frame.colors = snapshot.colors;
  frame.cursor = snapshot.cursor;
  frame.grid.reserve(snapshot.grid.size());

  for (const Row& row : snapshot.grid) {
    FrameRow out_row;
    out_row.viewport_y = row.viewport_y;
    out_row.dirty = row.dirty;
    out_row.cells.reserve(row.cells.size());

    for (const Cell& cell : row.cells) {
      FrameCell out;
      out.graphemes = cell.graphemes;
      out.width = cell.width;
      out.selected = cell.selected;
      out.style = cell.style;

      Color fg = resolve(cell.style.fg, snapshot.colors, snapshot.colors.foreground);
      Color bg = resolve(cell.style.bg, snapshot.colors, snapshot.colors.background);
      if (cell.style.inverse) std::swap(fg, bg);
      if (cell.style.faint) fg = blend_half(fg, bg);
      out.fg = fg;
      out.bg = bg;
      out.underline = resolve(cell.style.underline_color, snapshot.colors, out.fg);

      out_row.cells.push_back(std::move(out));
    }

    frame.grid.push_back(std::move(out_row));
  }

  return frame;
}

}  // namespace zordak
