#include "app.hpp"

#include <SDL.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "zordak/terminal.hpp"
#include "zordak/terminal_frame.hpp"

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t newline = text.find('\n', start);
    const std::size_t end = newline == std::string::npos ? text.size() : newline;
    lines.push_back(text.substr(start, end - start));
    if (newline == std::string::npos) {
      break;
    }
    start = newline + 1;
  }
  return lines;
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

int cell_ink(const std::vector<std::uint8_t>& rgb, int width, int height, int col, int row,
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

bool render_frame(zordak::App& app, std::vector<std::uint8_t>& rgb, int& width, int& height,
                  std::string& error) {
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
  return true;
}

bool init_static_app(zordak::App& app, int width, int height, std::string& error) {
  zordak::AppOptions options;
  options.window_width = width;
  options.window_height = height;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;
  return app.init(options, error);
}

std::string make_line(std::size_t length) {
  std::string out;
  out.reserve(length);
  for (std::size_t i = 0; i < length; ++i) {
    out.push_back(static_cast<char>('0' + (i % 10)));
  }
  return out;
}

void expect_wrapped(const std::string& text, const std::string& content, int cols,
                    const char* label) {
  const std::vector<std::string> lines = split_lines(text);
  const std::size_t expected_lines =
      (content.size() + static_cast<std::size_t>(cols) - 1) / static_cast<std::size_t>(cols);
  bool ok = lines.size() == expected_lines;
  if (ok) {
    for (std::size_t i = 0; i < lines.size(); ++i) {
      const std::string expected =
          content.substr(i * static_cast<std::size_t>(cols), static_cast<std::size_t>(cols));
      if (lines[i] != expected) {
        ok = false;
        break;
      }
    }
  }
  if (!ok) {
    std::fprintf(stderr, "FAIL %s: unexpected wrap for %d cols:\n", label, cols);
    for (const std::string& line : lines) {
      std::fprintf(stderr, "  [%s]\n", line.c_str());
    }
    ++failures;
  }
}

void test_app_reflow_on_resize() {
  zordak::App app;
  std::string error;
  expect(init_static_app(app, 1500, 600, error), "init static app 1500x600");
  expect(app.grid_cols() == 100 && app.grid_rows() == 20, "initial grid is 100x20");

  const std::string content = make_line(100);
  app.feed("\x1b[2J\x1b[H" + content);
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  expect(render_frame(app, rgb, width, height, error), "render initial 100-col line");
  expect_wrapped(app.terminal_text(), content, 100, "initial 100-col wrap");

  // Narrower window: 30 cols; the 100-char line reflows into four rows.
  app.resize_window(450, 600);
  expect(render_frame(app, rgb, width, height, error), "render narrower window");
  expect(app.grid_cols() == 30 && app.grid_rows() == 20, "narrow grid is 30x20");
  expect_wrapped(app.terminal_text(), content, 30, "reflowed 30-col wrap");

  // Wider window again: 100 cols; the line fits in one row again.
  app.resize_window(1500, 600);
  expect(render_frame(app, rgb, width, height, error), "render wider window");
  expect(app.grid_cols() == 100 && app.grid_rows() == 20, "wide grid is 100x20");
  expect_wrapped(app.terminal_text(), content, 100, "reflowed 100-col wrap");

  // No stale quads: the final cell of the wide line has ink, and old row 3 is
  // uniform background after the line collapsed back to one row.
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  Rgb background;
  expect(uniform_cell(rgb, width, height, 0, 3, cell_w, cell_h, background),
         "row 3 is blank after growing wider");
  expect(cell_ink(rgb, width, height, 99, 0, cell_w, cell_h, background) > 0,
         "last cell of 100-char line has glyph ink");
  app.shutdown();
}

void test_small_window_clamps_to_one_cell() {
  zordak::App app;
  std::string error;
  expect(init_static_app(app, 900, 600, error), "init static app for clamp test");
  app.feed("\x1b[2J\x1b[Hhi");
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  expect(render_frame(app, rgb, width, height, error), "render before tiny resize");

  app.resize_window(10, 10);
  expect(render_frame(app, rgb, width, height, error), "render tiny window");
  expect(app.grid_cols() == 1 && app.grid_rows() == 1, "tiny window clamps to 1x1 grid");
  expect(width > 0 && height > 0, "tiny frame rendered");

  app.resize_window(900, 600);
  expect(render_frame(app, rgb, width, height, error), "render restored window");
  expect(app.grid_cols() == 60 && app.grid_rows() == 20, "grid restored after growing");
  expect(app.terminal_text().find("hi") != std::string::npos, "content preserved across clamps");
  app.shutdown();
}

void test_pty_winsize_follows_window_resize() {
  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 900;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = true;
  options.command = {"/bin/sh", "-c", "sleep 0.5; stty size"};
  std::string error;
  expect(app.init(options, error), "init PTY resize app");
  app.resize_window(1200, 750);

  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  bool got = false;
  while (std::chrono::steady_clock::now() < deadline) {
    if (!render_frame(app, rgb, width, height, error)) {
      std::fprintf(stderr, "render failed: %s\n", error.c_str());
      break;
    }
    if (app.terminal_text().find("25 80") != std::string::npos) {
      got = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  expect(app.grid_cols() == 80 && app.grid_rows() == 25, "app grid follows window resize");
  expect(got, "PTY child sees resized winsize (25 80)");
  app.shutdown();
}

std::string frame_row_text(const zordak::Terminal& terminal, zordak::RenderState& render, int row) {
  render.update(terminal);
  const zordak::TerminalFrame frame = zordak::TerminalFrame::from_snapshot(render.snapshot());
  std::string text;
  for (const zordak::FrameCell& cell : frame.grid[static_cast<std::size_t>(row)].cells) {
    text += cell.graphemes.empty() ? std::string(" ") : cell.graphemes;
  }
  return text;
}

void test_scrollback_offset_preserved_on_resize() {
  zordak::Terminal terminal(6, 3);
  zordak::RenderState render;
  terminal.vt_write("line0\r\nline1\r\nline2\r\nline3\r\nline4\r\nline5");
  expect(frame_row_text(terminal, render, 0).starts_with("line3"), "starts at bottom viewport");
  terminal.scroll_viewport_delta(-2);
  expect(frame_row_text(terminal, render, 0).starts_with("line1"), "scrolled up two rows");
  terminal.resize(8, 3, 8, 16);
  expect(frame_row_text(terminal, render, 0).starts_with("line1"),
         "scrollback offset preserved when widening");
  expect(frame_row_text(terminal, render, 2).starts_with("line3"),
         "bottom scrolled line stays in view");
}

}  // namespace

int main() {
  test_app_reflow_on_resize();
  test_small_window_clamps_to_one_cell();
  test_pty_winsize_follows_window_resize();
  test_scrollback_offset_preserved_on_resize();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all resize/reflow tests passed\n");
  return 0;
}
