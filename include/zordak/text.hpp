#pragma once

#include <array>
#include <cstdint>
#include <memory>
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
    static_cast<std::size_t>(kLastAscii - kFirstAscii) + 1U;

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

/// Terminal text styles backed by separate font faces.
enum class FontStyle : std::uint8_t { Regular = 0, Bold = 1, Italic = 2, BoldItalic = 3 };

/// Font asset paths for each style; bold/italic/bold-italic may be empty or
/// missing on disk and fall back to the next available face.
struct FontFacePaths {
  std::string regular;
  std::string bold;
  std::string italic;
  std::string bold_italic;
};

/// On-demand glyph atlas cache keyed by UTF-8 grapheme cluster. Rasterises
/// with FreeType at one pixel size, packs into a bounded single-channel atlas,
/// and evicts least-recently-used entries from earlier frames when full.
class GlyphCache {
 public:
  GlyphCache();
  ~GlyphCache();

  GlyphCache(GlyphCache&&) noexcept;
  GlyphCache& operator=(GlyphCache&&) noexcept;
  GlyphCache(const GlyphCache&) = delete;
  GlyphCache& operator=(const GlyphCache&) = delete;

  /// Opens the font and initialises a square atlas (`atlas_size` x `atlas_size`).
  /// Only the regular face is loaded; other styles fall back to it.
  [[nodiscard]] bool init(const std::string& font_path, int pixel_size, int atlas_size,
                          std::string& error);

  /// Opens a font face chain (regular required; bold/italic/bold-italic optional,
  /// falling back to the next available face).
  [[nodiscard]] bool init(const FontFacePaths& faces, int pixel_size, int atlas_size,
                          std::string& error);

  /// Resolves the face actually used for a requested style (e.g. BoldItalic may
  /// fall back to Bold or Regular when an asset is missing).
  [[nodiscard]] FontStyle resolved_style(FontStyle requested) const;

  /// Marks the start of a frame; glyphs looked up before the next begin_frame
  /// are pinned (not evicted/repacked) during this frame.
  void begin_frame();

  /// Returns the cached glyph for a UTF-8 grapheme cluster in the given face,
  /// rasterising it on demand (and evicting old entries if the atlas is full).
  [[nodiscard]] const Glyph& glyph(std::string_view graphemes,
                                   FontStyle style = FontStyle::Regular);

  /// Looks up a glyph without rasterising; returns nullptr when not cached.
  [[nodiscard]] const Glyph* find(std::string_view graphemes,
                                  FontStyle style = FontStyle::Regular) const;

  [[nodiscard]] int pixel_size() const;
  [[nodiscard]] int ascent() const;
  [[nodiscard]] int line_height() const;
  [[nodiscard]] int cell_width() const;

  [[nodiscard]] int atlas_width() const;
  [[nodiscard]] int atlas_height() const;
  [[nodiscard]] const std::vector<std::uint8_t>& atlas_pixels() const;
  [[nodiscard]] bool atlas_dirty() const;
  void clear_atlas_dirty();

  [[nodiscard]] std::size_t glyph_count() const;
  [[nodiscard]] std::size_t rasterize_count() const;
  [[nodiscard]] std::size_t eviction_count() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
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
