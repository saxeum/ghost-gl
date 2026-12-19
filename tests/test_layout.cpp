// Grid layout: window resize -> reflow + PTY winsize, zoom steps -> cell metrics
// and scrollback clamping. All offscreen.

#include "harness.hpp"

#include "zordak/terminal.hpp"
#include "zordak/terminal_frame.hpp"
#include "zordak/zoom.hpp"

#include <SDL.h>

#include <string>
#include <vector>

namespace {

using test::Rgb;

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  for (;;) {
    const std::size_t newline = text.find('\n', start);
    const std::size_t end = newline == std::string::npos ? text.size() : newline;
    lines.push_back(text.substr(start, end - start));
    if (newline == std::string::npos) break;
    start = newline + 1;
  }
  return lines;
}

std::string digits(std::size_t length) {
  std::string out;
  out.reserve(length);
  for (std::size_t i = 0; i < length; ++i) out.push_back(static_cast<char>('0' + (i % 10)));
  return out;
}

/// Asserts that `text` is exactly `content` reflowed at `cols` columns.
void expect_wrapped(const std::string& text, const std::string& content, int cols,
                    const char* label) {
  const std::vector<std::string> lines = split_lines(text);
  const auto expected_lines =
      (content.size() + static_cast<std::size_t>(cols) - 1) / static_cast<std::size_t>(cols);
  bool ok = lines.size() == expected_lines;
  for (std::size_t i = 0; ok && i < lines.size(); ++i) {
    ok = lines[i] ==
         content.substr(i * static_cast<std::size_t>(cols), static_cast<std::size_t>(cols));
  }
  if (ok) return;
  std::fprintf(stderr, "FAIL %s: unexpected wrap at %d cols:\n", label, cols);
  for (const std::string& line : lines) std::fprintf(stderr, "  [%s]\n", line.c_str());
  ++test::failures;
}

std::string row_text(const zordak::Terminal& terminal, zordak::RenderState& render, int row) {
  render.update(terminal);
  const zordak::TerminalFrame frame = zordak::TerminalFrame::from_snapshot(render.snapshot());
  std::string text;
  for (const zordak::FrameCell& cell : frame.grid[static_cast<std::size_t>(row)].cells) {
    text += cell.graphemes.empty() ? std::string(" ") : cell.graphemes;
  }
  return text;
}

void zoom_steps_clamp_at_the_ends() {
  test::expect_eq(zordak::next_zoom(30), 32, "next zoom above the default font size");
  test::expect_eq(zordak::previous_zoom(30), 28, "previous zoom below the default font size");
  test::expect_eq(zordak::next_zoom(13), 14, "next zoom from between two levels");
  test::expect_eq(zordak::previous_zoom(13), 12, "previous zoom from between two levels");
  test::expect_eq(zordak::next_zoom(zordak::kZoomLevels.back()), zordak::kZoomLevels.back(),
                  "next zoom clamps at the maximum");
  test::expect_eq(zordak::previous_zoom(zordak::kZoomLevels.front()), zordak::kZoomLevels.front(),
                  "previous zoom clamps at the minimum");
}

void window_resize_reflows_and_resizes_the_pty() {
  zordak::App app;
  test::AppSpec spec;
  spec.width = 1500;
  spec.height = 600;
  if (!test::init_app(app, spec, "reflow app")) return;

  std::string error;
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  test::expect(app.grid_cols() == 100 && app.grid_rows() == 20, "initial grid is 100x20");

  const std::string content = digits(100);
  app.feed("\x1b[2J\x1b[H" + content);
  test::expect(test::render(app, rgb, width, height, error), "render 100-col line");
  expect_wrapped(app.terminal_text(), content, 100, "initial wrap");

  app.resize_window(450, 600);
  test::expect(test::render(app, rgb, width, height, error), "render narrower window");
  test::expect(app.grid_cols() == 30 && app.grid_rows() == 20, "narrow grid is 30x20");
  expect_wrapped(app.terminal_text(), content, 30, "reflowed wrap");

  app.resize_window(1500, 600);
  test::expect(test::render(app, rgb, width, height, error), "render wider window");
  test::expect(app.grid_cols() == 100 && app.grid_rows() == 20, "wide grid is 100x20");
  expect_wrapped(app.terminal_text(), content, 100, "wrap after growing back");

  // No stale quads survive the reflow: row 3 is blank again, and the last cell
  // of the single-line content still has glyph ink.
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  Rgb background;
  test::expect(test::uniform_cell(rgb, width, height, 0, 3, cell_w, cell_h, background) &&
                   background == test::pixel_at(rgb, width, 4, 4),
               "row 3 is blank background after growing wider");
  test::expect(test::cell_ink(rgb, width, height, 99, 0, cell_w, cell_h, background) > 0,
               "last cell of the reflowed line has glyph ink");
  app.shutdown();
}

void tiny_window_clamps_to_one_cell() {
  zordak::App app;
  test::AppSpec spec;
  spec.width = 900;
  spec.height = 600;
  if (!test::init_app(app, spec, "clamp app")) return;
  std::string error;
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  app.feed("\x1b[2J\x1b[Hhi");
  test::expect(test::render(app, rgb, width, height, error), "render before tiny resize");

  app.resize_window(10, 10);
  test::expect(test::render(app, rgb, width, height, error), "render tiny window");
  test::expect(app.grid_cols() == 1 && app.grid_rows() == 1, "tiny window clamps to a 1x1 grid");
  test::expect(width > 0 && height > 0, "tiny frame still renders");

  app.resize_window(900, 600);
  test::expect(test::render(app, rgb, width, height, error), "render restored window");
  test::expect(app.grid_cols() == 60 && app.grid_rows() == 20, "grid recovers after growing");
  test::expect(app.terminal_text().find("hi") != std::string::npos,
               "content survives the clamp round trip");
  app.shutdown();
}

void pty_winsize_follows_window_and_zoom() {
  zordak::App app;
  test::AppSpec spec;
  spec.width = 900;
  spec.height = 600;
  spec.command = {"/bin/sh", "-c", "sleep 0.4; stty size"};
  if (!test::init_app(app, spec, "pty resize app")) return;

  std::string error;
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  app.resize_window(1200, 750);
  test::expect(test::render(app, rgb, width, height, error), "render resized window");
  test::expect(app.grid_cols() == 80 && app.grid_rows() == 25, "app grid follows the resize");
  test::expect(test::pump_until_text(app, "25 80", error),
               "PTY child observes the resized winsize (25 80)");
  app.shutdown();
}

void zoom_changes_cell_metrics_grid_and_title() {
  zordak::App app;
  test::AppSpec spec;
  spec.width = 1200;
  spec.height = 800;
  if (!test::init_app(app, spec, "zoom app")) return;
  std::string error;
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;

  test::expect_eq(app.zoom_px(), 30, "default zoom is 30 px");
  test::expect_eq(app.cell_height(), 30, "default cell height matches the font size");
  test::expect_eq(app.grid_cols(), 80, "default grid is 80 columns");
  test::expect_eq(app.grid_rows(), 26, "default grid is 26 rows");
  test::expect_eq(app.window_title(), "zordak - 30 px", "initial title carries the zoom");
  app.feed("\x1b[2J\x1b[Hrestored text");
  test::expect(test::render(app, rgb, width, height, error), "render before zoom");

  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, true, KMOD_LCTRL);
  test::send_wheel(app, 0, 1, 100, 100);
  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, false, KMOD_LCTRL);
  test::expect_eq(app.zoom_px(), 32, "Ctrl+wheel up steps 30 -> 32 px");
  test::expect_eq(app.window_title(), "zordak - 32 px", "title follows the zoom");
  test::expect(test::render(app, rgb, width, height, error), "render after zoom in");
  test::expect_eq(app.cell_height(), 32, "cell metrics grow with the zoom");
  test::expect_eq(app.grid_cols(), 75, "grid shrinks at the larger cell size");
  test::expect(app.terminal_text().find("restored text") != std::string::npos,
               "terminal content survives the zoom reflow");

  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, true, KMOD_LCTRL);
  test::send_wheel(app, 0, -1, 100, 100);
  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, false, KMOD_LCTRL);
  test::expect_eq(app.zoom_px(), 28, "Ctrl+wheel down steps 32 -> 28 px");

  test::send_key(app, SDL_SCANCODE_0, SDLK_0, KMOD_LCTRL);
  test::expect_eq(app.zoom_px(), 30, "Ctrl+0 resets the zoom");
  test::expect(test::render(app, rgb, width, height, error), "render after zoom reset");
  test::expect_eq(app.cell_height(), 30, "cell metrics return to the default");
  test::expect_eq(app.grid_cols(), 80, "grid returns to the default");
  app.shutdown();
}

void zoom_updates_the_pty_winsize() {
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c", "sleep 0.4; stty size"};
  if (!test::init_app(app, spec, "pty zoom app")) return;

  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, true, KMOD_LCTRL);
  test::send_wheel(app, 0, 1, 100, 100);
  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, false, KMOD_LCTRL);
  std::string error;
  const bool got = test::pump_until_text(app, "18 50", error);
  test::expect(got, "PTY child observes the zoomed winsize (18 50)");
  if (!got) {
    std::fprintf(stderr, "  (%s; text=[%s])\n", error.c_str(), app.terminal_text().c_str());
  }
  test::expect_eq(app.zoom_px(), 32, "zoom applied while a PTY child runs");
  app.shutdown();
}

void scrollback_view_is_preserved_across_reflow() {
  zordak::Terminal terminal(6, 3);
  zordak::RenderState render;
  terminal.vt_write("line0\r\nline1\r\nline2\r\nline3\r\nline4\r\nline5");
  test::expect(row_text(terminal, render, 0).starts_with("line3"), "viewport starts at the bottom");
  terminal.scroll_viewport_delta(-2);
  test::expect(row_text(terminal, render, 0).starts_with("line1"), "scrolled up two rows");
  terminal.resize(8, 3, 8, 16);
  test::expect(row_text(terminal, render, 0).starts_with("line1"),
               "scrollback offset survives widening");
  test::expect(row_text(terminal, render, 2).starts_with("line3"),
               "bottom scrolled line is still in view");

  // The app-level equivalent: zooming while scrolled keeps content on screen.
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "scrollback zoom app")) return;
  std::string error;
  app.feed(test::numbered_lines(50));
  test::expect(test::pump(app, error), "render scrollback content");
  test::send_wheel(app, 0, 1, 100, 100);
  test::expect(test::pump(app, error), "render scrolled view");
  test::expect(test::first_line(app.viewport_text()).starts_with("line"),
               "wheel up moves the viewport into scrollback");
  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, true, KMOD_LCTRL);
  test::send_wheel(app, 0, 1, 100, 100);
  test::send_modifier(app, SDL_SCANCODE_LCTRL, SDLK_LCTRL, false, KMOD_LCTRL);
  test::expect(test::pump(app, error), "render scrolled view after zoom");
  test::expect_eq(app.zoom_px(), 32, "zoom applies while scrolled");
  test::expect(app.viewport_text().find("line") != std::string::npos,
               "scrolled view still shows content after the zoom reflow");
  app.shutdown();
}

void wheel_scrolls_scrollback_three_lines_per_notch() {
  zordak::App app;
  if (!test::init_app(app, test::AppSpec{}, "scrollback wheel app")) return;
  std::string error;
  app.feed(test::numbered_lines(30));
  test::expect(test::pump(app, error), "render scrollback frame");
  test::expect_eq(app.grid_rows(), 20, "grid has 20 rows at 600 px");
  test::expect(test::first_line(app.viewport_text()).starts_with("line10"),
               "viewport starts at the newest content");

  std::vector<std::uint8_t> before;
  int width = 0;
  int height = 0;
  test::expect(app.read_pixels(before, width, height, error), "read pixels before the wheel");
  test::send_wheel(app, 0, 1, 100, 100);
  test::expect(test::pump(app, error), "render after wheel up");
  test::expect(test::first_line(app.viewport_text()).starts_with("line07"),
               "one wheel notch scrolls back three rows");
  std::vector<std::uint8_t> after;
  test::expect(app.read_pixels(after, width, height, error), "read pixels after the wheel");
  test::expect(after != before, "the rendered viewport changes after scrolling");

  test::send_wheel(app, 0, -1, 100, 100);
  test::expect(test::pump(app, error), "render after wheel down");
  test::expect(test::first_line(app.viewport_text()).starts_with("line10"),
               "scrolling down returns to the bottom");
  app.shutdown();
}

}  // namespace

int main() {
  zoom_steps_clamp_at_the_ends();
  window_resize_reflows_and_resizes_the_pty();
  tiny_window_clamps_to_one_cell();
  pty_winsize_follows_window_and_zoom();
  zoom_changes_cell_metrics_grid_and_title();
  zoom_updates_the_pty_winsize();
  scrollback_view_is_preserved_across_reflow();
  wheel_scrolls_scrollback_three_lines_per_notch();
  return test::report("layout");
}
