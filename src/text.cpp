#include "zordak/text.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace zordak {
namespace {

// Printable ASCII range used to measure the monospace cell advance.
constexpr unsigned long kFirstAscii = 32;
constexpr unsigned long kLastAscii = 126;

// FreeType loading policy (issue #52). Glyphs are rasterised with an explicit
// hinting target so the pipeline does not silently depend on FT_LOAD_TARGET_NORMAL
// being what "no target" happens to mean.
//
// TARGET_NORMAL — grayscale antialiasing with the face's native hinter, falling
// back to FreeType's auto-hinter only when the face has none — is what the
// pipeline has always produced, and it wins the measured comparison
// (`make metrics`, "FreeType loading modes"). Over printable ASCII at 30 px:
//
//   mode              ink   mean/ink   soft%
//   TARGET_NORMAL    9800      166.3   38.0   <- chosen
//   TARGET_LIGHT     9671      165.0   38.2
//   NO_HINTING      10001      159.1   43.3
//   TARGET_MONO      6770      255.0    0.0
//   FORCE_AUTOHINT   8764      182.2   32.3
//
// "soft%" is the share of ink pixels at partial coverage, so lower is crisper.
//   - Hinting sharpens: NO_HINTING is softer at every size up to ~40 px (the
//     sizes the app offers, 12-100 px) because unhinted stems land off the pixel
//     grid.
//   - LIGHT is never clearly crisper and at some sizes changes glyph heights
//     (15x26 vs 15x27 at 30 px), which on a monospace grid is a rhythm risk.
//     There is no size at which it beats NORMAL enough to justify a size switch,
//     so the size-dependent policy the issue floated has no present user.
//   - MONO thresholds to 1-bit edges: 0% soft sounds crispest but it discards
//     antialiasing entirely (mean coverage pinned to 255) and drops 30% of the
//     ink pixels, so strokes thin and break up. Rejected.
//   - FORCE_AUTOHINT is not a fallback but the opposite of one: FreeType already
//     prefers a face's native hinter and uses the auto-hinter only when there is
//     none, so forcing it overrides a better hint set, and its soft% swings
//     either side of NORMAL by size. Left off.
// The auto-hinter fallback for faces that ship no native hints is therefore left
// to FreeType, which is what TARGET_NORMAL already does.
constexpr FT_Int32 kLoadFlags = FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL;

}  // namespace

struct GlyphCache::Impl {
  struct Entry {
    Glyph glyph;
    std::uint64_t last_used = 0;
    std::uint64_t frame = 0;
  };

  FT_Library library = nullptr;
  std::array<FT_Face, 4> faces{};
  std::array<bool, 4> face_loaded{};
  std::array<FontStyle, 4> resolved{};
  int pixel_size = 0;
  int ascent = 0;
  int line_height = 0;
  int cell_width = 0;
  int atlas_size = 0;
  int cursor_x = 0;
  int cursor_y = 0;
  int row_height = 0;
  std::vector<std::uint8_t> pixels;
  std::unordered_map<std::string, Entry> entries;
  std::uint64_t frame_counter = 0;
  std::uint64_t use_counter = 0;
  std::size_t rasterize_count = 0;
  std::size_t eviction_count = 0;
  bool dirty = true;

  ~Impl() {
    for (FT_Face face : faces) {
      if (face != nullptr) FT_Done_Face(face);
    }
    if (library != nullptr) FT_Done_FreeType(library);
  }

  static constexpr int kPad = 2;
  static constexpr std::size_t kMaxEntries = 4096;
  static constexpr FT_Int32 load_flags() { return kLoadFlags; }

  static std::size_t idx(FontStyle style) { return static_cast<std::size_t>(style); }

  void resolve_faces() {
    resolved[idx(FontStyle::Regular)] = FontStyle::Regular;
    auto pick = [&](FontStyle requested, std::initializer_list<FontStyle> chain) {
      resolved[idx(requested)] = FontStyle::Regular;
      for (FontStyle candidate : chain) {
        if (face_loaded[idx(candidate)]) {
          resolved[idx(requested)] = candidate;
          return;
        }
      }
    };
    pick(FontStyle::Bold, {FontStyle::Bold, FontStyle::Regular});
    pick(FontStyle::Italic, {FontStyle::Italic, FontStyle::Regular});
    pick(FontStyle::BoldItalic,
         {FontStyle::BoldItalic, FontStyle::Bold, FontStyle::Italic, FontStyle::Regular});
  }

  bool load_face(FontStyle style, const std::string& path, bool required, std::string& error,
                 const std::string& label) {
    if (path.empty()) {
      if (required) {
        error = "missing required font path: " + label;
        return false;
      }
      return true;
    }
    FT_Face face = nullptr;
    if (FT_New_Face(library, path.c_str(), 0, &face) != 0) {
      if (required) {
        error = "cannot open font: " + path;
        return false;
      }
      return true;
    }
    if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(pixel_size)) != 0) {
      FT_Done_Face(face);
      if (required) {
        error = "cannot set font size: " + path;
        return false;
      }
      return true;
    }
    faces[idx(style)] = face;
    face_loaded[idx(style)] = true;
    return true;
  }

  std::string make_key(std::string_view graphemes, FontStyle style) const {
    std::string key;
    key.reserve(graphemes.size() + 1);
    key.push_back(static_cast<char>(resolved[idx(style)]));
    key.append(graphemes);
    return key;
  }

  void reset_packing() {
    std::ranges::fill(pixels, 0);
    if (!pixels.empty()) pixels[0] = 255;
    cursor_x = kPad;
    cursor_y = kPad;
    row_height = 0;
  }

  struct Part {
    int dest_x = 0;
    int dest_y = 0;
    int width = 0;
    int height = 0;
    int advance = 0;
    std::vector<std::uint8_t> pixels;
  };

  bool load_part(FT_Face face, std::uint32_t codepoint, int pen_x, Part& part) {
    FT_UInt index = FT_Get_Char_Index(face, codepoint);
    if (index == 0) {
      index = FT_Get_Char_Index(face, '?');
    }
    if (FT_Load_Glyph(face, index, kLoadFlags) != 0) {
      return false;
    }
    const FT_GlyphSlot slot = face->glyph;
    part.advance = static_cast<int>((slot->advance.x + 32) >> 6);
    part.width = static_cast<int>(slot->bitmap.width);
    part.height = static_cast<int>(slot->bitmap.rows);
    part.dest_x = pen_x + slot->bitmap_left;
    part.dest_y = ascent - slot->bitmap_top;
    part.pixels.assign(static_cast<std::size_t>(part.width) * static_cast<std::size_t>(part.height),
                       0);
    const int pitch = slot->bitmap.pitch >= 0 ? slot->bitmap.pitch : -slot->bitmap.pitch;
    for (int row = 0; row < part.height; ++row) {
      const auto row_offset = static_cast<std::ptrdiff_t>(row) * static_cast<std::ptrdiff_t>(pitch);
      const unsigned char* src = slot->bitmap.buffer + row_offset;
      std::copy(
          src, src + part.width,
          part.pixels.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row) *
                                                            static_cast<std::size_t>(part.width)));
    }
    return true;
  }

  bool can_pack(int width, int height) const {
    if (width <= 0 || height <= 0) return true;
    if (width + 2 * kPad > atlas_size || height + 2 * kPad > atlas_size) return false;
    int y = cursor_y;
    if (cursor_x + width + kPad > atlas_size) {
      y += row_height + kPad;
    }
    return y + height + kPad <= atlas_size;
  }

  bool pack(int width, int height, const std::vector<std::uint8_t>& src, int& out_x, int& out_y) {
    if (width <= 0 || height <= 0) {
      out_x = 0;
      out_y = 0;
      return true;
    }
    if (cursor_x + width + kPad > atlas_size) {
      cursor_x = kPad;
      cursor_y += row_height + kPad;
      row_height = 0;
    }
    if (cursor_y + height + kPad > atlas_size) {
      return false;
    }
    out_x = cursor_x;
    out_y = cursor_y;
    for (int row = 0; row < height; ++row) {
      const auto src_offset = static_cast<std::size_t>(row) * static_cast<std::size_t>(width);
      const auto dst_offset =
          static_cast<std::size_t>(cursor_y + row) * static_cast<std::size_t>(atlas_size) +
          static_cast<std::size_t>(cursor_x);
      std::copy(
          src.begin() + static_cast<std::ptrdiff_t>(src_offset),
          src.begin() + static_cast<std::ptrdiff_t>(src_offset + static_cast<std::size_t>(width)),
          pixels.begin() + static_cast<std::ptrdiff_t>(dst_offset));
    }
    cursor_x += width + kPad;
    row_height = std::max(row_height, height);
    return true;
  }

  void evict_unpinned_and_repack() {
    struct Pinned {
      std::string key;
      std::vector<std::uint8_t> pixels;
      Glyph glyph;
    };
    std::vector<Pinned> pinned;
    for (const auto& [key, entry] : entries) {
      if (entry.frame == frame_counter && entry.glyph.width > 0 && entry.glyph.height > 0) {
        Pinned p;
        p.key = key;
        p.glyph = entry.glyph;
        p.pixels.resize(static_cast<std::size_t>(entry.glyph.width) *
                        static_cast<std::size_t>(entry.glyph.height));
        for (int row = 0; row < entry.glyph.height; ++row) {
          const auto src = static_cast<std::size_t>(entry.glyph.atlas_y + row) *
                               static_cast<std::size_t>(atlas_size) +
                           static_cast<std::size_t>(entry.glyph.atlas_x);
          const auto dst =
              static_cast<std::size_t>(row) * static_cast<std::size_t>(entry.glyph.width);
          std::copy(pixels.begin() + static_cast<std::ptrdiff_t>(src),
                    pixels.begin() + static_cast<std::ptrdiff_t>(
                                         src + static_cast<std::size_t>(entry.glyph.width)),
                    p.pixels.begin() + static_cast<std::ptrdiff_t>(dst));
        }
        pinned.push_back(std::move(p));
      }
    }

    std::unordered_map<std::string, Entry> kept;
    for (auto& [key, entry] : entries) {
      if (entry.frame == frame_counter) {
        kept.emplace(key, entry);
      }
    }
    eviction_count += entries.size() - kept.size();
    entries = std::move(kept);
    reset_packing();
    for (Pinned& p : pinned) {
      int x = 0;
      int y = 0;
      if (!pack(p.glyph.width, p.glyph.height, p.pixels, x, y)) {
        entries.erase(p.key);
        ++eviction_count;
        continue;
      }
      auto it = entries.find(p.key);
      if (it != entries.end()) {
        it->second.glyph.atlas_x = x;
        it->second.glyph.atlas_y = y;
      }
    }
    dirty = true;
  }

  Glyph rasterize(FT_Face face, std::string_view graphemes) {
    ++rasterize_count;
    std::vector<std::uint32_t> codepoints;
    for (std::size_t i = 0; i < graphemes.size();) {
      const auto lead = static_cast<unsigned char>(graphemes[i]);
      std::uint32_t cp = 0xFFFD;
      std::size_t len = 1;
      if (lead < 0x80) {
        cp = lead;
      } else if ((lead & 0xE0) == 0xC0 && i + 1 < graphemes.size()) {
        cp = ((lead & 0x1Fu) << 6) | (static_cast<unsigned char>(graphemes[i + 1]) & 0x3Fu);
        len = 2;
      } else if ((lead & 0xF0) == 0xE0 && i + 2 < graphemes.size()) {
        cp = ((lead & 0x0Fu) << 12) |
             ((static_cast<unsigned char>(graphemes[i + 1]) & 0x3Fu) << 6) |
             (static_cast<unsigned char>(graphemes[i + 2]) & 0x3Fu);
        len = 3;
      } else if ((lead & 0xF8) == 0xF0 && i + 3 < graphemes.size()) {
        cp = ((lead & 0x07u) << 18) |
             ((static_cast<unsigned char>(graphemes[i + 1]) & 0x3Fu) << 12) |
             ((static_cast<unsigned char>(graphemes[i + 2]) & 0x3Fu) << 6) |
             (static_cast<unsigned char>(graphemes[i + 3]) & 0x3Fu);
        len = 4;
      }
      codepoints.push_back(cp);
      i += len;
    }

    Glyph result;
    if (codepoints.empty()) {
      return result;
    }
    std::vector<Part> parts;
    parts.reserve(codepoints.size());
    int pen_x = 0;
    int total_advance = 0;
    int min_x = 0;
    int min_y = 0;
    int max_x = 0;
    int max_y = 0;
    bool any_ink = false;
    for (const std::uint32_t cp : codepoints) {
      Part part;
      if (!load_part(face, cp, pen_x, part)) {
        continue;
      }
      if (part.width > 0 && part.height > 0) {
        min_x = any_ink ? std::min(min_x, part.dest_x) : part.dest_x;
        min_y = any_ink ? std::min(min_y, part.dest_y) : part.dest_y;
        max_x = any_ink ? std::max(max_x, part.dest_x + part.width) : part.dest_x + part.width;
        max_y = any_ink ? std::max(max_y, part.dest_y + part.height) : part.dest_y + part.height;
        any_ink = true;
      }
      pen_x += part.advance;
      total_advance += part.advance;
      parts.push_back(std::move(part));
    }
    result.advance = total_advance;
    if (!any_ink) {
      return result;
    }
    result.bitmap_left = min_x;
    result.bitmap_top = ascent - min_y;
    result.width = max_x - min_x;
    result.height = max_y - min_y;
    std::vector<std::uint8_t> composite(
        static_cast<std::size_t>(result.width) * static_cast<std::size_t>(result.height), 0);
    for (const Part& part : parts) {
      if (part.width <= 0 || part.height <= 0) continue;
      const int base_x = part.dest_x - min_x;
      const int base_y = part.dest_y - min_y;
      for (int row = 0; row < part.height; ++row) {
        const auto src_offset =
            static_cast<std::size_t>(row) * static_cast<std::size_t>(part.width);
        const auto dst_offset =
            static_cast<std::size_t>(base_y + row) * static_cast<std::size_t>(result.width) +
            static_cast<std::size_t>(base_x);
        for (int col = 0; col < part.width; ++col) {
          const std::uint8_t value = part.pixels[src_offset + static_cast<std::size_t>(col)];
          auto& dst = composite[dst_offset + static_cast<std::size_t>(col)];
          dst = std::max(dst, value);
        }
      }
    }

    if (!can_pack(result.width, result.height)) {
      evict_unpinned_and_repack();
      if (!can_pack(result.width, result.height)) {
        eviction_count += entries.size();
        entries.clear();
        reset_packing();
        dirty = true;
      }
    }
    int atlas_x = 0;
    int atlas_y = 0;
    if (!pack(result.width, result.height, composite, atlas_x, atlas_y)) {
      result.width = 0;
      result.height = 0;
      return result;
    }
    result.atlas_x = atlas_x;
    result.atlas_y = atlas_y;
    dirty = true;
    return result;
  }
};

GlyphCache::GlyphCache() : impl_(std::make_unique<Impl>()) {}
GlyphCache::~GlyphCache() = default;
GlyphCache::GlyphCache(GlyphCache&&) noexcept = default;
GlyphCache& GlyphCache::operator=(GlyphCache&&) noexcept = default;

bool GlyphCache::init(const FontFacePaths& paths, int pixel_size, int atlas_size,
                      std::string& error) {
  if (pixel_size < 1) pixel_size = 1;
  if (atlas_size < 64) atlas_size = 64;
  auto next = std::make_unique<Impl>();
  next->pixel_size = pixel_size;
  if (FT_Init_FreeType(&next->library) != 0) {
    error = "FreeType initialisation failed";
    return false;
  }
  if (!next->load_face(FontStyle::Regular, paths.regular, true, error, "regular")) {
    return false;
  }
  (void)next->load_face(FontStyle::Bold, paths.bold, false, error, "bold");
  (void)next->load_face(FontStyle::Italic, paths.italic, false, error, "italic");
  (void)next->load_face(FontStyle::BoldItalic, paths.bold_italic, false, error, "bold italic");
  next->resolve_faces();

  FT_Face regular = next->faces[Impl::idx(FontStyle::Regular)];
  next->ascent = static_cast<int>(regular->size->metrics.ascender >> 6);
  next->line_height = static_cast<int>((regular->size->metrics.height + 63) >> 6);
  next->cell_width = 0;
  for (unsigned long code = kFirstAscii; code <= kLastAscii; ++code) {
    // Advance is measured with the same hinting target the glyphs use: hinting
    // can move the advance, and the grid pitch must match what is drawn.
    if (FT_Load_Char(regular, code, FT_LOAD_DEFAULT | FT_LOAD_TARGET_NORMAL) != 0) continue;
    const int advance = static_cast<int>((regular->glyph->advance.x + 32) >> 6);
    next->cell_width = std::max(next->cell_width, advance);
  }
  if (next->cell_width <= 0) next->cell_width = std::max(1, pixel_size / 2);
  next->atlas_size = atlas_size;
  next->pixels.assign(static_cast<std::size_t>(atlas_size) * static_cast<std::size_t>(atlas_size),
                      0);
  next->reset_packing();
  impl_ = std::move(next);
  return true;
}

void GlyphCache::begin_frame() { ++impl_->frame_counter; }

FontStyle GlyphCache::resolved_style(FontStyle requested) const {
  return impl_->resolved[Impl::idx(requested)];
}

const Glyph& GlyphCache::glyph(std::string_view graphemes, FontStyle style) {
  const FontStyle actual = impl_->resolved[Impl::idx(style)];
  const std::string key = impl_->make_key(graphemes, style);
  auto it = impl_->entries.find(key);
  if (it != impl_->entries.end()) {
    it->second.frame = impl_->frame_counter;
    it->second.last_used = ++impl_->use_counter;
    return it->second.glyph;
  }

  if (impl_->entries.size() >= Impl::kMaxEntries) {
    auto victim = impl_->entries.end();
    for (auto iter = impl_->entries.begin(); iter != impl_->entries.end(); ++iter) {
      if (iter->second.frame == impl_->frame_counter) continue;
      if (victim == impl_->entries.end() || iter->second.last_used < victim->second.last_used) {
        victim = iter;
      }
    }
    if (victim != impl_->entries.end()) {
      impl_->entries.erase(victim);
      ++impl_->eviction_count;
    }
  }

  Impl::Entry entry;
  entry.glyph = impl_->rasterize(impl_->faces[Impl::idx(actual)], graphemes);
  entry.frame = impl_->frame_counter;
  entry.last_used = ++impl_->use_counter;
  auto inserted = impl_->entries.emplace(key, entry).first;
  return inserted->second.glyph;
}

const Glyph* GlyphCache::find(std::string_view graphemes, FontStyle style) const {
  const std::string key = impl_->make_key(graphemes, style);
  auto it = impl_->entries.find(key);
  return it == impl_->entries.end() ? nullptr : &it->second.glyph;
}

long GlyphCache::load_flags() { return static_cast<long>(Impl::load_flags()); }

int GlyphCache::pixel_size() const { return impl_->pixel_size; }
int GlyphCache::ascent() const { return impl_->ascent; }
int GlyphCache::line_height() const { return impl_->line_height; }
int GlyphCache::cell_width() const { return impl_->cell_width; }
int GlyphCache::atlas_width() const { return impl_->atlas_size; }
int GlyphCache::atlas_height() const { return impl_->atlas_size; }
const std::vector<std::uint8_t>& GlyphCache::atlas_pixels() const { return impl_->pixels; }
bool GlyphCache::atlas_dirty() const { return impl_->dirty; }
void GlyphCache::clear_atlas_dirty() { impl_->dirty = false; }
std::size_t GlyphCache::glyph_count() const { return impl_->entries.size(); }
std::size_t GlyphCache::rasterize_count() const { return impl_->rasterize_count; }
std::size_t GlyphCache::eviction_count() const { return impl_->eviction_count; }

}  // namespace zordak
