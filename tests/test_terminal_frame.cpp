#include "zordak/terminal_frame.hpp"

#include <cstdint>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::cerr << "FAIL " << what << "\n";
    ++failures;
  }
}

void expect_eq(int actual, int expected, const char* what) {
  if (actual != expected) {
    std::cerr << "FAIL " << what << ": expected " << expected << ", got " << actual << "\n";
    ++failures;
  }
}

void expect_eq(const std::string& actual, const std::string& expected, const char* what) {
  if (actual != expected) {
    std::cerr << "FAIL " << what << ": expected \"" << expected << "\", got \"" << actual << "\"\n";
    ++failures;
  }
}

void expect_color(zordak::Color actual, zordak::Color expected, const char* what) {
  if (!(actual == expected)) {
    std::cerr << "FAIL " << what << ": expected (" << static_cast<int>(expected.r) << ","
              << static_cast<int>(expected.g) << "," << static_cast<int>(expected.b) << "), got ("
              << static_cast<int>(actual.r) << "," << static_cast<int>(actual.g) << ","
              << static_cast<int>(actual.b) << ")\n";
    ++failures;
  }
}

zordak::Color blend_half(zordak::Color fg, zordak::Color bg) {
  return zordak::Color{
      static_cast<std::uint8_t>((static_cast<int>(fg.r) + bg.r + 1) / 2),
      static_cast<std::uint8_t>((static_cast<int>(fg.g) + bg.g + 1) / 2),
      static_cast<std::uint8_t>((static_cast<int>(fg.b) + bg.b + 1) / 2),
  };
}

void test_frame_cells_styles_and_colors() {
  zordak::Terminal terminal(12, 4);
  // Row 0: default A, bold red B, truecolor C, inverse green D, faint white E,
  // italic + curly underline F.
  terminal.vt_write("A\x1b[1;31mB\x1b[0m");
  terminal.vt_write("\x1b[38;2;10;20;30;48;2;40;50;60mC\x1b[0m");
  terminal.vt_write("\x1b[7;32mD\x1b[0m");
  terminal.vt_write("\x1b[2;37mE\x1b[0m");
  terminal.vt_write("\x1b[3;4:3mF\x1b[0m");
  // Row 1: double-width character plus narrow text.
  terminal.vt_write("\x1b[2;1H\xe4\xb8\xadX");
  // Cursor at row 3, col 4, underline style, visible.
  terminal.vt_write("\x1b[4;5H\x1b[3 q\x1b[?25h");

  zordak::RenderState render;
  render.update(terminal);
  const zordak::TerminalFrame frame = zordak::TerminalFrame::from_snapshot(render.snapshot());

  expect_eq(frame.cols, 12, "frame cols");
  expect_eq(frame.rows, 4, "frame rows");
  expect_eq(static_cast<int>(frame.grid.size()), 4, "frame rows in grid");
  expect_eq(static_cast<int>(frame.grid[0].cells.size()), 12, "row cell count");

  const zordak::Color default_fg = frame.colors.foreground;
  const zordak::Color default_bg = frame.colors.background;

  const zordak::FrameCell& a = frame.grid[0].cells[0];
  expect_eq(a.graphemes, "A", "default cell text");
  expect(a.width == zordak::CellWidth::Narrow, "default cell narrow");
  expect_color(a.fg, default_fg, "default cell fg");
  expect_color(a.bg, default_bg, "default cell bg");
  expect(!a.style.bold, "default cell not bold");

  const zordak::FrameCell& b = frame.grid[0].cells[1];
  expect_eq(b.graphemes, "B", "bold cell text");
  expect(b.style.bold, "bold flag");
  expect_color(b.fg, frame.colors.palette[1], "palette fg resolved");
  expect_color(b.bg, default_bg, "bold cell default bg");

  const zordak::FrameCell& c = frame.grid[0].cells[2];
  expect_color(c.fg, zordak::Color{10, 20, 30}, "truecolor fg");
  expect_color(c.bg, zordak::Color{40, 50, 60}, "truecolor bg");

  const zordak::FrameCell& d = frame.grid[0].cells[3];
  expect(d.style.inverse, "inverse flag");
  expect_color(d.fg, default_bg, "inverse swaps fg to default bg");
  expect_color(d.bg, frame.colors.palette[2], "inverse swaps bg to green");

  const zordak::FrameCell& e = frame.grid[0].cells[4];
  expect(e.style.faint, "faint flag");
  expect_color(e.fg, blend_half(frame.colors.palette[7], default_bg), "faint fg blended");
  expect_color(e.bg, default_bg, "faint bg unchanged");

  const zordak::FrameCell& f = frame.grid[0].cells[5];
  expect(f.style.italic, "italic flag");
  expect(f.style.underline == zordak::UnderlineStyle::Curly, "curly underline style");
  expect_color(f.underline, f.fg, "underline defaults to fg");

  const zordak::FrameRow& row1 = frame.grid[1];
  expect_eq(row1.cells[0].graphemes, "\xe4\xb8\xad", "wide cell text");
  expect(row1.cells[0].width == zordak::CellWidth::Wide, "wide cell width");
  expect_eq(row1.cells[1].graphemes, "", "wide tail empty");
  expect(row1.cells[1].width == zordak::CellWidth::SpacerTail, "wide tail spacer");
  expect_eq(row1.cells[2].graphemes, "X", "text after wide char");
  expect(row1.cells[2].width == zordak::CellWidth::Narrow, "narrow after wide char");

  expect(frame.cursor.viewport_has_value, "cursor in viewport");
  expect_eq(frame.cursor.x, 4, "cursor x");
  expect_eq(frame.cursor.y, 3, "cursor y");
  expect(frame.cursor.visible, "cursor visible");
  expect(frame.cursor.style == zordak::CursorStyle::Underline, "underline cursor style");
}

void test_alternate_screen_and_live_updates() {
  zordak::Terminal terminal(6, 2);
  zordak::RenderState render;

  terminal.vt_write("main");
  render.update(terminal);
  const zordak::TerminalFrame primary = zordak::TerminalFrame::from_snapshot(render.snapshot());
  expect_eq(primary.grid[0].cells[0].graphemes, "m", "primary initial text");
  expect(primary.dirty != zordak::RenderDirty::Clean, "initial frame is dirty");

  terminal.vt_write("\x1b[?1049h\x1b[Halt");
  render.update(terminal);
  const zordak::TerminalFrame alt = zordak::TerminalFrame::from_snapshot(render.snapshot());
  expect_eq(alt.grid[0].cells[0].graphemes, "a", "alternate screen text");
  expect_eq(alt.grid[0].cells[2].graphemes, "t", "alternate screen third cell");
  expect_eq(primary.grid[0].cells[0].graphemes, "m", "old frame owns its copy");
  expect(alt.dirty != zordak::RenderDirty::Clean, "live write marks frame dirty");

  terminal.vt_write("\x1b[?1049l");
  terminal.vt_write("\x1b[?25l");
  render.update(terminal);
  const zordak::TerminalFrame restored = zordak::TerminalFrame::from_snapshot(render.snapshot());
  expect_eq(restored.grid[0].cells[0].graphemes, "m", "primary screen restored");
  expect(!restored.cursor.visible, "cursor hidden by mode");
}

}  // namespace

int main() {
  test_frame_cells_styles_and_colors();
  test_alternate_screen_and_live_updates();

  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "all terminal frame tests passed\n";
  return 0;
}
