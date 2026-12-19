// TerminalFrame conversion: style flags, colour resolution (palette/RGB/
// inverse/faint/underline), wide-cell spacers and the cursor.

#include "harness.hpp"

#include "zordak/terminal.hpp"
#include "zordak/terminal_frame.hpp"

#include <string>

namespace {

using test::expect;
using test::expect_eq;

zordak::Color blend_half(zordak::Color fg, zordak::Color bg) {
  return zordak::Color{
      static_cast<std::uint8_t>((static_cast<int>(fg.r) + bg.r + 1) / 2),
      static_cast<std::uint8_t>((static_cast<int>(fg.g) + bg.g + 1) / 2),
      static_cast<std::uint8_t>((static_cast<int>(fg.b) + bg.b + 1) / 2),
  };
}

/// Renders a terminal once and returns the converted frame.
zordak::TerminalFrame frame_for(zordak::Terminal& terminal, zordak::RenderState& render) {
  render.update(terminal);
  return zordak::TerminalFrame::from_snapshot(render.snapshot());
}

void styles_and_colors_resolve() {
  zordak::Terminal terminal(12, 4);
  // Row 0: default A, bold red B, truecolor C, inverse green D, faint white E,
  // italic + curly underline F.
  terminal.vt_write("A\x1b[1;31mB\x1b[0m");
  terminal.vt_write("\x1b[38;2;10;20;30;48;2;40;50;60mC\x1b[0m");
  terminal.vt_write("\x1b[7;32mD\x1b[0m");
  terminal.vt_write("\x1b[2;37mE\x1b[0m");
  terminal.vt_write("\x1b[3;4:3mF\x1b[0m");
  // Row 1: a double-width character followed by narrow text.
  terminal.vt_write("\x1b[2;1H\xe4\xb8\xadX");
  // Cursor at row 3, col 4 with an underline shape.
  terminal.vt_write("\x1b[4;5H\x1b[3 q\x1b[?25h");

  zordak::RenderState render;
  const zordak::TerminalFrame frame = frame_for(terminal, render);
  expect_eq(frame.cols, 12, "frame cols");
  expect_eq(frame.rows, 4, "frame rows");
  expect_eq(static_cast<long long>(frame.grid.size()), 4, "frame row count");
  expect_eq(static_cast<long long>(frame.grid[0].cells.size()), 12, "frame cell count");

  const zordak::Color default_fg = frame.colors.foreground;
  const zordak::Color default_bg = frame.colors.background;

  const zordak::FrameCell& a = frame.grid[0].cells[0];
  expect_eq(a.graphemes, "A", "default cell text");
  expect(a.width == zordak::CellWidth::Narrow, "default cell is narrow");
  expect(a.fg == default_fg && a.bg == default_bg, "default cell uses the default colours");
  expect(!a.style.bold, "default cell is not bold");

  const zordak::FrameCell& b = frame.grid[0].cells[1];
  expect(b.style.bold, "bold flag survives the conversion");
  expect(b.fg == frame.colors.palette[1], "palette fg resolves against the frame palette");
  expect(b.bg == default_bg, "bold cell keeps the default background");

  const zordak::FrameCell& c = frame.grid[0].cells[2];
  expect(c.fg == zordak::Color{10, 20, 30} && c.bg == zordak::Color{40, 50, 60},
         "truecolor fg/bg resolve to their RGB values");

  const zordak::FrameCell& d = frame.grid[0].cells[3];
  expect(d.style.inverse, "inverse flag survives");
  expect(d.fg == default_bg, "inverse swaps fg to the default background");
  expect(d.bg == frame.colors.palette[2], "inverse swaps bg to the palette green");

  const zordak::FrameCell& e = frame.grid[0].cells[4];
  expect(e.style.faint, "faint flag survives");
  expect(e.fg == blend_half(frame.colors.palette[7], default_bg), "faint fg blends halfway to bg");
  expect(e.bg == default_bg, "faint leaves the background alone");

  const zordak::FrameCell& f = frame.grid[0].cells[5];
  expect(f.style.italic, "italic flag survives");
  expect(f.style.underline == zordak::UnderlineStyle::Curly, "curly underline survives");
  expect(f.underline == f.fg, "underline colour defaults to the resolved fg");

  const zordak::FrameRow& row1 = frame.grid[1];
  expect_eq(row1.cells[0].graphemes, "\xe4\xb8\xad", "wide cell keeps its graphemes");
  expect(row1.cells[0].width == zordak::CellWidth::Wide, "wide cell is marked Wide");
  expect(row1.cells[1].graphemes.empty() && row1.cells[1].width == zordak::CellWidth::SpacerTail,
         "the wide tail is an empty SpacerTail cell");
  expect_eq(row1.cells[2].graphemes, "X", "text after a wide cell follows it");
  expect(row1.cells[2].width == zordak::CellWidth::Narrow, "text after a wide cell is narrow");

  expect(frame.cursor.viewport_has_value, "cursor is inside the viewport");
  expect_eq(frame.cursor.x, 4, "cursor x");
  expect_eq(frame.cursor.y, 3, "cursor y");
  expect(frame.cursor.visible, "cursor visible");
  expect(frame.cursor.style == zordak::CursorStyle::Underline, "underline cursor shape");
}

void explicit_underline_color_and_selection() {
  zordak::Terminal terminal(8, 2);
  terminal.vt_write("\x1b[4;58;2;200;100;50mU\x1b[0m");
  terminal.vt_write("\x1b[2;1Hhello");
  terminal.set_selection(0, 1, 4, 1);

  zordak::RenderState render;
  const zordak::TerminalFrame frame = frame_for(terminal, render);
  expect(frame.grid[0].cells[0].underline == zordak::Color{200, 100, 50},
         "an explicit underline colour resolves to its RGB value");
  bool all_selected = true;
  for (int col = 0; col <= 4; ++col) {
    all_selected = all_selected && frame.grid[1].cells[static_cast<std::size_t>(col)].selected;
  }
  expect(all_selected, "cells inside the selection are marked selected");
  expect(!frame.grid[1].cells[5].selected && !frame.grid[0].cells[0].selected,
         "cells outside the selection are not marked");
}

void frames_are_independent_copies() {
  zordak::Terminal terminal(6, 2);
  zordak::RenderState render;
  terminal.vt_write("main");
  const zordak::TerminalFrame primary = frame_for(terminal, render);
  expect_eq(primary.grid[0].cells[0].graphemes, "m", "primary screen text");

  terminal.vt_write("\x1b[?1049h\x1b[Halt");
  const zordak::TerminalFrame alternate = frame_for(terminal, render);
  expect_eq(alternate.grid[0].cells[0].graphemes, "a", "alternate screen text");
  expect_eq(primary.grid[0].cells[0].graphemes, "m",
            "an older frame keeps its own copy of the grid");

  terminal.vt_write("\x1b[?1049l\x1b[?25l");
  const zordak::TerminalFrame restored = frame_for(terminal, render);
  expect_eq(restored.grid[0].cells[0].graphemes, "m", "primary screen is restored");
  expect(!restored.cursor.visible, "cursor hidden by mode survives the conversion");
}

}  // namespace

int main() {
  styles_and_colors_resolve();
  explicit_underline_color_and_selection();
  frames_are_independent_copies();
  return test::report("frame");
}
