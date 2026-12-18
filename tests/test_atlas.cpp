#include "ghost_gl/text.hpp"
#include "png_write.hpp"

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool write_atlas_png(const ghost_gl::Atlas& atlas, const std::string& path, std::string& error) {
  if (atlas.width <= 0 || atlas.height <= 0 ||
      atlas.pixels.size() !=
          static_cast<std::size_t>(atlas.width) * static_cast<std::size_t>(atlas.height)) {
    error = "atlas dimensions do not match its pixel buffer";
    return false;
  }

  std::vector<std::uint8_t> rgb(atlas.pixels.size() * 3, 0);
  for (std::size_t i = 0; i < atlas.pixels.size(); ++i) {
    const int ink = atlas.pixels[i];
    const int clear = 255 - ink;
    // Blend light glyph coverage over a dark background, matching the window.
    rgb[i * 3 + 0] = static_cast<std::uint8_t>((18 * clear + 242 * ink + 127) / 255);
    rgb[i * 3 + 1] = static_cast<std::uint8_t>((21 * clear + 242 * ink + 127) / 255);
    rgb[i * 3 + 2] = static_cast<std::uint8_t>((28 * clear + 230 * ink + 127) / 255);
  }

  return png_test::write_rgb_png(atlas.width, atlas.height, rgb, path, error);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: %s <font-path> <pixel-size> <output.png>\n",
                 argc > 0 ? argv[0] : "atlas_dump");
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
  if (!ghost_gl::build_text(font_path, "A", pixel_size, 0, mesh, error)) {
    std::fprintf(stderr, "atlas build failed: %s\n", error.c_str());
    return 1;
  }

  if (!write_atlas_png(mesh.atlas, output_path, error)) {
    std::fprintf(stderr, "PNG write failed: %s\n", error.c_str());
    return 1;
  }

  std::printf("wrote %s (%dx%d)\n", output_path.c_str(), mesh.atlas.width, mesh.atlas.height);
  return 0;
}
