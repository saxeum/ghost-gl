#pragma once

#include <png.h>

#include <cstdint>
#include <string>
#include <vector>

namespace png_test {

inline bool write_rgb_png(int width, int height, const std::vector<std::uint8_t>& rgb,
                          const std::string& path, std::string& error) {
  if (width <= 0 || height <= 0 ||
      rgb.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3) {
    error = "invalid RGB image buffer";
    return false;
  }

  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = static_cast<png_uint_32>(width);
  image.height = static_cast<png_uint_32>(height);
  image.format = PNG_FORMAT_RGB;

  if (png_image_write_to_file(&image, path.c_str(), 0, rgb.data(), 0, nullptr) == 0) {
    error =
        image.message[0] != '\0' ? std::string(image.message) : "png_image_write_to_file failed";
    return false;
  }
  return true;
}

}  // namespace png_test
