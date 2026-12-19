#include "ghost_gl/zoom.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

int failures = 0;

void expect_eq(int actual, int expected, const char* what) {
  if (actual != expected) {
    std::cerr << "FAIL " << what << ": expected " << expected << ", got " << actual << "\n";
    ++failures;
  }
}

void expect_near(float actual, float expected, const char* what) {
  if (std::fabs(actual - expected) > 0.01f) {
    std::cerr << "FAIL " << what << ": expected " << expected << ", got " << actual << "\n";
    ++failures;
  }
}

void test_zoom_steps() {
  expect_eq(ghost_gl::kDefaultZoomPx, 40, "default zoom");
  expect_eq(ghost_gl::next_zoom(40), 48, "zoom in from default");
  expect_eq(ghost_gl::previous_zoom(40), 32, "zoom out from default");
  expect_eq(ghost_gl::next_zoom(13), 14, "next from between levels");
  expect_eq(ghost_gl::previous_zoom(13), 12, "previous from between levels");
  expect_eq(ghost_gl::next_zoom(200), 200, "clamp at max");
  expect_eq(ghost_gl::previous_zoom(12), 12, "clamp at min");
}

void test_center_and_clamp_small_content() {
  float pan_x = 0.0f;
  float pan_y = 0.0f;
  ghost_gl::center_pan(pan_x, pan_y, 1200, 800, 960, 520);
  expect_near(pan_x, -120.0f, "center small content x");
  expect_near(pan_y, -140.0f, "center small content y");

  // Small content can pan between its left/top and right/bottom alignment.
  pan_x = -500.0f;
  pan_y = 100.0f;
  ghost_gl::clamp_pan(pan_x, pan_y, 1200, 800, 960, 520);
  expect_near(pan_x, -240.0f, "small content clamps at right edge");
  expect_near(pan_y, 0.0f, "small content clamps at top edge");

  pan_x = -90.0f;
  pan_y = -100.0f;
  ghost_gl::clamp_pan(pan_x, pan_y, 1200, 800, 960, 520);
  expect_near(pan_x, -90.0f, "small content pan inside range x");
  expect_near(pan_y, -100.0f, "small content pan inside range y");
}

void test_clamp_pan_large_content() {
  float pan_x = -50.0f;
  float pan_y = 900.0f;
  ghost_gl::clamp_pan(pan_x, pan_y, 1200, 800, 2000, 1600);
  expect_near(pan_x, 0.0f, "pan clamps to left/top edge");
  expect_near(pan_y, 800.0f, "pan clamps to right/bottom edge");

  pan_x = 400.0f;
  pan_y = 300.0f;
  ghost_gl::clamp_pan(pan_x, pan_y, 1200, 800, 2000, 1600);
  expect_near(pan_x, 400.0f, "pan inside range unchanged x");
  expect_near(pan_y, 300.0f, "pan inside range unchanged y");
}

void test_preserve_center() {
  // Centered small content stays centered when both content and viewport double.
  float pan_x = -120.0f;
  float pan_y = -140.0f;
  ghost_gl::preserve_center(1200, 800, 2400, 1600, 960, 520, 1920, 1040, pan_x, pan_y);
  ghost_gl::clamp_pan(pan_x, pan_y, 2400, 1600, 1920, 1040);
  expect_near(pan_x, -240.0f, "preserved centered pan x");
  expect_near(pan_y, -280.0f, "preserved centered pan y");

  // Same viewport, content doubles: center of content remains center of view.
  pan_x = -120.0f;
  pan_y = -140.0f;
  ghost_gl::preserve_center(1200, 800, 1200, 800, 960, 520, 1920, 1040, pan_x, pan_y);
  ghost_gl::clamp_pan(pan_x, pan_y, 1200, 800, 1920, 1040);
  expect_near(pan_x, 360.0f, "same-window preserved center x");
  expect_near(pan_y, 120.0f, "same-window preserved center y");

  // Mid-content point remains under the viewport center when content grows.
  pan_x = 400.0f;
  pan_y = 400.0f;
  ghost_gl::preserve_center(1200, 800, 1200, 800, 2000, 1600, 4000, 3200, pan_x, pan_y);
  ghost_gl::clamp_pan(pan_x, pan_y, 1200, 800, 4000, 3200);
  expect_near(pan_x, 1400.0f, "preserved bottom-right pan x");
  expect_near(pan_y, 1200.0f, "preserved bottom-right pan y");

  // No previous content: center the new content.
  pan_x = 123.0f;
  pan_y = 456.0f;
  ghost_gl::preserve_center(1200, 800, 1200, 800, 0, 0, 800, 600, pan_x, pan_y);
  expect_near(pan_x, -200.0f, "preserve_center with no old content x");
  expect_near(pan_y, -100.0f, "preserve_center with no old content y");
}

}  // namespace

int main() {
  test_zoom_steps();
  test_center_and_clamp_small_content();
  test_clamp_pan_large_content();
  test_preserve_center();

  if (failures == 0) {
    std::cout << "all zoom tests passed\n";
  }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
