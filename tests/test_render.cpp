// Offscreen OpenGL grid rendering: background runs, glyphs, styles, cursor
// shapes, selection highlight and the alternate screen, checked by reading the
// back buffer.

#include "harness.hpp"

#include <SDL.h>

#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "font_quality.hpp"

namespace {

using test::Rgb;

/// Path to a font asset next to the test binary, which is where CMake copies
/// the shipped faces (same lookup the app does at runtime).
std::string bundled_font(const char* file) {
  char* base = SDL_GetBasePath();
  const std::string dir = base != nullptr ? base : "";
  SDL_free(base);
  return dir + file;
}

/// Scratch directory unique to this process, for the themed-config fixture.
std::string temp_dir(const char* name) {
  return (std::filesystem::temp_directory_path() /
          ("zordak-" + std::string(name) + "-" + std::to_string(static_cast<long>(::getpid()))))
      .string();
}

/// Brightest channel in a cell, as an ink proxy that survives a change of
/// blending space (ink *count* does not: coverage footprint is identical).
Rgb cell_peak(const std::vector<std::uint8_t>& rgb, int width, int col, int row, int cell_w,
              int cell_h) {
  Rgb peak;
  int best = -1;
  for (int y = row * cell_h; y < (row + 1) * cell_h; ++y) {
    for (int x = col * cell_w; x < (col + 1) * cell_w; ++x) {
      const Rgb px = test::pixel_at(rgb, width, x, y);
      if (px.r > best) {
        best = px.r;
        peak = px;
      }
    }
  }
  return peak;
}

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

/// A rendered pixel at a mid coverage must carry the gamma-corrected value, not
/// the sRGB-space one. The two agree at 0 and 255 coverage (so solid cells
/// cannot regress) and disagree most in the middle, which is where
/// antialiasing detail lives (issue #51).
void mid_coverage_is_blended_in_linear_light() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "gamma app")) return;
  std::string error;
  // Mid-tone truecolour on both sides, so neither the coverage blend nor the
  // shader's sRGB->linear decode of the vertex colours is a no-op: at fg/bg
  // 0/255 the decode is the identity and a missing one would go unnoticed.
  constexpr std::uint8_t kFg = 200;
  constexpr std::uint8_t kBg = 30;
  char fixture[96];
  std::snprintf(fixture, sizeof(fixture), "\x1b[2J\x1b[48;2;%d;%d;%dm\x1b[38;2;%d;%d;%dm\x1b[1;1HM",
                kBg, kBg, kBg, kFg, kFg, kFg);
  app.feed(fixture);
  Frame frame = render_frame(app, error, "gamma fixture");
  if (!frame.ok) return;
  test::expect(app.linear_light_blending(),
               "the framebuffer is sRGB, so coverage blends in linear light");
  if (!app.linear_light_blending()) {
    app.shutdown();
    return;
  }

  // Coverage comes from an independent rasterisation of the same face at the
  // same pixel size, through the same public GlyphCache the app uses. Which
  // texel lands where is fixed by the layout the renderer applies:
  // pen = cell origin + bitmap_left, top = ascent - bitmap_top.
  zordak::GlyphCache cache;
  if (!cache.init(zordak::FontFacePaths{.regular = bundled_font("MonofurNerdFontMono-Regular.ttf"),
                                        .bold = "",
                                        .italic = "",
                                        .bold_italic = ""},
                  app.zoom_px(), 2048, error)) {
    std::fprintf(stderr, "FAIL glyph cache for gamma check: %s\n", error.c_str());
    ++test::failures;
    app.shutdown();
    return;
  }
  // The comparison is texel-for-texel, so the independent rasterisation has to
  // be the same face at the same pixel size the renderer used. Offscreen runs at
  // scale 1, which makes the app's font size its zoom level; assert that rather
  // than let a scaled environment produce a confusing pixel mismatch.
  test::expect(cache.cell_width() == app.cell_width() && cache.line_height() == app.cell_height(),
               "the probe rasterises the same face at the same pixel size");
  if (cache.cell_width() != app.cell_width()) {
    app.shutdown();
    return;
  }

  cache.begin_frame();
  const zordak::Glyph& glyph = cache.glyph("M");
  const std::vector<std::uint8_t>& atlas = cache.atlas_pixels();
  const auto atlas_w = static_cast<std::size_t>(cache.atlas_width());
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();

  // Coverage -> colour, both ways, for exactly the colours on screen.
  const std::vector<font_quality::GammaSample> table = font_quality::gamma_table(kFg, kBg, 1);

  // Probe texels from the middle of the coverage range. Screen pixel (x, y)
  // samples an atlas texel's centre, so GL_LINEAR filtering of neighbours does
  // not perturb the comparison.
  int checked = 0;
  double worst_linear = 0.0;
  double least_gap = 255.0;
  for (int j = 0; j < glyph.height; ++j) {
    for (int i = 0; i < glyph.width; ++i) {
      const int coverage = atlas[static_cast<std::size_t>(glyph.atlas_y + j) * atlas_w +
                                 static_cast<std::size_t>(glyph.atlas_x + i)];
      if (coverage < 90 || coverage > 165) continue;
      const int x = glyph.bitmap_left + i;
      const int y = cache.ascent() - glyph.bitmap_top + j;
      if (x < 0 || y < 0 || x >= cell_w || y >= cell_h) continue;

      const font_quality::GammaSample& want = table[static_cast<std::size_t>(coverage)];
      const Rgb got = test::pixel_at(frame.rgb, frame.width, x, y);
      test::expect_near(static_cast<float>(got.r), static_cast<float>(want.linear_channel),
                        "mid-coverage pixel matches the linear-light blend", 2.0f);
      worst_linear = std::max(worst_linear, std::fabs(got.r - want.linear_channel));
      least_gap = std::min(least_gap, std::fabs(want.linear_channel - want.srgb_channel));
      ++checked;
    }
  }
  test::expect(checked > 8, "the glyph has texels well inside the coverage range");
  if (checked > 0) {
    // The correction must be visible, not a rounding difference: over these
    // texels the two spaces disagree by tens of channel units.
    test::expect(least_gap > 20.0, "the linear-light and sRGB-space values differ materially here");
    std::printf(
        "gamma: %d mid-coverage pixels within %.1f/255 of linear light (sRGB-space would "
        "be at least %.1f/255 off)\n",
        checked, worst_linear, least_gap);
  }
  app.shutdown();
}

/// The window is rarely an exact multiple of the cell grid; the leftover strip
/// on the right/bottom is painted by glClear, which bypasses the shader and so
/// has to linearise the background itself on an sRGB target. With the default
/// black theme that is invisible (linear(0) == 0), so this uses a mid-tone
/// background, where the two spaces differ by ~50/255.
void clear_margin_is_linear_light_too() {
  const std::string dir = temp_dir("gammamargin");
  std::filesystem::create_directories(dir);
  const std::string path = dir + "/config.toml";
  {
    std::ofstream out(path);
    out << "[theme]\nfg = \"#c0caf5\"\nbg = \"#808080\"\n";
  }

  zordak::App app;
  test::AppSpec spec;
  spec.load_config = true;
  spec.config_path = path;
  if (!test::init_app(app, spec, "gamma margin app")) return;
  std::string error;
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  test::expect(test::render(app, rgb, width, height, error), "render the themed gamma app");
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  const int covered_w = app.grid_cols() * cell_w;
  const int covered_h = app.grid_rows() * cell_h;

  // A background cell is painted by the shader (which linearises); anything past
  // the grid — right/bottom, since the window is rarely a whole number of cells —
  // is painted by glClear, which must linearise too. At the default black theme
  // that distinction is invisible (linear(0) == 0), which is why this uses a
  // mid-tone background where the two spaces differ by ~50/255.
  const Rgb cell_bg = test::pixel_at(rgb, width, (app.grid_cols() - 1) * cell_w + 1,
                                     (app.grid_rows() - 1) * cell_h + 1);
  test::expect(cell_bg == Rgb{0x80, 0x80, 0x80},
               "a mid-tone background cell keeps its exact byte value");
  if (covered_w < width) {
    test::expect(test::pixel_at(rgb, width, width - 1, cell_h / 2) == cell_bg,
                 "the unpainted right margin matches the background cells");
  }
  if (covered_h < height) {
    test::expect(test::pixel_at(rgb, width, cell_w / 2, height - 1) == cell_bg,
                 "the unpainted bottom margin matches the background cells");
  }
  app.shutdown();
  std::filesystem::remove_all(dir);
}

/// Hinting is applied at both ends of the size range the app offers, and the
/// result is deterministic: the same glyph at the same pixel size renders
/// identically on a second frame and in a second app instance. The sharpness
/// claim itself is asserted headlessly in tests/test_font_quality.cpp; this
/// checks the on-screen path actually uses it (issue #52).
void hinting_applies_at_small_and_large_sizes() {
  struct SizeCase {
    int zoom_px;
    const char* what;
  };
  const SizeCase cases[] = {{12, "smallest zoom level"}, {64, "large zoom level"}};
  for (const SizeCase& c : cases) {
    zordak::App app;
    test::AppSpec spec;
    spec.zoom_px = c.zoom_px;
    if (!test::init_app(app, spec, "hinting size app")) continue;
    std::string error;
    app.feed("\x1b[2J\x1b[H\x1b[1;1HMMMMM");
    Frame frame = render_frame(app, error, "hinting size fixture");
    if (!frame.ok) {
      app.shutdown();
      continue;
    }
    const int cell_w = app.cell_width();
    const int cell_h = app.cell_height();
    const std::vector<std::uint8_t> first =
        test::cell_bitmap(frame.rgb, frame.width, 0, 0, cell_w, cell_h);
    test::expect(test::cell_ink(frame.rgb, frame.width, frame.height, 0, 0, cell_w, cell_h,
                                frame.background) > 0,
                 "the hinted glyph has ink at this size");

    // Determinism: same state, same pixels on a second render.
    Frame again = render_frame(app, error, "hinting size repeat");
    if (again.ok) {
      test::expect(test::cell_bitmap(again.rgb, again.width, 0, 0, cell_w, cell_h) == first,
                   "the same glyph renders identically on a second frame");
    }
    app.shutdown();

    // Same input through a fresh app at the same size: hinting must not carry
    // state across instances.
    zordak::App other;
    test::AppSpec other_spec;
    other_spec.zoom_px = c.zoom_px;
    if (!test::init_app(other, other_spec, "hinting size app (repeat)")) continue;
    std::string other_error;
    other.feed("\x1b[2J\x1b[H\x1b[1;1HMMMMM");
    Frame other_frame = render_frame(other, other_error, "hinting size repeat app");
    if (other_frame.ok) {
      test::expect(
          test::cell_bitmap(other_frame.rgb, other_frame.width, 0, 0, cell_w, cell_h) == first,
          "the same glyph renders identically in a fresh app at this size");
    }
    other.shutdown();
  }
}

/// Small text uses the aggressive TrueType interpreter version and the choice
/// reaches the rendered pixels. Proof: for a bytecode-hinted glyph, the on-screen
/// coverage matches a raw FreeType rasterisation at the version the policy picked
/// and departs from the other version — so the version is not a no-op on the path
/// that draws. Directional (an error bound, not a pixel golden), so a FreeType
/// bump does not fail spuriously.
void small_text_uses_the_aggressive_interpreter() {
  struct Case {
    int zoom_px;
    long expect_version;
    std::uint32_t other_version;
  };
  // 16 px and 40 px are inside the aggressive band, so the render must match v35
  // and not v40. 96 px is past the threshold, where the reverse must hold. Only
  // ASCII, because only bytecode-hinted glyphs depend on the interpreter.
  for (const Case& c : {Case{16, 35, 40}, Case{40, 35, 40}}) {
    zordak::App app;
    test::AppSpec spec;
    spec.zoom_px = c.zoom_px;
    if (!test::init_app(app, spec, "interpreter app")) continue;
    test::expect(app.font_interpreter_version() == c.expect_version,
                 "the app uses the intended interpreter version for this zoom level");

    constexpr char kGlyph = 'H';
    app.feed(std::string("\x1b[2J\x1b[H\x1b[1;1H") + kGlyph);
    std::string error;
    Frame frame = render_frame(app, error, "interpreter fixture");
    if (!frame.ok) {
      app.shutdown();
      continue;
    }
    const int cell_w = app.cell_width();
    const int cell_h = app.cell_height();
    const test::Rgb bg = frame.background;
    // The app's foreground is plain white on the default background; probe the
    // brightest channel in the cell to get the full-ink pixel value.
    const test::Rgb peak = cell_peak(frame.rgb, frame.width, 0, 0, cell_w, cell_h);
    const auto fg = static_cast<std::uint8_t>(peak.r);
    const auto bgc = static_cast<double>(bg.r);
    if (static_cast<double>(fg) <= bgc) {
      test::expect(false, "the interpreter fixture draws ink at this size");
      app.shutdown();
      continue;
    }

    // Coverage -> screen channel for these exact colours, in the space the
    // renderer blends in (linear light, #51), so the comparison is texel-exact.
    // step=1: the table is indexed by raw coverage, so every value must be
    // present (the default step would make table[coverage] out of bounds).
    const std::vector<font_quality::GammaSample> table =
        font_quality::gamma_table(fg, static_cast<std::uint8_t>(bg.r), 1);

    // Independent rasterisation of the same face at the same pixel size and both
    // interpreter versions, compared texel-for-texel against the screen. Match on
    // the offset the renderer uses: x = cell origin + bitmap_left,
    // y = ascent - bitmap_top.
    auto total_error = [&](std::uint32_t version, int& compared) -> double {
      std::string raster_error;
      const font_quality::RawGlyph g =
          font_quality::rasterize_raw_glyph(bundled_font("MonofurNerdFontMono-Regular.ttf"),
                                            c.zoom_px, version, kGlyph, raster_error);
      if (!g.ok) return -1.0;
      double sum = 0.0;
      compared = 0;
      for (int j = 0; j < g.height; ++j) {
        for (int i = 0; i < g.width; ++i) {
          const double coverage =
              g.pixels[static_cast<std::size_t>(j) * static_cast<std::size_t>(g.width) +
                       static_cast<std::size_t>(i)];
          const int x = g.left + i;
          const int y = g.ascent - g.top + j;
          if (x < 0 || y < 0 || x >= cell_w || y >= cell_h) continue;
          const double want = table[static_cast<std::size_t>(coverage)].linear_channel;
          const Rgb got = test::pixel_at(frame.rgb, frame.width, x, y);
          sum += std::fabs(static_cast<double>(got.r) - want);
          ++compared;
        }
      }
      return compared > 0 ? sum / compared : -1.0;
    };

    int chosen_compared = 0;
    int other_compared = 0;
    const double chosen_error =
        total_error(static_cast<std::uint32_t>(c.expect_version), chosen_compared);
    const double other_error = total_error(c.other_version, other_compared);
    test::expect(chosen_compared > 4, "enough texels were compared against the screen");
    if (chosen_error < 0.0 || other_error < 0.0) {
      app.shutdown();
      continue;
    }
    // The two versions genuinely rasterise this glyph differently here, so a
    // closer match to one of them is meaningful.
    test::expect(chosen_error + 2.0 < other_error,
                 "the rendered glyph matches its own interpreter version and not the other");
    app.shutdown();
  }

  // Past the threshold the app must switch to the default. The versions nearly
  // converge up there, so this asserts the policy choice rather than a pixel gap.
  {
    zordak::App app;
    test::AppSpec spec;
    spec.zoom_px = 96;
    if (test::init_app(app, spec, "interpreter app")) {
      test::expect(app.font_interpreter_version() == 40,
                   "past the threshold the app renders with the default interpreter");
      app.shutdown();
    }
  }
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

  // Faint blends the white glyph halfway toward the dark background, so its
  // brightest antialiased pixel must sit strictly between the background and
  // the solid white glyph's. Compared by brightness rather than by ink *count*:
  // faint and solid cover the same pixels, only the colour differs, so a count
  // says nothing once coverage is blended in the right space.
  const Rgb faint_peak = cell_peak(frame.rgb, frame.width, 2, 0, cell_w, cell_h);
  const Rgb solid_peak = cell_peak(frame.rgb, frame.width, 3, 0, cell_w, cell_h);
  test::expect(solid_peak.r > faint_peak.r && faint_peak.r > frame.background.r,
               "faint text renders between the background and solid text");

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
  mid_coverage_is_blended_in_linear_light();
  clear_margin_is_linear_light_too();
  hinting_applies_at_small_and_large_sizes();
  small_text_uses_the_aggressive_interpreter();
  inverse_faint_and_invisible_pixels();
  styles_and_wide_cells();
  cursor_shapes_and_modes();
  live_writes_and_alternate_screen();
  selection_highlights_cells();
  return test::report("render");
}
