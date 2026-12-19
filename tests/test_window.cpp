#include "app.hpp"

#include <SDL.h>

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;
int watch_delay_ms = 100;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

struct Rgb {
  int r = 0;
  int g = 0;
  int b = 0;
  friend bool operator==(const Rgb&, const Rgb&) = default;
};

Rgb pixel_at(const std::vector<std::uint8_t>& rgb, int width, int x, int y) {
  const auto index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)) *
                     3;
  return Rgb{rgb[index], rgb[index + 1], rgb[index + 2]};
}

// Returns true when every interior pixel of the cell has the same color.
bool uniform_cell(const std::vector<std::uint8_t>& rgb, int width, int height, int col, int row,
                  int cell_w, int cell_h, Rgb& color) {
  const int x0 = col * cell_w;
  const int y0 = row * cell_h;
  if (x0 < 0 || y0 < 0 || x0 + cell_w > width || y0 + cell_h > height || cell_w < 4 || cell_h < 4) {
    return false;
  }
  color = pixel_at(rgb, width, x0 + cell_w / 2, y0 + cell_h / 2);
  for (int y = y0 + 2; y < y0 + cell_h - 2; ++y) {
    for (int x = x0 + 2; x < x0 + cell_w - 2; ++x) {
      if (!(pixel_at(rgb, width, x, y) == color)) {
        return false;
      }
    }
  }
  return true;
}

bool cell_pixels_differ(const std::vector<std::uint8_t>& rgb, int width, int col_a, int row_a,
                        int col_b, int row_b, int cell_w, int cell_h) {
  const int ax = col_a * cell_w;
  const int ay = row_a * cell_h;
  const int bx = col_b * cell_w;
  const int by = row_b * cell_h;
  for (int y = 0; y < cell_h; ++y) {
    for (int x = 0; x < cell_w; ++x) {
      if (!(pixel_at(rgb, width, ax + x, ay + y) == pixel_at(rgb, width, bx + x, by + y))) {
        return true;
      }
    }
  }
  return false;
}

int ink_pixels(const std::vector<std::uint8_t>& rgb, int width, int height, int col, int row,
               int cell_w, int cell_h, Rgb background) {
  const int x0 = col * cell_w;
  const int y0 = row * cell_h;
  int count = 0;
  for (int y = y0; y < y0 + cell_h && y < height; ++y) {
    for (int x = x0; x < x0 + cell_w && x < width; ++x) {
      if (!(pixel_at(rgb, width, x, y) == background)) {
        ++count;
      }
    }
  }
  return count;
}

bool render_frame(zordak::App& app, bool watch, const char* label, std::vector<std::uint8_t>& rgb,
                  int& width, int& height, std::string& error) {
  SDL_Event event;
  while (SDL_PollEvent(&event) != 0) {
    if (!app.handle_event(event)) {
      error = "unexpected quit event";
      return false;
    }
  }
  if (!app.update(error)) {
    return false;
  }
  app.draw();
  if (!app.read_pixels(rgb, width, height, error)) {
    return false;
  }
  app.present();
  if (watch) {
    std::fprintf(stderr, "[watch] %-28s grid=%dx%d cell=%dx%d cursor=(%d,%d)\n", label,
                 app.grid_cols(), app.grid_rows(), app.cell_width(), app.cell_height(),
                 app.cursor_col(), app.cursor_row());
    std::fflush(stderr);
    SDL_Delay(static_cast<Uint32>(watch_delay_ms));
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  bool watch = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--watch") {
      watch = true;
    } else if (arg == "--delay-ms") {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--delay-ms requires a value\n");
        return 1;
      }
      const std::string_view value_text = argv[++i];
      int value = 0;
      const auto [end, ec] =
          std::from_chars(value_text.data(), value_text.data() + value_text.size(), value);
      if (ec != std::errc{} || end != value_text.data() + value_text.size() || value < 0 ||
          value > 60000) {
        std::fprintf(stderr, "invalid --delay-ms value: %s\n", argv[i]);
        return 1;
      }
      watch_delay_ms = value;
    } else {
      std::fprintf(stderr, "usage: %s [--watch] [--delay-ms N]\n",
                   argc > 0 ? argv[0] : "zordak_event_tests");
      return 1;
    }
  }

  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 1200;
  options.window_height = 800;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;

  std::string error;
  if (!app.init(options, error)) {
    std::fprintf(stderr, "app init failed: %s\n", error.c_str());
    return 1;
  }

  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  if (!render_frame(app, watch, "initial grid", rgb, width, height, error)) {
    std::fprintf(stderr, "initial render failed: %s\n", error.c_str());
    return 1;
  }

  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  expect(width == 1200 && height == 800, "initial drawable size is 1200x800");
  expect(cell_w > 0 && cell_h > 0, "cell size measured from font");
  expect(app.grid_cols() == width / cell_w, "grid cols from drawable width");
  expect(app.grid_rows() == height / cell_h, "grid rows from drawable height");
  expect(app.grid_cols() >= 20 && app.grid_rows() >= 8, "grid large enough for sample");
  expect(app.cursor_col() == 9 && app.cursor_row() == 5, "sample cursor at row 5 col 9");

  // Row 0 col 0 is the bold green 'z' glyph: the cell must contain ink over
  // the default background.
  Rgb blank_color;
  expect(uniform_cell(rgb, width, height, 0, 4, cell_w, cell_h, blank_color),
         "blank cell is uniform background");
  const int glyph_ink = ink_pixels(rgb, width, height, 0, 0, cell_w, cell_h, blank_color);
  expect(glyph_ink > 0, "text cell contains glyph pixels");
  Rgb row0_color;
  expect(!uniform_cell(rgb, width, height, 0, 0, cell_w, cell_h, row0_color),
         "text cell is not uniform background");

  // Row 1 starts with a space cell carrying a blue background.
  Rgb blue_bg;
  expect(uniform_cell(rgb, width, height, 0, 1, cell_w, cell_h, blue_bg),
         "blue background cell is uniform");
  expect(blue_bg.b > blue_bg.r + 20 && blue_bg.b > blue_bg.g, "blue background cell is blue");

  // Cursor cell (blank) is a solid cursor-colored block; the neighboring blank
  // cell is default background.
  Rgb cursor_color;
  expect(uniform_cell(rgb, width, height, app.cursor_col(), app.cursor_row(), cell_w, cell_h,
                      cursor_color),
         "cursor cell is a solid block");
  expect(cursor_color.r > 180 && cursor_color.g > 180 && cursor_color.b > 180,
         "cursor block uses bright foreground color");
  expect(!(cursor_color == blank_color), "cursor differs from default background");
  Rgb neighbor_color;
  expect(uniform_cell(rgb, width, height, app.cursor_col() + 1, app.cursor_row(), cell_w, cell_h,
                      neighbor_color),
         "cell right of cursor is uniform");
  expect(neighbor_color == blank_color, "cell right of cursor is default background");

  // A second frame of the static sample renders identically.
  {
    std::vector<std::uint8_t> second_rgb;
    int second_width = 0;
    int second_height = 0;
    if (!render_frame(app, watch, "second grid frame", second_rgb, second_width, second_height,
                      error)) {
      std::fprintf(stderr, "second render failed: %s\n", error.c_str());
      return 1;
    }
    expect(second_rgb == rgb, "static sample renders identically");
  }

  // Style fixture: truecolor background, invisible text, bold vs normal,
  // italic vs normal, underline, and strikethrough.
  app.feed(
      "\x1b[2J\x1b[H"
      "\x1b[48;2;12;34;56m \x1b[0m"
      "\x1b[1;2H\x1b[8mHIDDEN\x1b[0m"
      "\x1b[2;1HM\x1b[2;2H\x1b[1mM\x1b[0m"
      "\x1b[3;1Hi\x1b[3;2H\x1b[3mi\x1b[0m"
      "\x1b[4;1H\x1b[4mUU\x1b[0m"
      "\x1b[5;1H\x1b[9mSS\x1b[0m"
      "\x1b[6;1H");
  std::vector<std::uint8_t> style_rgb;
  int style_width = 0;
  int style_height = 0;
  if (!render_frame(app, watch, "style fixture", style_rgb, style_width, style_height, error)) {
    std::fprintf(stderr, "style fixture render failed: %s\n", error.c_str());
    return 1;
  }
  Rgb truecolor_bg;
  expect(uniform_cell(style_rgb, style_width, style_height, 0, 0, cell_w, cell_h, truecolor_bg),
         "truecolor background cell is uniform");
  expect(truecolor_bg == Rgb{12, 34, 56}, "truecolor background is exact");
  Rgb hidden_color;
  expect(uniform_cell(style_rgb, style_width, style_height, 1, 0, cell_w, cell_h, hidden_color),
         "invisible text cell is uniform");
  expect(hidden_color == blank_color, "invisible text draws no glyph");
  const int normal_ink =
      ink_pixels(style_rgb, style_width, style_height, 0, 1, cell_w, cell_h, blank_color);
  const int bold_ink =
      ink_pixels(style_rgb, style_width, style_height, 1, 1, cell_w, cell_h, blank_color);
  expect(normal_ink > 0 && bold_ink > normal_ink, "bold glyph has more ink than normal");
  expect(cell_pixels_differ(style_rgb, style_width, 0, 2, 1, 2, cell_w, cell_h),
         "italic glyph differs from normal");
  expect(ink_pixels(style_rgb, style_width, style_height, 1, 2, cell_w, cell_h, blank_color) > 0,
         "italic glyph contains ink");
  const Rgb underline_left = pixel_at(style_rgb, style_width, 1, 3 * cell_h + cell_h - 1);
  const Rgb underline_right = pixel_at(style_rgb, style_width, cell_w - 2, 3 * cell_h + cell_h - 1);
  expect(!(underline_left == blank_color) && underline_left == underline_right,
         "underline spans the cell width at the cell bottom");
  const Rgb strike_pixel = pixel_at(style_rgb, style_width, 1, 4 * cell_h + cell_h / 2);
  expect(strike_pixel == cursor_color, "strikethrough line spans cell at mid-height");

  // Cursor shapes and visibility: park on a blank cell at row 1, col 1.
  app.feed("\x1b[2J\x1b[H\x1b[2;2H");
  {
    app.feed("\x1b[2 q");
    std::vector<std::uint8_t> block_rgb;
    int bw = 0;
    int bh = 0;
    if (!render_frame(app, watch, "cursor block", block_rgb, bw, bh, error)) {
      return 1;
    }
    Rgb cursor_cell;
    expect(uniform_cell(block_rgb, bw, bh, 1, 1, cell_w, cell_h, cursor_cell),
           "block cursor cell solid");
    expect(cursor_cell == cursor_color, "block cursor color");
    expect(app.cursor_style() == zordak::CursorStyle::Block, "cursor style block");
  }
  {
    app.feed("\x1b[6 q");
    std::vector<std::uint8_t> bar_rgb;
    int bw = 0;
    int bh = 0;
    if (!render_frame(app, watch, "cursor bar", bar_rgb, bw, bh, error)) {
      return 1;
    }
    expect(app.cursor_style() == zordak::CursorStyle::Bar, "cursor style bar");
    const int x0 = cell_w;
    const int y0 = cell_h;
    expect(pixel_at(bar_rgb, bw, x0, y0 + cell_h / 2) == cursor_color,
           "bar cursor left edge is cursor color");
    expect(pixel_at(bar_rgb, bw, x0 + cell_w / 2, y0 + cell_h / 2) == blank_color,
           "bar cursor cell interior is background");
  }
  {
    app.feed("\x1b[4 q");
    std::vector<std::uint8_t> under_rgb;
    int bw = 0;
    int bh = 0;
    if (!render_frame(app, watch, "cursor underline", under_rgb, bw, bh, error)) {
      return 1;
    }
    expect(app.cursor_style() == zordak::CursorStyle::Underline, "cursor style underline");
    const int x0 = cell_w;
    const int y0 = cell_h;
    expect(pixel_at(under_rgb, bw, x0 + cell_w / 2, y0 + cell_h - 1) == cursor_color,
           "underline cursor bottom edge is cursor color");
    expect(pixel_at(under_rgb, bw, x0 + cell_w / 2, y0 + cell_h / 2) == blank_color,
           "underline cursor upper cell is background");
  }
  {
    app.set_default_cursor_style(zordak::CursorStyle::HollowBlock);
    app.feed("\x1b[0 q");
    std::vector<std::uint8_t> hollow_rgb;
    int bw = 0;
    int bh = 0;
    if (!render_frame(app, watch, "cursor hollow", hollow_rgb, bw, bh, error)) {
      return 1;
    }
    expect(app.cursor_style() == zordak::CursorStyle::HollowBlock, "cursor style hollow");
    const int x0 = cell_w;
    const int y0 = cell_h;
    expect(pixel_at(hollow_rgb, bw, x0, y0) == cursor_color, "hollow cursor border pixel");
    expect(pixel_at(hollow_rgb, bw, x0 + cell_w - 1, y0 + cell_h - 1) == cursor_color,
           "hollow cursor opposite border pixel");
    expect(pixel_at(hollow_rgb, bw, x0 + cell_w / 2, y0 + cell_h / 2) == blank_color,
           "hollow cursor center is background");
  }
  {
    app.feed("\x1b[?25l");
    std::vector<std::uint8_t> hidden_rgb;
    int bw = 0;
    int bh = 0;
    if (!render_frame(app, watch, "cursor hidden", hidden_rgb, bw, bh, error)) {
      return 1;
    }
    expect(!app.cursor_visible(), "cursor hidden flag");
    Rgb cell;
    expect(uniform_cell(hidden_rgb, bw, bh, 1, 1, cell_w, cell_h, cell) && cell == blank_color,
           "hidden cursor leaves cell background");
  }
  {
    app.feed("\x1b[?25h\x1b[1 q");
    std::vector<std::uint8_t> blink_rgb;
    int bw = 0;
    int bh = 0;
    if (!render_frame(app, watch, "cursor blinking block", blink_rgb, bw, bh, error)) {
      return 1;
    }
    expect(app.cursor_visible() && app.cursor_blinking(), "cursor visible blinking state");
    expect(app.cursor_style() == zordak::CursorStyle::Block, "blinking cursor is block");
    Rgb cell;
    expect(uniform_cell(blink_rgb, bw, bh, 1, 1, cell_w, cell_h, cell) && cell == cursor_color,
           "blinking cursor drawn as solid block");
    app.feed("\x1b[2 q");
  }

  // Live VT write: clear the screen and replace it with new colored text,
  // moving the cursor to row 2, col 6.
  app.feed("\x1b[2J\x1b[H\x1b[1;33mhello\x1b[0m \x1b[7;32minverse\x1b[0m\r\nline two\x1b[3;7H");
  std::vector<std::uint8_t> live_rgb;
  int live_width = 0;
  int live_height = 0;
  if (!render_frame(app, watch, "live VT write", live_rgb, live_width, live_height, error)) {
    std::fprintf(stderr, "live VT render failed: %s\n", error.c_str());
    return 1;
  }
  expect(app.cursor_col() == 6 && app.cursor_row() == 2, "live VT cursor at row 2 col 6");
  Rgb live_cursor;
  expect(uniform_cell(live_rgb, live_width, live_height, app.cursor_col(), app.cursor_row(), cell_w,
                      cell_h, live_cursor),
         "live cursor cell is a solid block");
  expect(live_cursor == cursor_color, "live cursor uses cursor color");
  Rgb old_cursor;
  expect(uniform_cell(live_rgb, live_width, live_height, 9, 5, cell_w, cell_h, old_cursor),
         "old cursor cell is uniform again");
  expect(old_cursor == blank_color, "old cursor cell returned to background");
  expect(ink_pixels(live_rgb, live_width, live_height, 0, 0, cell_w, cell_h, blank_color) > 0,
         "live text cell contains glyph pixels");
  expect(pixel_at(live_rgb, live_width, 2, cell_h + 2) == blank_color,
         "cleared blue background cell is default background");

  // Alternate screen: magenta background cell and cursor on row 3, col 11.
  app.feed("\x1b[?1049h\x1b[2J\x1b[H\x1b[45;97malt \x1b[0m\x1b[4;12H");
  std::vector<std::uint8_t> alt_rgb;
  int alt_width = 0;
  int alt_height = 0;
  if (!render_frame(app, watch, "alternate screen", alt_rgb, alt_width, alt_height, error)) {
    std::fprintf(stderr, "alternate screen render failed: %s\n", error.c_str());
    return 1;
  }
  expect(app.cursor_col() == 11 && app.cursor_row() == 3, "alternate cursor at row 3 col 11");
  Rgb alt_bg;
  expect(uniform_cell(alt_rgb, alt_width, alt_height, 3, 0, cell_w, cell_h, alt_bg),
         "alternate screen magenta cell is uniform");
  expect(!(alt_bg == blank_color) && alt_bg.r > alt_bg.g && alt_bg.b > alt_bg.g,
         "alternate magenta background");
  Rgb alt_cursor;
  expect(uniform_cell(alt_rgb, alt_width, alt_height, app.cursor_col(), app.cursor_row(), cell_w,
                      cell_h, alt_cursor),
         "alternate cursor cell is solid");
  expect(alt_cursor == cursor_color, "alternate cursor uses cursor color");

  // Switch back to the primary screen; its content and cursor are restored.
  app.feed("\x1b[?1049l");
  std::vector<std::uint8_t> restored_rgb;
  int restored_width = 0;
  int restored_height = 0;
  if (!render_frame(app, watch, "primary screen restored", restored_rgb, restored_width,
                    restored_height, error)) {
    std::fprintf(stderr, "primary restore render failed: %s\n", error.c_str());
    return 1;
  }
  expect(app.cursor_col() == 6 && app.cursor_row() == 2, "primary cursor restored");
  expect(pixel_at(restored_rgb, restored_width, 3 * cell_w + 2, 2) == blank_color,
         "alternate magenta background is gone on primary");
  Rgb restored_cursor;
  expect(uniform_cell(restored_rgb, restored_width, restored_height, app.cursor_col(),
                      app.cursor_row(), cell_w, cell_h, restored_cursor),
         "restored cursor cell is solid");
  expect(restored_cursor == cursor_color, "restored cursor uses cursor color");

  // Plain Escape is forwarded (does not quit); Ctrl+Shift+Q quits.
  SDL_Event esc{};
  esc.type = SDL_KEYDOWN;
  esc.key.keysym.sym = SDLK_ESCAPE;
  esc.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
  expect(app.handle_event(esc), "Escape is forwarded, does not quit");
  SDL_Event quit{};
  quit.type = SDL_KEYDOWN;
  quit.key.keysym.sym = SDLK_q;
  quit.key.keysym.scancode = SDL_SCANCODE_Q;
  quit.key.keysym.mod = KMOD_CTRL | KMOD_SHIFT;
  expect(!app.handle_event(quit), "Ctrl+Shift+Q quits");

  app.shutdown();
  if (failures == 0) {
    std::printf("all synthetic window event tests passed\n");
  }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
