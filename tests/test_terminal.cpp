#include "zordak/terminal.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

void expect_eq(std::string_view actual, std::string_view expected, const char* what) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected \"%.*s\", got \"%.*s\"\n", what,
                 static_cast<int>(expected.size()), expected.data(),
                 static_cast<int>(actual.size()), actual.data());
    ++failures;
  }
}

void expect_eq(long long actual, long long expected, const char* what) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %lld, got %lld\n", what, expected, actual);
    ++failures;
  }
}

void test_plain_text_and_cursor() {
  zordak::Terminal terminal(10, 3);
  terminal.vt_write("Hello");
  expect_eq(terminal.plain_text(), "Hello", "plain text");
  expect_eq(terminal.cols(), 10, "cols");
  expect_eq(terminal.rows(), 3, "rows");
  expect_eq(static_cast<int>(terminal.scrollback_rows()), 0, "scrollback rows");

  zordak::RenderState render;
  render.update(terminal);
  const zordak::RenderSnapshot frame = render.snapshot();
  expect_eq(frame.cols, 10, "snapshot cols");
  expect_eq(frame.rows, 3, "snapshot rows");
  expect_eq(static_cast<long long>(frame.grid.size()), 3, "snapshot row count");
  expect_eq(frame.grid[0].viewport_y, 0, "first row viewport y");
  expect_eq(frame.grid[2].viewport_y, 2, "last row viewport y");
  expect_eq(static_cast<long long>(frame.grid[0].cells.size()), 10, "row cell count");
  expect_eq(frame.grid[0].cells[0].graphemes, "H", "cell 0 grapheme");
  expect_eq(frame.grid[0].cells[4].graphemes, "o", "cell 4 grapheme");
  expect_eq(frame.grid[0].cells[5].graphemes, "", "blank cell grapheme");
  expect(frame.cursor.viewport_has_value, "cursor in viewport");
  expect_eq(frame.cursor.x, 5, "cursor x");
  expect_eq(frame.cursor.y, 0, "cursor y");
  expect(frame.cursor.visible, "cursor visible");
  expect(frame.cursor.style == zordak::CursorStyle::Block, "default cursor block");
}

void test_sgr_styles_and_colors() {
  zordak::Terminal terminal(8, 2);
  terminal.vt_write("\x1b[1;3;4;31;48;5;200mR\x1b[0m");
  terminal.vt_write("\x1b[2;5;7;9;38;2;10;20;30;48;2;40;50;60mT\x1b[0m");
  terminal.vt_write("\x1b[4:3mC\x1b[0m");

  zordak::RenderState render;
  render.update(terminal);
  const zordak::RenderSnapshot frame = render.snapshot();

  const zordak::Cell& r = frame.grid[0].cells[0];
  expect_eq(r.graphemes, "R", "styled cell grapheme");
  expect(r.style.bold, "bold flag");
  expect(r.style.italic, "italic flag");
  expect(r.style.underline == zordak::UnderlineStyle::Single, "single underline");
  expect(r.style.fg.source == zordak::ColorSource::Palette, "fg palette source");
  expect_eq(r.style.fg.palette, 1, "fg palette index");
  expect(r.style.bg.source == zordak::ColorSource::Palette, "bg palette source");
  expect_eq(r.style.bg.palette, 200, "bg palette index");

  const zordak::Cell& t = frame.grid[0].cells[1];
  expect_eq(t.graphemes, "T", "rgb cell grapheme");
  expect(t.style.faint, "faint flag");
  expect(t.style.blink, "blink flag");
  expect(t.style.inverse, "inverse flag");
  expect(t.style.strikethrough, "strikethrough flag");
  expect(t.style.fg.source == zordak::ColorSource::Rgb, "fg rgb source");
  expect(t.style.fg.rgb == zordak::Color{10, 20, 30}, "fg rgb value");
  expect(t.style.bg.source == zordak::ColorSource::Rgb, "bg rgb source");
  expect(t.style.bg.rgb == zordak::Color{40, 50, 60}, "bg rgb value");

  const zordak::Cell& c = frame.grid[0].cells[2];
  expect(c.style.underline == zordak::UnderlineStyle::Curly, "curly underline");

  const zordak::Cell& plain = frame.grid[0].cells[3];
  expect(plain.style.fg.source == zordak::ColorSource::None, "reset clears fg");
  expect(!plain.style.bold && !plain.style.italic, "reset clears flags");
  expect(!plain.selected, "cell not selected");

  expect(frame.colors.foreground != zordak::Color{}, "default foreground set");
  // Resolving palette index 1 against the frame palette is stable.
  expect(frame.colors.palette[1] != zordak::Color{}, "palette entry set");
}

void test_cursor_movement_and_formatter_trim() {
  zordak::Terminal terminal(8, 3);
  terminal.vt_write("Hi   ");
  expect_eq(terminal.plain_text(), "Hi", "formatter trims trailing spaces");
  terminal.vt_write("\x1b[2;3H");
  terminal.vt_write("x");

  zordak::RenderState render;
  render.update(terminal);
  const zordak::RenderSnapshot frame = render.snapshot();
  expect_eq(frame.cursor.x, 3, "cursor x after CUP and write");
  expect_eq(frame.cursor.y, 1, "cursor y after CUP and write");
  expect_eq(frame.grid[1].cells[2].graphemes, "x", "text at CUP position");
}

void test_alternate_screen() {
  zordak::Terminal terminal(6, 2);
  terminal.vt_write("main");
  terminal.vt_write("\x1b[?1049h\x1b[H");
  terminal.vt_write("alt");
  expect_eq(terminal.plain_text(), "alt", "alternate screen text");

  zordak::RenderState render;
  render.update(terminal);
  expect_eq(render.snapshot().grid[0].cells[0].graphemes, "a", "alternate screen cell");

  terminal.vt_write("\x1b[?1049l");
  expect_eq(terminal.plain_text(), "main", "primary screen restored");
}

void test_effects_callbacks() {
  zordak::Terminal terminal(80, 24);
  std::string replies;
  std::string title;
  int bells = 0;
  bool size_called = false;
  terminal.set_write_pty_callback([&](std::string_view data) { replies.append(data); });
  terminal.set_bell_callback([&]() { ++bells; });
  terminal.set_title_changed_callback([&](std::string_view new_title) { title = new_title; });
  terminal.set_size_callback([&](std::uint16_t& rows, std::uint16_t& cols,
                                 std::uint32_t& cell_width, std::uint32_t& cell_height) {
    rows = 24;
    cols = 80;
    cell_width = 15;
    cell_height = 30;
    size_called = true;
    return true;
  });

  terminal.vt_write("\x1b[6n");
  expect(replies == "\x1b[1;1R", "DSR query reply goes through write_pty");
  terminal.vt_write("\x07");
  expect(bells == 1, "BEL triggers bell callback");
  terminal.vt_write("\x1b]0;my title\x07");
  expect(title == "my title", "OSC title change callback receives title");

  replies.clear();
  terminal.vt_write("\x1b[18t");
  expect(size_called, "XTWINOPS size query invokes size callback");
  expect(replies == "\x1b[8;24;80t", "size report written through write_pty");

  replies.clear();
  terminal.vt_write("\x1b[?996n");
  expect(!replies.empty(), "color scheme query gets a reply");
}

void test_default_cursor_style() {
  zordak::Terminal terminal(4, 2);
  terminal.set_default_cursor_style(zordak::CursorStyle::Bar);
  terminal.vt_write("\x1b[0 q");
  zordak::RenderState render;
  render.update(terminal);
  expect(render.snapshot().cursor.style == zordak::CursorStyle::Bar,
         "DECSCUSR 0 restores configured default cursor style");
}

void test_scrollback_and_resize() {
  zordak::Terminal terminal(5, 2);
  terminal.vt_write("a\r\nb\r\nc\r\nd\r\ne");
  expect_eq(static_cast<int>(terminal.scrollback_rows()), 3, "scrollback rows after scrolling");
  const std::string all = terminal.plain_text();
  expect(all.find('a') != std::string::npos && all.find('e') != std::string::npos,
         "formatter includes scrollback and screen");
  zordak::RenderState scroll_render;
  scroll_render.update(terminal);
  const zordak::RenderSnapshot scroll_frame = scroll_render.snapshot();
  expect_eq(scroll_frame.grid[0].cells[0].graphemes, "d", "viewport top shows scrolled content");
  expect_eq(scroll_frame.grid[1].cells[0].graphemes, "e", "viewport bottom shows newest line");

  terminal.resize(9, 3, 8, 16);
  expect_eq(terminal.cols(), 9, "resized cols");
  expect_eq(terminal.rows(), 3, "resized rows");
  zordak::RenderState render;
  render.update(terminal);
  const zordak::RenderSnapshot frame = render.snapshot();
  expect_eq(frame.cols, 9, "snapshot resized cols");
  expect_eq(frame.rows, 3, "snapshot resized rows");
  expect_eq(static_cast<long long>(frame.grid.size()), 3, "snapshot resized row count");
  expect_eq(static_cast<long long>(frame.grid[0].cells.size()), 9, "snapshot resized cell count");

  terminal.reset();
  expect_eq(terminal.plain_text(), "", "reset clears screen");
  expect_eq(terminal.cols(), 9, "reset keeps cols");
  expect_eq(terminal.rows(), 3, "reset keeps rows");
}

}  // namespace

void test_selection_formatter_unwrap() {
  zordak::Terminal terminal(20, 3);
  terminal.vt_write("hello world\r\nsecond line");
  expect(!terminal.has_selection(), "no selection initially");
  expect(terminal.selection_text().empty(), "empty selection text initially");
  terminal.set_selection(0, 0, 4, 0);
  expect(terminal.has_selection(), "selection is active after set_selection");
  expect_eq(terminal.selection_text(), "hello", "selection text covers exactly the selected cells");
  terminal.set_selection(0, 0, 5, 1, true);
  expect(terminal.selection_text().find("second") != std::string::npos,
         "a rectangular selection spans both rows");
  terminal.clear_selection();
  expect(!terminal.has_selection() && terminal.selection_text().empty(),
         "clear_selection drops the selection");
}

void test_scrollback_viewport_offsets() {
  zordak::Terminal terminal(5, 2);
  terminal.vt_write("a\r\nb\r\nc\r\nd\r\ne");
  expect_eq(static_cast<long long>(terminal.scrollback_rows()), 3,
            "three rows scrolled into scrollback");

  zordak::RenderState render;
  render.update(terminal);
  expect_eq(render.snapshot().grid[0].cells[0].graphemes, "d", "viewport top before scrolling");
  terminal.scroll_viewport_delta(-1);
  render.update(terminal);
  expect_eq(render.snapshot().grid[0].cells[0].graphemes, "c",
            "scrolling up one row moves the viewport");
  terminal.scroll_viewport_delta(1);
  render.update(terminal);
  expect_eq(render.snapshot().grid[0].cells[0].graphemes, "d",
            "scrolling back down returns to the live view");
}

int main() {
  test_plain_text_and_cursor();
  test_sgr_styles_and_colors();
  test_cursor_movement_and_formatter_trim();
  test_alternate_screen();
  test_default_cursor_style();
  test_effects_callbacks();
  test_scrollback_and_resize();
  test_selection_formatter_unwrap();
  test_scrollback_viewport_offsets();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return EXIT_FAILURE;
  }
  std::printf("terminal: all checks passed\n");
  return EXIT_SUCCESS;
}
