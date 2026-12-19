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
  std::vector<std::uint8_t> second_rgb;
  int second_width = 0;
  int second_height = 0;
  if (!render_frame(app, watch, "second grid frame", second_rgb, second_width, second_height,
                    error)) {
    std::fprintf(stderr, "second render failed: %s\n", error.c_str());
    return 1;
  }
  expect(second_rgb == rgb, "static sample renders identically");

  // Escape still quits.
  SDL_Event esc{};
  esc.type = SDL_KEYDOWN;
  esc.key.keysym.sym = SDLK_ESCAPE;
  esc.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
  expect(!app.handle_event(esc), "Escape quits");

  app.shutdown();
  if (failures == 0) {
    std::printf("all synthetic window event tests passed\n");
  }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
