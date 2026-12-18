#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ghost_gl {

/// A vertex in window pixels (origin top-left, y down) plus a texture coordinate.
struct Vertex {
  float x;
  float y;
  float u;
  float v;
};

/// Single-channel glyph coverage atlas, row-major from the top.
struct Atlas {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> pixels;
};

struct Mesh {
  /// Two triangles (six vertices) per visible glyph.
  std::vector<Vertex> vertices;
  Atlas atlas;
  /// Full canvas size in pixels, including the margin on every side.
  int width = 0;
  int height = 0;
};

/// Loads a TrueType/OpenType font with FreeType, bakes printable ASCII
/// (0x20-0x7E) into an alpha atlas, and lays out message as textured quads.
/// Returns false and sets error on failure.
[[nodiscard]] bool build_text(const std::string& font_path, std::string_view message,
                              int pixel_size, int margin, Mesh& mesh, std::string& error);

}  // namespace ghost_gl
