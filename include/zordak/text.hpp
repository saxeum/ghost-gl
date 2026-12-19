#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace zordak {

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

inline constexpr int kFirstAscii = 32;
inline constexpr int kLastAscii = 126;
inline constexpr std::size_t kAsciiGlyphCount =
    static_cast<std::size_t>(kLastAscii - kFirstAscii + 1);

/// Placement and atlas coordinates of one printable ASCII glyph.
struct Glyph {
  int bitmap_left = 0;
  int bitmap_top = 0;
  int width = 0;
  int height = 0;
  int advance = 0;
  int atlas_x = 0;
  int atlas_y = 0;
};

/// A baked ASCII font atlas plus monospace cell metrics.
struct FontAtlas {
  Atlas atlas;
  int pixel_size = 0;
  int ascent = 0;
  int line_height = 0;
  /// Monospace cell advance in pixels (maximum printable glyph advance).
  int cell_width = 0;
  std::array<Glyph, kAsciiGlyphCount> glyphs{};
};

/// Loads a TrueType/OpenType font with FreeType and bakes printable ASCII
/// (0x20-0x7E) into an alpha atlas, exposing per-glyph metrics and the
/// monospace cell size.
[[nodiscard]] bool build_font_atlas(const std::string& font_path, int pixel_size, FontAtlas& font,
                                    std::string& error);

/// Loads a TrueType/OpenType font with FreeType, bakes printable ASCII
/// (0x20-0x7E) into an alpha atlas, and lays out message as textured quads.
/// Returns false and sets error on failure.
[[nodiscard]] bool build_text(const std::string& font_path, std::string_view message,
                              int pixel_size, int margin, Mesh& mesh, std::string& error);

}  // namespace zordak
