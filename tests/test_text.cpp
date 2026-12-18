#include "ghost_gl/text.hpp"

#include <cstdlib>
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

void expect_eq(std::size_t actual, std::size_t expected, const char* what) {
  if (actual != expected) {
    std::cerr << "FAIL " << what << ": expected " << expected << ", got " << actual << "\n";
    ++failures;
  }
}

}  // namespace

int main() {
  ghost_gl::Mesh mesh;
  std::string error;
  const bool ok = ghost_gl::build_text(GHOST_GL_TEST_FONT, "Hello,\nworld!", 120, 80, mesh, error);
  expect(ok, "build_text succeeds");
  expect(error.empty(), "no error message");

  // "Hello," and "world!" each have six non-space glyphs: 12 quads = 72 vertices.
  expect_eq(mesh.vertices.size(), static_cast<std::size_t>(72), "vertex count");
  expect(mesh.atlas.width > 0, "atlas width");
  expect(mesh.atlas.height > 0, "atlas height");
  expect_eq(static_cast<int>(mesh.atlas.pixels.size()), mesh.atlas.width * mesh.atlas.height,
            "atlas pixel count");
  bool has_ink = false;
  for (const std::uint8_t pixel : mesh.atlas.pixels) {
    if (pixel != 0) {
      has_ink = true;
      break;
    }
  }
  expect(has_ink, "atlas contains rasterised glyphs");
  expect(mesh.width > 160, "canvas wider than margins");
  expect(mesh.height > 160, "canvas taller than margins");

  bool uv_and_bounds_ok = true;
  for (const ghost_gl::Vertex& vertex : mesh.vertices) {
    if (vertex.x < 0.0f || vertex.y < 0.0f || vertex.x > static_cast<float>(mesh.width) ||
        vertex.y > static_cast<float>(mesh.height) || vertex.u < 0.0f || vertex.u > 1.0f ||
        vertex.v < 0.0f || vertex.v > 1.0f) {
      uv_and_bounds_ok = false;
    }
  }
  expect(uv_and_bounds_ok, "vertices in canvas and UVs in [0,1]");

  // A larger pixel size produces a larger mesh.
  ghost_gl::Mesh large;
  std::string large_error;
  expect(ghost_gl::build_text(GHOST_GL_TEST_FONT, "Hello,\nworld!", 180, 80, large, large_error),
         "large build succeeds");
  expect(large.width > mesh.width, "larger size widens mesh");
  expect(large.height > mesh.height, "larger size heightens mesh");

  // A missing font file fails cleanly.
  ghost_gl::Mesh missing;
  std::string missing_error;
  expect(
      !ghost_gl::build_text("/definitely/missing/font.ttf", "Hi", 40, 10, missing, missing_error),
      "missing font fails");
  expect(!missing_error.empty(), "missing font sets error");

  if (failures == 0) {
    std::cout << "all tests passed\n";
  }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
