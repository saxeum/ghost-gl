#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace zordak {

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

/// Placement and atlas coordinates of one rasterised grapheme cluster.
struct Glyph {
  int bitmap_left = 0;
  int bitmap_top = 0;
  int width = 0;
  int height = 0;
  int advance = 0;
  int atlas_x = 0;
  int atlas_y = 0;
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

  /// Opens a font face chain (regular required; bold/italic/bold-italic optional,
  /// falling back to the next available face) and allocates a square atlas.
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

  /// The FreeType loading flags the cache rasterises glyphs with, including the
  /// hinting target policy. Exposed so a test can assert the pipeline uses the
  /// intended mode without duplicating the constant.
  [[nodiscard]] static long load_flags();

  /// The TrueType interpreter version this cache is actually using (the default
  /// if the build rejected the aggressive one). Interpreter version is the lever
  /// for small-size sharpness; see src/text.cpp.
  [[nodiscard]] long interpreter_version() const;

  /// The interpreter version the policy selects for a pixel size, so a test can
  /// assert the size threshold without duplicating it.
  [[nodiscard]] static long interpreter_version_for_size(int pixel_size);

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

}  // namespace zordak
