#include "app.hpp"

#include <SDL.h>

#include <algorithm>
#include <charconv>
#include <cmath>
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

void expect_near(float actual, float expected, float tolerance, const char* what) {
  if (std::fabs(actual - expected) > tolerance) {
    std::fprintf(stderr, "FAIL %s: expected %.1f +/- %.1f, got %.1f\n", what, expected, tolerance,
                 actual);
    ++failures;
  }
}

struct InkBox {
  int min_x = 0;
  int min_y = 0;
  int max_x = -1;
  int max_y = -1;
  int count = 0;

  [[nodiscard]] bool empty() const { return count == 0; }
  [[nodiscard]] int width() const { return max_x - min_x + 1; }
  [[nodiscard]] int height() const { return max_y - min_y + 1; }
  [[nodiscard]] float center_x() const {
    return (static_cast<float>(min_x) + static_cast<float>(max_x)) / 2.0f;
  }
  [[nodiscard]] float center_y() const {
    return (static_cast<float>(min_y) + static_cast<float>(max_y)) / 2.0f;
  }
};

InkBox analyze_ink(const std::vector<std::uint8_t>& rgb, int width, int height) {
  InkBox box;
  if (width <= 0 || height <= 0 || rgb.size() < 3) {
    return box;
  }
  const int bg_r = rgb[0];
  const int bg_g = rgb[1];
  const int bg_b = rgb[2];
  box.min_x = width;
  box.min_y = height;
  box.max_x = -1;
  box.max_y = -1;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const std::size_t index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                 static_cast<std::size_t>(x)) *
                                3;
      const int diff = std::abs(static_cast<int>(rgb[index]) - bg_r) +
                       std::abs(static_cast<int>(rgb[index + 1]) - bg_g) +
                       std::abs(static_cast<int>(rgb[index + 2]) - bg_b);
      if (diff > 30) {
        box.min_x = std::min(box.min_x, x);
        box.min_y = std::min(box.min_y, y);
        box.max_x = std::max(box.max_x, x);
        box.max_y = std::max(box.max_y, y);
        ++box.count;
      }
    }
  }
  return box;
}

bool push_event(SDL_Event event) { return SDL_PushEvent(&event) == 1; }

void push_key(SDL_Keycode sym, SDL_Scancode scancode, Uint16 mod, bool down) {
  SDL_Event event{};
  event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
  event.key.keysym.sym = sym;
  event.key.keysym.scancode = scancode;
  event.key.keysym.mod = mod;
  event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
  event.key.repeat = 0;
  expect(push_event(event), "push key event");
}

void push_wheel(int x, int y) {
  SDL_Event event{};
  event.type = SDL_MOUSEWHEEL;
  event.wheel.x = x;
  event.wheel.y = y;
  event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
  expect(push_event(event), "push wheel event");
}

void push_ctrl_wheel(int y) {
  push_key(SDLK_LCTRL, SDL_SCANCODE_LCTRL, KMOD_LCTRL, true);
  push_wheel(0, y);
  push_key(SDLK_LCTRL, SDL_SCANCODE_LCTRL, KMOD_LCTRL, false);
}

void push_ctrl_zero() {
  push_key(SDLK_LCTRL, SDL_SCANCODE_LCTRL, KMOD_LCTRL, true);
  push_key(SDLK_0, SDL_SCANCODE_0, KMOD_LCTRL, true);
  push_key(SDLK_0, SDL_SCANCODE_0, KMOD_LCTRL, false);
  push_key(SDLK_LCTRL, SDL_SCANCODE_LCTRL, KMOD_LCTRL, false);
}

bool render_frame(ghost_gl::App& app, bool watch, const char* label, std::vector<std::uint8_t>& rgb,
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
    std::fprintf(stderr, "[watch] %-36s zoom=%d px  pan=(%.1f, %.1f)  content=%dx%d\n", label,
                 app.zoom_px(), app.pan_x(), app.pan_y(), app.content_width(),
                 app.content_height());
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
                   argc > 0 ? argv[0] : "ghost_gl_event_tests");
      return 1;
    }
  }

  ghost_gl::App app;
  ghost_gl::AppOptions options;
  options.window_width = 1200;
  options.window_height = 800;
  options.log_events = false;

  std::string error;
  if (!app.init(options, error)) {
    std::fprintf(stderr, "app init failed: %s\n", error.c_str());
    return 1;
  }

  std::vector<std::uint8_t> initial_rgb;
  int initial_width = 0;
  int initial_height = 0;
  if (!render_frame(app, watch, "initial 40 px centered", initial_rgb, initial_width,
                    initial_height, error)) {
    std::fprintf(stderr, "initial render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox initial_box = analyze_ink(initial_rgb, initial_width, initial_height);
  expect(app.zoom_px() == 40, "initial zoom is 40 px");
  expect(initial_width == 1200 && initial_height == 800, "initial drawable size is 1200x800");
  expect(!initial_box.empty(), "initial frame contains ink");
  expect(initial_box.width() > 500, "initial text is wide");
  expect(initial_box.height() > 200, "initial text is tall");
  expect_near(initial_box.center_x(), static_cast<float>(initial_width) / 2.0f, 20.0f,
              "initial ink horizontally centered");
  expect_near(initial_box.center_y(), static_cast<float>(initial_height) / 2.0f, 20.0f,
              "initial ink vertically centered");

  // Ctrl + wheel up: 40 -> 48 px, larger text, still fully visible.
  push_ctrl_wheel(1);
  std::vector<std::uint8_t> zoomed_rgb;
  int zoomed_width = 0;
  int zoomed_height = 0;
  if (!render_frame(app, watch, "Ctrl+wheel up -> 48 px", zoomed_rgb, zoomed_width, zoomed_height,
                    error)) {
    std::fprintf(stderr, "zoom render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox zoomed_box = analyze_ink(zoomed_rgb, zoomed_width, zoomed_height);
  expect(app.zoom_px() == 48, "Ctrl+wheel up sets zoom to 48 px");
  expect(zoomed_box.width() > initial_box.width() + 30, "zoomed text is wider");
  expect(zoomed_box.height() > initial_box.height() + 15, "zoomed text is taller");

  // Plain wheel down: content moves up by one pan step (80 px).
  push_wheel(0, -1);
  std::vector<std::uint8_t> panned_rgb;
  int panned_width = 0;
  int panned_height = 0;
  if (!render_frame(app, watch, "plain wheel down -> pan up 80 px", panned_rgb, panned_width,
                    panned_height, error)) {
    std::fprintf(stderr, "pan render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox panned_box = analyze_ink(panned_rgb, panned_width, panned_height);
  expect(!panned_box.empty(), "panned frame contains ink");
  expect_near(panned_box.center_y() - zoomed_box.center_y(), -80.0f, 3.0f,
              "plain wheel down moves content up by 80 px");

  // More wheel downs clamp at the top edge; extra events no longer move it.
  for (int i = 0; i < 10; ++i) {
    push_wheel(0, -1);
  }
  std::vector<std::uint8_t> clamped_rgb;
  int clamped_width = 0;
  int clamped_height = 0;
  if (!render_frame(app, watch, "wheel down many -> pan clamps", clamped_rgb, clamped_width,
                    clamped_height, error)) {
    std::fprintf(stderr, "clamp render failed: %s\n", error.c_str());
    return 1;
  }
  expect_near(app.pan_y(), 0.0f, 0.01f, "vertical pan clamps at 0");
  const InkBox clamped_box = analyze_ink(clamped_rgb, clamped_width, clamped_height);
  push_wheel(0, -1);
  std::vector<std::uint8_t> extra_rgb;
  int extra_width = 0;
  int extra_height = 0;
  if (!render_frame(app, watch, "extra wheel down -> unchanged", extra_rgb, extra_width,
                    extra_height, error)) {
    std::fprintf(stderr, "extra pan render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox extra_box = analyze_ink(extra_rgb, extra_width, extra_height);
  expect(clamped_box.min_x == extra_box.min_x && clamped_box.min_y == extra_box.min_y &&
             clamped_box.max_x == extra_box.max_x && clamped_box.max_y == extra_box.max_y,
         "clamped pan frame does not move further");

  // Ctrl+0: back to 40 px, centered, matching the initial frame.
  push_ctrl_zero();
  std::vector<std::uint8_t> reset_rgb;
  int reset_width = 0;
  int reset_height = 0;
  if (!render_frame(app, watch, "Ctrl+0 reset -> 40 px centered", reset_rgb, reset_width,
                    reset_height, error)) {
    std::fprintf(stderr, "reset render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox reset_box = analyze_ink(reset_rgb, reset_width, reset_height);
  expect(app.zoom_px() == 40, "Ctrl+0 resets zoom to 40 px");
  expect(reset_rgb == initial_rgb, "Ctrl+0 restores the initial pixels");
  expect(reset_box.min_x == initial_box.min_x && reset_box.min_y == initial_box.min_y &&
             reset_box.max_x == initial_box.max_x && reset_box.max_y == initial_box.max_y,
         "Ctrl+0 restores the initial ink box");

  // Arrow keys pan horizontally and clamp to the content edge.
  push_key(SDLK_RIGHT, SDL_SCANCODE_RIGHT, 0, true);
  push_key(SDLK_RIGHT, SDL_SCANCODE_RIGHT, 0, false);
  std::vector<std::uint8_t> arrow_rgb;
  int arrow_width = 0;
  int arrow_height = 0;
  if (!render_frame(app, watch, "Right arrow -> pan left 80 px", arrow_rgb, arrow_width,
                    arrow_height, error)) {
    std::fprintf(stderr, "arrow render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox arrow_box = analyze_ink(arrow_rgb, arrow_width, arrow_height);
  expect_near(arrow_box.center_x() - initial_box.center_x(), -80.0f, 3.0f,
              "Right arrow moves content left by 80 px");

  for (int i = 0; i < 5; ++i) {
    push_key(SDLK_LEFT, SDL_SCANCODE_LEFT, 0, true);
    push_key(SDLK_LEFT, SDL_SCANCODE_LEFT, 0, false);
  }
  std::vector<std::uint8_t> left_rgb;
  int left_width = 0;
  int left_height = 0;
  if (!render_frame(app, watch, "Left arrows -> horizontal clamp", left_rgb, left_width,
                    left_height, error)) {
    std::fprintf(stderr, "left arrow render failed: %s\n", error.c_str());
    return 1;
  }
  expect_near(app.pan_x(), -240.0f, 0.01f, "horizontal pan clamps at content edge");

  // Shift + wheel pans horizontally.
  push_key(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, KMOD_LSHIFT, true);
  push_wheel(0, -1);
  push_key(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, KMOD_LSHIFT, false);
  std::vector<std::uint8_t> shift_rgb;
  int shift_width = 0;
  int shift_height = 0;
  if (!render_frame(app, watch, "Shift+wheel -> horizontal pan", shift_rgb, shift_width,
                    shift_height, error)) {
    std::fprintf(stderr, "shift wheel render failed: %s\n", error.c_str());
    return 1;
  }
  expect_near(app.pan_x(), -160.0f, 0.01f, "Shift+wheel pans horizontally by 80 px");

  // Ctrl+0 again, then Ctrl + wheel down: 40 -> 32 px, smaller text.
  push_ctrl_zero();
  if (!render_frame(app, watch, "Ctrl+0 reset again", shift_rgb, shift_width, shift_height,
                    error)) {
    std::fprintf(stderr, "reset render failed: %s\n", error.c_str());
    return 1;
  }
  push_ctrl_wheel(-1);
  std::vector<std::uint8_t> zoom_out_rgb;
  int zoom_out_width = 0;
  int zoom_out_height = 0;
  if (!render_frame(app, watch, "Ctrl+wheel down -> 32 px", zoom_out_rgb, zoom_out_width,
                    zoom_out_height, error)) {
    std::fprintf(stderr, "zoom out render failed: %s\n", error.c_str());
    return 1;
  }
  const InkBox zoom_out_box = analyze_ink(zoom_out_rgb, zoom_out_width, zoom_out_height);
  expect(app.zoom_px() == 32, "Ctrl+wheel down sets zoom to 32 px");
  expect(zoom_out_box.width() < initial_box.width() - 30, "zoomed-out text is narrower");
  expect(zoom_out_box.height() < initial_box.height() - 15, "zoomed-out text is shorter");

  app.shutdown();

  if (failures == 0) {
    std::printf("all synthetic window event tests passed\n");
  }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
