#include "ghost_gl/text.hpp"

#include <png.h>

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace {

std::uint8_t blend_channel(int clear, int ink, int channel_clear, int channel_ink) {
  return static_cast<std::uint8_t>((channel_clear * clear + channel_ink * ink + 127) / 255);
}

bool read_and_verify(const std::string& image_path, const ghost_gl::Atlas& atlas,
                     std::string& error) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  if (png_image_begin_read_from_file(&image, image_path.c_str()) == 0) {
    error = image.message[0] != '\0' ? std::string(image.message)
                                     : "png_image_begin_read_from_file failed";
    return false;
  }
  image.format = PNG_FORMAT_RGB;

  std::vector<std::uint8_t> rgb(static_cast<std::size_t>(PNG_IMAGE_SIZE(image)));
  if (png_image_finish_read(&image, nullptr, rgb.data(), 0, nullptr) == 0) {
    error = image.message[0] != '\0' ? std::string(image.message) : "png_image_finish_read failed";
    png_image_free(&image);
    return false;
  }
  const int width = static_cast<int>(image.width);
  const int height = static_cast<int>(image.height);
  png_image_free(&image);

  if (width != atlas.width || height != atlas.height) {
    error = "PNG size " + std::to_string(width) + "x" + std::to_string(height) +
            " does not match atlas " + std::to_string(atlas.width) + "x" +
            std::to_string(atlas.height);
    return false;
  }
  if (atlas.pixels.size() * 3 != rgb.size()) {
    error = "PNG pixel buffer size does not match atlas";
    return false;
  }
  if (rgb.size() >= 3 && (rgb[0] != 18 || rgb[1] != 21 || rgb[2] != 28)) {
    error = "top-left padding pixel is not the expected background colour";
    return false;
  }

  std::size_t ink_pixels = 0;
  for (std::size_t i = 0; i < atlas.pixels.size(); ++i) {
    const int ink = atlas.pixels[i];
    if (ink != 0) {
      ++ink_pixels;
    }
    const int clear = 255 - ink;
    const std::uint8_t expected_r = blend_channel(clear, ink, 18, 242);
    const std::uint8_t expected_g = blend_channel(clear, ink, 21, 242);
    const std::uint8_t expected_b = blend_channel(clear, ink, 28, 230);
    if (rgb[i * 3 + 0] != expected_r || rgb[i * 3 + 1] != expected_g ||
        rgb[i * 3 + 2] != expected_b) {
      error = "pixel " + std::to_string(i) + " does not match the atlas coverage";
      return false;
    }
  }
  if (ink_pixels == 0) {
    error = "atlas image contains no ink";
    return false;
  }
  std::printf("verified %s: %dx%d, %zu ink pixels, all %zu pixels match\n", image_path.c_str(),
              width, height, ink_pixels, atlas.pixels.size());
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: %s <font-path> <pixel-size> <image.png>\n",
                 argc > 0 ? argv[0] : "atlas_verify");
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
  const std::string image_path = argv[3];

  ghost_gl::Mesh mesh;
  std::string error;
  if (!ghost_gl::build_text(font_path, "A", pixel_size, 0, mesh, error)) {
    std::fprintf(stderr, "atlas build failed: %s\n", error.c_str());
    return 1;
  }

  if (!read_and_verify(image_path, mesh.atlas, error)) {
    std::fprintf(stderr, "atlas verification failed: %s\n", error.c_str());
    return 1;
  }
  return 0;
}
