#include "ghost_gl/specimen.hpp"
#include "ghost_gl/text.hpp"
#include "png_write.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace {

void render_specimen(const ghost_gl::Mesh& mesh, std::vector<std::uint8_t>& rgb) {
  const int width = mesh.width;
  const int height = mesh.height;
  const auto pixel_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  rgb.assign(pixel_count * 3, 0);
  for (std::size_t i = 0; i < pixel_count; ++i) {
    rgb[i * 3 + 0] = 18;
    rgb[i * 3 + 1] = 21;
    rgb[i * 3 + 2] = 28;
  }

  const ghost_gl::Atlas& atlas = mesh.atlas;
  for (std::size_t i = 0; i + 5 < mesh.vertices.size(); i += 6) {
    const ghost_gl::Vertex& top_left = mesh.vertices[i];
    const ghost_gl::Vertex& top_right = mesh.vertices[i + 1];
    const ghost_gl::Vertex& bottom_right = mesh.vertices[i + 2];

    const int x0 = static_cast<int>(std::lround(top_left.x));
    const int y0 = static_cast<int>(std::lround(top_left.y));
    const int x1 = static_cast<int>(std::lround(top_right.x));
    const int y1 = static_cast<int>(std::lround(bottom_right.y));
    const int quad_width = x1 - x0;
    const int quad_height = y1 - y0;
    if (quad_width <= 0 || quad_height <= 0) {
      continue;
    }

    for (int dy = 0; dy < quad_height; ++dy) {
      const int page_y = y0 + dy;
      if (page_y < 0 || page_y >= height) {
        continue;
      }
      for (int dx = 0; dx < quad_width; ++dx) {
        const int page_x = x0 + dx;
        if (page_x < 0 || page_x >= width) {
          continue;
        }
        const auto u = top_left.u + (top_right.u - top_left.u) * (static_cast<float>(dx) + 0.5f) /
                                        static_cast<float>(quad_width);
        const auto v = top_left.v + (bottom_right.v - top_left.v) *
                                        (static_cast<float>(dy) + 0.5f) /
                                        static_cast<float>(quad_height);
        const int sx =
            std::clamp(static_cast<int>(u * static_cast<float>(atlas.width)), 0, atlas.width - 1);
        const int sy =
            std::clamp(static_cast<int>(v * static_cast<float>(atlas.height)), 0, atlas.height - 1);
        const int ink =
            atlas.pixels[static_cast<std::size_t>(sy) * static_cast<std::size_t>(atlas.width) +
                         static_cast<std::size_t>(sx)];
        if (ink == 0) {
          continue;
        }
        const std::size_t index =
            (static_cast<std::size_t>(page_y) * static_cast<std::size_t>(width) +
             static_cast<std::size_t>(page_x)) *
            3;
        const int clear = 255 - ink;
        rgb[index + 0] =
            static_cast<std::uint8_t>((rgb[index + 0] * clear + 242 * ink + 127) / 255);
        rgb[index + 1] =
            static_cast<std::uint8_t>((rgb[index + 1] * clear + 242 * ink + 127) / 255);
        rgb[index + 2] =
            static_cast<std::uint8_t>((rgb[index + 2] * clear + 230 * ink + 127) / 255);
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: %s <font-path> <pixel-size> <output.png>\n",
                 argc > 0 ? argv[0] : "specimen_dump");
    return 1;
  }

  const std::string font_path = argv[1];
  const std::string_view size_text = argv[2];
  int pixel_size = 0;
  const auto [end, ec] =
      std::from_chars(size_text.data(), size_text.data() + size_text.size(), pixel_size);
  if (ec != std::errc{} || end != size_text.data() + size_text.size() || pixel_size < 1) {
    std::fprintf(stderr, "invalid pixel size: %s\n", argv[2]);
    return 1;
  }
  const std::string output_path = argv[3];

  ghost_gl::Mesh mesh;
  std::string error;
  const int margin = pixel_size;
  if (!ghost_gl::build_text(font_path, ghost_gl::kSpecimenText, pixel_size, margin, mesh, error)) {
    std::fprintf(stderr, "specimen build failed: %s\n", error.c_str());
    return 1;
  }

  std::vector<std::uint8_t> rgb;
  render_specimen(mesh, rgb);
  if (!png_test::write_rgb_png(mesh.width, mesh.height, rgb, output_path, error)) {
    std::fprintf(stderr, "PNG write failed: %s\n", error.c_str());
    return 1;
  }

  std::printf("wrote %s (%dx%d)\n", output_path.c_str(), mesh.width, mesh.height);
  return 0;
}
