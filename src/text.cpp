#include "ghost_gl/text.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <array>
#include <cstddef>

namespace ghost_gl {
namespace {

constexpr std::size_t kFirstChar = 32;
constexpr std::size_t kLastChar = 126;
constexpr std::size_t kGlyphCount = kLastChar - kFirstChar + 1;
constexpr int kAtlasWidth = 1024;
constexpr int kPad = 2;

struct Glyph {
  int bitmap_left = 0;
  int bitmap_top = 0;
  int width = 0;
  int height = 0;
  int advance = 0;
  int atlas_x = 0;
  int atlas_y = 0;
  std::vector<std::uint8_t> pixels;
};

std::size_t glyph_index(char c) {
  const auto code = static_cast<unsigned char>(c);
  if (code < kFirstChar || code > kLastChar) {
    return static_cast<std::size_t>('?') - kFirstChar;
  }
  return static_cast<std::size_t>(code) - kFirstChar;
}

void push_quad(std::vector<Vertex>& vertices, float x0, float y0, float x1, float y1, float u0,
               float v0, float u1, float v1) {
  vertices.push_back({x0, y0, u0, v0});
  vertices.push_back({x1, y0, u1, v0});
  vertices.push_back({x1, y1, u1, v1});
  vertices.push_back({x0, y0, u0, v0});
  vertices.push_back({x1, y1, u1, v1});
  vertices.push_back({x0, y1, u0, v1});
}

}  // namespace

bool build_text(const std::string& font_path, std::string_view message, int pixel_size, int margin,
                Mesh& mesh, std::string& error) {
  if (pixel_size < 1) {
    pixel_size = 1;
  }
  if (margin < 0) {
    margin = 0;
  }
  mesh = Mesh{};

  FT_Library library = nullptr;
  if (FT_Init_FreeType(&library) != 0) {
    error = "FreeType initialisation failed";
    return false;
  }
  FT_Face face = nullptr;
  if (FT_New_Face(library, font_path.c_str(), 0, &face) != 0) {
    FT_Done_FreeType(library);
    error = "cannot open font: " + font_path;
    return false;
  }
  if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(pixel_size)) != 0) {
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    error = "cannot set font size";
    return false;
  }

  const int ascent = static_cast<int>(face->size->metrics.ascender >> 6);
  const int line_height = static_cast<int>((face->size->metrics.height + 63) >> 6);  // round up

  std::array<Glyph, kGlyphCount> glyphs;
  for (std::size_t i = 0; i < kGlyphCount; ++i) {
    const auto code = static_cast<FT_ULong>(kFirstChar + i);
    if (FT_Load_Char(face, code, FT_LOAD_RENDER) != 0) {
      FT_Done_Face(face);
      FT_Done_FreeType(library);
      error = "failed to rasterise a glyph";
      return false;
    }
    const FT_GlyphSlot slot = face->glyph;
    Glyph& glyph = glyphs[i];
    glyph.bitmap_left = slot->bitmap_left;
    glyph.bitmap_top = slot->bitmap_top;
    glyph.width = static_cast<int>(slot->bitmap.width);
    glyph.height = static_cast<int>(slot->bitmap.rows);
    glyph.advance = static_cast<int>((slot->advance.x + 32) >> 6);
    glyph.pixels.assign(
        static_cast<std::size_t>(glyph.width) * static_cast<std::size_t>(glyph.height), 0);
    const int pitch = slot->bitmap.pitch >= 0 ? slot->bitmap.pitch : -slot->bitmap.pitch;
    for (int row = 0; row < glyph.height; ++row) {
      const auto row_offset = static_cast<std::ptrdiff_t>(row) * static_cast<std::ptrdiff_t>(pitch);
      const unsigned char* src = slot->bitmap.buffer + row_offset;
      for (int col = 0; col < glyph.width; ++col) {
        glyph.pixels[static_cast<std::size_t>(row) * static_cast<std::size_t>(glyph.width) +
                     static_cast<std::size_t>(col)] = src[col];
      }
    }
  }

  // Shelf-pack the glyph bitmaps into one atlas row by row.
  int cursor_x = kPad;
  int cursor_y = kPad;
  int row_height = 0;
  for (Glyph& glyph : glyphs) {
    if (glyph.width <= 0 || glyph.height <= 0) {
      continue;
    }
    if (cursor_x + glyph.width + kPad > kAtlasWidth) {
      cursor_x = kPad;
      cursor_y += row_height + kPad;
      row_height = 0;
    }
    glyph.atlas_x = cursor_x;
    glyph.atlas_y = cursor_y;
    cursor_x += glyph.width + kPad;
    row_height = std::max(row_height, glyph.height);
  }
  const int atlas_height = cursor_y + row_height + kPad;

  mesh.atlas.width = kAtlasWidth;
  mesh.atlas.height = atlas_height;
  mesh.atlas.pixels.assign(
      static_cast<std::size_t>(kAtlasWidth) * static_cast<std::size_t>(atlas_height), 0);
  for (const Glyph& glyph : glyphs) {
    if (glyph.width <= 0 || glyph.height <= 0) {
      continue;
    }
    for (int row = 0; row < glyph.height; ++row) {
      const auto dst =
          static_cast<std::size_t>(glyph.atlas_y + row) * static_cast<std::size_t>(kAtlasWidth) +
          static_cast<std::size_t>(glyph.atlas_x);
      const auto src = static_cast<std::size_t>(row) * static_cast<std::size_t>(glyph.width);
      const auto src_end = src + static_cast<std::size_t>(glyph.width);
      std::copy(glyph.pixels.begin() + static_cast<std::ptrdiff_t>(src),
                glyph.pixels.begin() + static_cast<std::ptrdiff_t>(src_end),
                mesh.atlas.pixels.begin() + static_cast<std::ptrdiff_t>(dst));
    }
  }

  // Measure the message in pixels using the font's own advances.
  int max_line_width = 0;
  int line_count = 0;
  for (std::size_t start = 0; start <= message.size();) {
    const std::size_t nl = message.find('\n', start);
    const std::size_t end = nl == std::string_view::npos ? message.size() : nl;
    int line_width = 0;
    for (std::size_t i = start; i < end; ++i) {
      line_width += glyphs[glyph_index(message[i])].advance;
    }
    max_line_width = std::max(max_line_width, line_width);
    ++line_count;
    if (nl == std::string_view::npos) {
      break;
    }
    start = nl + 1;
  }

  mesh.width = max_line_width + 2 * margin;
  mesh.height = line_count * line_height + 2 * margin;

  int line = 0;
  for (std::size_t start = 0; start <= message.size();) {
    const std::size_t nl = message.find('\n', start);
    const std::size_t end = nl == std::string_view::npos ? message.size() : nl;
    int pen_x = margin;
    const int baseline = margin + ascent + line * line_height;

    for (std::size_t i = start; i < end; ++i) {
      const Glyph& glyph = glyphs[glyph_index(message[i])];
      if (glyph.width > 0 && glyph.height > 0) {
        const auto x0 = static_cast<float>(pen_x + glyph.bitmap_left);
        const auto y0 = static_cast<float>(baseline - glyph.bitmap_top);
        const auto x1 = x0 + static_cast<float>(glyph.width);
        const auto y1 = y0 + static_cast<float>(glyph.height);
        const auto u0 = static_cast<float>(glyph.atlas_x) / static_cast<float>(kAtlasWidth);
        const auto v0 = static_cast<float>(glyph.atlas_y) / static_cast<float>(atlas_height);
        const auto u1 =
            static_cast<float>(glyph.atlas_x + glyph.width) / static_cast<float>(kAtlasWidth);
        const auto v1 =
            static_cast<float>(glyph.atlas_y + glyph.height) / static_cast<float>(atlas_height);
        push_quad(mesh.vertices, x0, y0, x1, y1, u0, v0, u1, v1);
      }
      pen_x += glyph.advance;
    }

    if (nl == std::string_view::npos) {
      break;
    }
    ++line;
    start = nl + 1;
  }

  FT_Done_Face(face);
  FT_Done_FreeType(library);
  return true;
}

}  // namespace ghost_gl
