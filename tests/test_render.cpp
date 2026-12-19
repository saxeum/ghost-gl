// Offscreen OpenGL grid rendering: background runs, glyphs, styles, cursor
// shapes, selection highlight and the alternate screen, checked by reading the
// back buffer.

#include "harness.hpp"

#include <SDL.h>

#include <string>
#include <vector>

namespace {

using test::Rgb;

/// Renders the app and returns the framebuffer plus the default background
/// colour, probed from the centre of the bottom-right cell (blank in every
/// fixture below).
struct Frame {
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  Rgb background;
  bool ok = false;
};

Frame render_frame(zordak::App& app, std::string& error, const char* what) {
  Frame frame;
  frame.ok = test::render(app, frame.rgb, frame.width, frame.height, error);
  if (!frame.ok) {
    std::fprintf(stderr, "FAIL %s: render failed: %s\n", what, error.c_str());
    ++test::failures;
    return frame;
  }
  const int blank_x = (app.grid_cols() - 1) * app.cell_width() + app.cell_width() / 2;
  const int blank_y = (app.grid_rows() - 1) * app.cell_height() + app.cell_height() / 2;
  frame.background = test::pixel_at(frame.rgb, frame.width, blank_x, blank_y);
  return frame;
}

void background_runs_and_glyphs() {
  zordak::App app;
  test::AppSpec spec;
  spec.command = test::printf_command(test::kAnsiSample);
  if (!test::init_app(app, spec, "static render app")) return;
  std::string error;
  // Wait for the child's sample to reach the grid before probing pixels.
  test::expect(test::pump_until(
                   app, [](const zordak::App& a) { return a.cursor_row() == 5; }, error,
                   "ANSI sample cursor"),
               "the ANSI sample reaches the grid");
  Frame frame = render_frame(app, error, "initial sample");
  if (!frame.ok) return;

  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  test::expect(frame.width == 800 && frame.height == 600, "drawable size matches the window");
  test::expect(app.grid_cols() == frame.width / cell_w && app.grid_rows() == frame.height / cell_h,
               "grid derives from drawable size and cell metrics");

  // CMake test: sample cursor is parked on blank row 5, column 9.
  test::expect(app.cursor_col() == 9 && app.cursor_row() == 5, "sample cursor at row 5 col 9");
  test::expect(app.cursor_visible(), "sample cursor is visible");

  Rgb blank;
  test::expect(
      test::uniform_cell(frame.rgb, frame.width, frame.height, 0, 4, cell_w, cell_h, blank),
      "blank cell is uniform");
  test::expect(blank == frame.background, "blank cell uses the default background");
  test::expect(
      test::cell_ink(frame.rgb, frame.width, frame.height, 0, 0, cell_w, cell_h, blank) > 0,
      "text cell contains glyph pixels");

  // Row 1 starts with a space cell carrying an ANSI blue background, which the
  // background-run merge must still paint as a solid block.
  Rgb blue;
  test::expect(test::uniform_cell(frame.rgb, frame.width, frame.height, 0, 1, cell_w, cell_h, blue),
               "blue background cell is uniform");
  test::expect(blue.b > blue.r + 20 && blue.b > blue.g, "blue background cell is blue");

  // Cursor cell is a solid block in the cursor colour, and its right neighbour
  // stays at the default background (no bleed).
  Rgb cursor;
  test::expect(test::uniform_cell(frame.rgb, frame.width, frame.height, app.cursor_col(),
                                  app.cursor_row(), cell_w, cell_h, cursor),
               "cursor cell is a solid block");
  test::expect(!(cursor == frame.background), "cursor block differs from the background");
  Rgb neighbour;
  test::expect(test::uniform_cell(frame.rgb, frame.width, frame.height, app.cursor_col() + 1,
                                  app.cursor_row(), cell_w, cell_h, neighbour) &&
                   neighbour == frame.background,
               "cell right of the cursor keeps the default background");

  // The same state renders byte-identically on a second frame.
  Frame second = render_frame(app, error, "second sample frame");
  if (second.ok) test::expect(second.rgb == frame.rgb, "static sample renders identically twice");
  app.shutdown();
}

void styles_and_wide_cells() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "style app")) return;
  std::string error;
  // Fixture rows (0-based): 0 truecolor bg + invisible text, 1 normal vs bold
  // "M", 2 regular vs italic "i", 3 underline, 4 strikethrough, 5 wide CJK.
  app.feed(
      "\x1b[2J\x1b[H"
      "\x1b[48;2;12;34;56m \x1b[0m"
      "\x1b[1;2H\x1b[8mHIDDEN\x1b[0m"
      "\x1b[2;1HM\x1b[2;3H\x1b[1mM\x1b[0m"
      "\x1b[3;1Hi\x1b[3;3H\x1b[3mi\x1b[0m"
      "\x1b[2;5H\x1b[1mi\x1b[2;7H\x1b[1;3mi\x1b[0m"  // bold vs bold-italic fallback
      "\x1b[4;1H\x1b[4mUU\x1b[0m"
      "\x1b[5;1H\x1b[9mSS\x1b[0m"
      "\x1b[6;1H\xe4\xb8\xadZ");
  Frame frame = render_frame(app, error, "style fixture");
  if (!frame.ok) return;

  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  const Rgb background = frame.background;

  Rgb truecolor;
  test::expect(
      test::uniform_cell(frame.rgb, frame.width, frame.height, 0, 0, cell_w, cell_h, truecolor),
      "truecolor background cell is uniform");
  test::expect(truecolor == Rgb{12, 34, 56}, "truecolor background is exact");

  Rgb hidden;
  test::expect(
      test::uniform_cell(frame.rgb, frame.width, frame.height, 1, 0, cell_w, cell_h, hidden),
      "invisible text cell is uniform background");
  test::expect(hidden == background, "invisible text draws no glyphs");

  const int normal_ink =
      test::cell_ink(frame.rgb, frame.width, frame.height, 0, 1, cell_w, cell_h, background);
  const int bold_ink =
      test::cell_ink(frame.rgb, frame.width, frame.height, 2, 1, cell_w, cell_h, background);
  test::expect(normal_ink > 0 && bold_ink > normal_ink,
               "the bold face draws a heavier glyph than the regular one");

  // Italic is a separate face: the same glyph must render differently.
  test::expect(test::cell_bitmap(frame.rgb, frame.width, 2, 2, cell_w, cell_h) !=
                   test::cell_bitmap(frame.rgb, frame.width, 0, 2, cell_w, cell_h),
               "the italic face draws differently from the regular face");

  // Bold-italic has no asset; it must fall back to Bold, not to Regular.
  test::expect(test::cell_bitmap(frame.rgb, frame.width, 6, 1, cell_w, cell_h) ==
                   test::cell_bitmap(frame.rgb, frame.width, 4, 1, cell_w, cell_h),
               "bold-italic falls back to the bold face");

  // Underline sits on the cell's bottom row and spans its width; strikethrough
  // runs across the middle. Both must be drawn for styled cells.
  const Rgb underline_left = test::pixel_at(frame.rgb, frame.width, 1, 4 * cell_h - 1);
  const Rgb underline_right =
      test::pixel_at(frame.rgb, frame.width, 2 * cell_w - 2, 4 * cell_h - 1);
  test::expect(!(underline_left == background) && underline_left == underline_right,
               "underline spans the cell width at the cell bottom");
  const Rgb strike = test::pixel_at(frame.rgb, frame.width, 1, 5 * cell_h - cell_h / 2);
  test::expect(!(strike == background), "strikethrough is drawn across the cell middle");

  test::expect(
      test::cell_ink(frame.rgb, frame.width, frame.height, 0, 5, cell_w, cell_h, background) > 0,
      "wide CJK cell has ink");
  test::expect(
      test::cell_ink(frame.rgb, frame.width, frame.height, 2, 5, cell_w, cell_h, background) > 0,
      "glyph after a wide cell is drawn in the following column");
  app.shutdown();
}

void cursor_shapes_and_modes() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "cursor app")) return;
  std::string error;
  // Park the cursor at cell (1,1) with a known block colour.
  app.feed("\x1b[2J\x1b[H\x1b[2;2H");
  Frame block_frame = render_frame(app, error, "block cursor");
  if (!block_frame.ok) return;
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  Rgb cursor_color;
  test::expect(test::uniform_cell(block_frame.rgb, block_frame.width, block_frame.height, 1, 1,
                                  cell_w, cell_h, cursor_color),
               "block cursor cell is solid");
  const Rgb background = block_frame.background;

  app.feed("\x1b[6 q");
  Frame bar = render_frame(app, error, "bar cursor");
  test::expect(app.cursor_style() == zordak::CursorStyle::Bar, "CSI 6 q selects the bar cursor");
  test::expect(test::pixel_at(bar.rgb, bar.width, cell_w, cell_h + cell_h / 2) == cursor_color,
               "bar cursor paints its left edge");
  test::expect(
      test::pixel_at(bar.rgb, bar.width, cell_w + cell_w / 2, cell_h + cell_h / 2) == background,
      "bar cursor leaves the cell interior clear");

  app.feed("\x1b[4 q");
  Frame underline = render_frame(app, error, "underline cursor");
  test::expect(app.cursor_style() == zordak::CursorStyle::Underline,
               "CSI 4 q selects the underline cursor");
  test::expect(test::pixel_at(underline.rgb, underline.width, cell_w + cell_w / 2,
                              2 * cell_h - 1) == cursor_color,
               "underline cursor paints the cell bottom");
  test::expect(test::pixel_at(underline.rgb, underline.width, cell_w + cell_w / 2,
                              cell_h + cell_h / 2) == background,
               "underline cursor leaves the cell interior clear");

  app.set_default_cursor_style(zordak::CursorStyle::HollowBlock);
  app.feed("\x1b[0 q");
  Frame hollow = render_frame(app, error, "hollow cursor");
  test::expect(app.cursor_style() == zordak::CursorStyle::HollowBlock,
               "DECSCUSR 0 restores the configured default cursor style");
  test::expect(
      test::pixel_at(hollow.rgb, hollow.width, cell_w, cell_h) == cursor_color &&
          test::pixel_at(hollow.rgb, hollow.width, 2 * cell_w - 1, 2 * cell_h - 1) == cursor_color,
      "hollow cursor paints its border");
  test::expect(test::pixel_at(hollow.rgb, hollow.width, cell_w + cell_w / 2, cell_h + cell_h / 2) ==
                   background,
               "hollow cursor leaves its centre clear");

  app.feed("\x1b[?25l");
  Frame hidden = render_frame(app, error, "hidden cursor");
  test::expect(!app.cursor_visible(), "DECTCEM off hides the cursor");
  test::expect(test::pixel_at(hidden.rgb, hidden.width, cell_w + cell_w / 2, cell_h + cell_h / 2) ==
                   background,
               "hidden cursor leaves the cell at the background");

  app.feed("\x1b[?25h\x1b[1 q");
  Frame blink = render_frame(app, error, "blinking cursor");
  test::expect(app.cursor_visible() && app.cursor_blinking(), "CSI 1 q reports a blinking cursor");
  test::expect(test::pixel_at(blink.rgb, blink.width, cell_w + cell_w / 2, cell_h + cell_h / 2) ==
                   cursor_color,
               "blinking cursor still draws a solid block");
  app.shutdown();
}

void live_writes_and_alternate_screen() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "live write app")) return;
  std::string error;

  // Coloured text, an inverse cell, then the cursor at row 2, col 6.
  app.feed("\x1b[2J\x1b[H\x1b[1;33mhello\x1b[0m \x1b[7;32minverse\x1b[0m\r\nline two\x1b[3;7H");
  Frame live = render_frame(app, error, "live write");
  if (!live.ok) return;
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  test::expect(app.cursor_col() == 6 && app.cursor_row() == 2, "live VT cursor at row 2 col 6");
  test::expect(
      test::cell_ink(live.rgb, live.width, live.height, 0, 0, cell_w, cell_h, live.background) > 0,
      "live text cell has glyph ink");

  app.feed("\x1b[?1049h\x1b[2J\x1b[H\x1b[45;97malt \x1b[0m\x1b[4;12H");
  Frame alt = render_frame(app, error, "alternate screen");
  test::expect(app.cursor_col() == 11 && app.cursor_row() == 3,
               "alternate screen cursor at row 3 col 11");
  Rgb alt_bg;
  test::expect(test::uniform_cell(alt.rgb, alt.width, alt.height, 3, 0, cell_w, cell_h, alt_bg),
               "alternate screen cell is uniform");
  test::expect(alt_bg.r > alt_bg.g && alt_bg.b > alt_bg.g,
               "alternate screen cell uses the magenta palette entry");

  app.feed("\x1b[?1049l");
  Frame restored = render_frame(app, error, "primary restored");
  test::expect(app.cursor_col() == 6 && app.cursor_row() == 2, "primary cursor is restored");
  test::expect(
      test::pixel_at(restored.rgb, restored.width, 3 * cell_w + 2, 2) == restored.background,
      "alternate screen content is gone after switching back");
  app.shutdown();
}

void selection_highlights_cells() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "selection app")) return;
  std::string error;
  app.feed("\x1b[2J\x1b[Hhello world\r\nsecond line");
  Frame before = render_frame(app, error, "selection before");
  if (!before.ok) return;
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  const Rgb before_inside = test::pixel_at(before.rgb, before.width, cell_w + 1, 1);
  const Rgb before_outside = test::pixel_at(before.rgb, before.width, 5 * cell_w + 1, 1);

  // Drag from cell (0,0) to (4,0).
  test::send_mouse_button(app, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, cell_w / 2, cell_h / 2);
  SDL_Event motion{};
  motion.type = SDL_MOUSEMOTION;
  motion.motion.x = 4 * cell_w + cell_w / 2;
  motion.motion.y = cell_h / 2;
  test::send_event(app, motion, "drag handled");
  test::send_mouse_button(app, SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, motion.motion.x,
                          motion.motion.y);
  test::expect(app.selection_text() == "hello", "drag selects 'hello'");

  Frame after = render_frame(app, error, "selection after");
  const Rgb after_inside = test::pixel_at(after.rgb, after.width, cell_w + 1, 1);
  const Rgb after_outside = test::pixel_at(after.rgb, after.width, 5 * cell_w + 1, 1);
  test::expect(!(before_inside == after_inside), "selected cell background is highlighted");
  test::expect(before_outside == after_outside, "unselected cell background is unchanged");

  // Ctrl+Shift+C copies that selection to the SDL clipboard.
  SDL_SetClipboardText("");
  test::send_key(app, SDL_SCANCODE_C, SDLK_c, KMOD_CTRL | KMOD_SHIFT);
  char* copied = SDL_GetClipboardText();
  const std::string copied_text = copied != nullptr ? copied : "";
  SDL_free(copied);
  test::expect(copied_text == "hello", "Ctrl+Shift+C copies the selection to the clipboard");
  app.shutdown();
}

void inverse_faint_and_invisible_pixels() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "colour effects app")) return;
  std::string error;
  // A white block glyph on a dark background, plus its faint and inverse twins
  // and an invisible copy, all in the same row run so backgrounds are equal.
  app.feed(
      "\x1b[2J\x1b[H"
      "\x1b[47m \x1b[0m"             // bright (white) background reference cell
      "\x1b[1;2H\x1b[7m \x1b[0m"     // inverse of the default (dark bg <-> light fg)
      "\x1b[1;3H\x1b[2;37mM\x1b[0m"  // faint white glyph
      "\x1b[1;4H\x1b[37mM\x1b[0m"    // solid white glyph
      "\x1b[1;5H\x1b[8;47mM\x1b[0m"  // invisible on a white background
      "\x1b[1;6H\x1b[47mM\x1b[0m");  // white background with white text
  Frame frame = render_frame(app, error, "colour effects");
  if (!frame.ok) return;
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();

  // Inverse swaps the default fg/bg: the cell becomes a solid light-on-dark flip.
  Rgb inverse;
  test::expect(
      test::uniform_cell(frame.rgb, frame.width, frame.height, 1, 0, cell_w, cell_h, inverse),
      "inverse cell is a solid block");
  test::expect(inverse.r > 180 && inverse.g > 180 && inverse.b > 180,
               "inverse cell uses the default foreground as its background");

  // Faint blends the white glyph halfway toward the dark background, so it must
  // carry strictly less ink than the solid white glyph.
  const int faint_ink =
      test::cell_ink(frame.rgb, frame.width, frame.height, 2, 0, cell_w, cell_h, frame.background);
  const int solid_ink =
      test::cell_ink(frame.rgb, frame.width, frame.height, 3, 0, cell_w, cell_h, frame.background);
  test::expect(solid_ink > faint_ink && faint_ink > 0,
               "faint text renders lighter than solid text");

  // Invisible text on a coloured background leaves only that background.
  Rgb invisible;
  test::expect(
      test::uniform_cell(frame.rgb, frame.width, frame.height, 4, 0, cell_w, cell_h, invisible),
      "invisible text on a background is a solid block");
  test::expect(invisible.r > 180 && invisible.g > 180 && invisible.b > 180,
               "invisible text keeps its background colour");
  app.shutdown();
}

}  // namespace

int main() {
  background_runs_and_glyphs();
  inverse_faint_and_invisible_pixels();
  styles_and_wide_cells();
  cursor_shapes_and_modes();
  live_writes_and_alternate_screen();
  selection_highlights_cells();
  return test::report("render");
}
