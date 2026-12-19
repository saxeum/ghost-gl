#pragma once

// Shared font-quality measurement, used by both the metrics tool
// (tools/font_metrics.cpp) and the invariants test (tests/test_font_quality.cpp).
//
// Header-only and read-only, like tests/harness.hpp: it observes the public
// GlyphCache API (metrics, glyph boxes, atlas pixels) and never changes the
// renderer. That is deliberate — the numbers here are the ones the rest of the
// font-quality epic argues from, so they must measure the shipped pipeline
// rather than a parallel copy of it.

#include "zordak/text.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace font_quality {

/// FontFacePaths with only the regular face set. Spelled out rather than
/// brace-elided so -Wmissing-field-initializers stays quiet under -Werror.
[[nodiscard]] inline zordak::FontFacePaths regular_only(const std::string& path) {
  zordak::FontFacePaths paths;
  paths.regular = path;
  return paths;
}

/// Codepoint classes worth measuring separately. ASCII is the monospace
/// baseline; box drawing and the Powerline/icon ranges are where ink leaves the
/// cell. Ranges are inclusive.
struct CodepointRange {
  std::string_view name;
  std::uint32_t first;
  std::uint32_t last;
};

inline constexpr CodepointRange kRanges[] = {
    {"ascii", 0x21, 0x7E},           {"latin1", 0xA0, 0xFF},
    {"box-drawing", 0x2500, 0x257F}, {"block-elements", 0x2580, 0x259F},
    {"braille", 0x2800, 0x28FF},     {"powerline", 0xE000, 0xE0FF},
    {"nerd-icons", 0xF000, 0xF0FF},  {"nerd-extra", 0xF400, 0xF4FF},
};

/// Encodes a codepoint as UTF-8 (the cache is keyed by grapheme text).
[[nodiscard]] inline std::string utf8(std::uint32_t cp) {
  std::string out;
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else {
    out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  }
  return out;
}

/// Per-face metrics, read by initialising a cache with that single face.
struct FaceMetrics {
  bool ok = false;
  int ascent = 0;
  int descender = 0;  ///< negative, as FreeType reports it
  int line_height = 0;
  int cell_width = 0;
};

[[nodiscard]] inline FaceMetrics measure_face(const std::string& path, int pixel_size,
                                              std::string& error) {
  FaceMetrics m;
  zordak::GlyphCache cache;
  if (!cache.init(regular_only(path), pixel_size, 256, error)) {
    return m;
  }
  m.ok = true;
  m.ascent = cache.ascent();
  m.line_height = cache.line_height();
  m.cell_width = cache.cell_width();
  // The descender is not exposed directly; the cell reaches ascent below the
  // baseline and line_height in total, so the unused slack is the descender gap.
  m.descender = m.ascent - m.line_height;
  return m;
}

/// One rasterised glyph's box, in cell-relative pixels.
struct GlyphBox {
  std::uint32_t codepoint = 0;
  int width = 0;
  int height = 0;
  int left = 0;  ///< bitmap_left: x offset from the cell's left edge
  int top = 0;   ///< bitmap_top: y offset above the baseline
  int advance = 0;
  int atlas_x = 0;
  int atlas_y = 0;

  [[nodiscard]] bool has_ink() const { return width > 0 && height > 0; }
};

/// How far a glyph's ink reaches past its cell box, in pixels. Any positive
/// value means the quad is drawn outside the cell it belongs to.
struct Overflow {
  int right = 0;
  int left = 0;
  int below = 0;
  int above = 0;

  [[nodiscard]] int worst() const {
    return std::max(std::max(right, left), std::max(below, above));
  }
};

[[nodiscard]] inline Overflow overflow_of(const GlyphBox& g, int cell_width, int line_height,
                                          int ascent) {
  Overflow o;
  if (!g.has_ink()) return o;
  o.right = std::max(0, g.left + g.width - cell_width);
  o.left = std::max(0, -g.left);
  o.above = std::max(0, g.top - ascent);
  o.below = std::max(0, (ascent - g.top + g.height) - line_height);
  return o;
}

/// Summed FreeType coverage (0..255 per pixel) over a glyph's atlas region.
[[nodiscard]] inline std::uint64_t glyph_coverage(const zordak::GlyphCache& cache,
                                                  const GlyphBox& g) {
  if (!g.has_ink()) return 0;
  const std::vector<std::uint8_t>& pixels = cache.atlas_pixels();
  const auto atlas_w = static_cast<std::size_t>(cache.atlas_width());
  std::uint64_t sum = 0;
  for (int row = 0; row < g.height; ++row) {
    const auto offset =
        static_cast<std::size_t>(g.atlas_y + row) * atlas_w + static_cast<std::size_t>(g.atlas_x);
    for (int col = 0; col < g.width; ++col) {
      const auto index = offset + static_cast<std::size_t>(col);
      if (index < pixels.size()) sum += pixels[index];
    }
  }
  return sum;
}

inline GlyphBox to_box(std::uint32_t cp, const zordak::Glyph& g) {
  GlyphBox b;
  b.codepoint = cp;
  b.width = g.width;
  b.height = g.height;
  b.left = g.bitmap_left;
  b.top = g.bitmap_top;
  b.advance = g.advance;
  b.atlas_x = g.atlas_x;
  b.atlas_y = g.atlas_y;
  return b;
}

/// Rasterises one codepoint range into a fresh cache and returns the boxes.
[[nodiscard]] inline std::vector<GlyphBox> rasterize_range(zordak::GlyphCache& cache,
                                                           const CodepointRange& range) {
  std::vector<GlyphBox> boxes;
  cache.begin_frame();
  for (std::uint32_t cp = range.first; cp <= range.last; ++cp) {
    const zordak::Glyph& g = cache.glyph(utf8(cp));
    if (g.width > 0 || g.height > 0) boxes.push_back(to_box(cp, g));
  }
  return boxes;
}

/// Number of glyph pairs whose atlas boxes overlap. Zero is the invariant: the
/// packer's pad must exceed any ink overhang, or one glyph corrupts another.
[[nodiscard]] inline std::size_t count_atlas_overlaps(const std::vector<GlyphBox>& boxes) {
  std::size_t overlaps = 0;
  for (std::size_t i = 0; i < boxes.size(); ++i) {
    for (std::size_t j = i + 1; j < boxes.size(); ++j) {
      const GlyphBox& a = boxes[i];
      const GlyphBox& b = boxes[j];
      if (!a.has_ink() || !b.has_ink()) continue;
      const bool x_overlap = a.atlas_x < b.atlas_x + b.width && b.atlas_x < a.atlas_x + a.width;
      const bool y_overlap = a.atlas_y < b.atlas_y + b.height && b.atlas_y < a.atlas_y + a.height;
      if (x_overlap && y_overlap) ++overlaps;
    }
  }
  return overlaps;
}

// ---------------------------------------------------------------------------
// Gamma: coverage is a linear-light quantity. Blending it as an sRGB-space
// alpha (frag_color.a = v_color.a * coverage against an sRGB-encoded target) is
// wrong, and the difference below is how wrong — it is the size of the bug
// fixed in issue #51, and the yardstick the rendered-pixel test in
// tests/test_render.cpp measures against. The renderer now asks for an sRGB
// framebuffer and decodes vertex colours in the shader, so the two agree on
// screen; the table still separates the two spaces for analysis.
// ---------------------------------------------------------------------------

[[nodiscard]] inline double srgb_to_linear(double c) {
  return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

[[nodiscard]] inline double linear_to_srgb(double c) {
  return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

struct GammaSample {
  int coverage = 0;
  double srgb_channel = 0.0;    ///< blending in sRGB space (the pre-#51 behaviour)
  double linear_channel = 0.0;  ///< blending in linear light (what the renderer does now)
  [[nodiscard]] double delta() const { return std::fabs(srgb_channel - linear_channel); }
};

/// Blends `fg` over `bg` at each coverage step, both ways.
[[nodiscard]] inline std::vector<GammaSample> gamma_table(std::uint8_t fg, std::uint8_t bg,
                                                          int step = 17) {
  std::vector<GammaSample> out;
  const double f = static_cast<double>(fg) / 255.0;
  const double b = static_cast<double>(bg) / 255.0;
  for (int coverage = 0; coverage <= 255; coverage += step) {
    const double alpha = static_cast<double>(coverage) / 255.0;
    GammaSample s;
    s.coverage = coverage;
    s.srgb_channel = (f * alpha + b * (1.0 - alpha)) * 255.0;
    s.linear_channel =
        linear_to_srgb(srgb_to_linear(f) * alpha + srgb_to_linear(b) * (1.0 - alpha)) * 255.0;
    out.push_back(s);
  }
  return out;
}

/// The largest gap between the two blending spaces, and the coverage it occurs
/// at. Zero at the extremes, so solid cells are unaffected either way.
[[nodiscard]] inline double blending_space_gap(std::uint8_t fg, std::uint8_t bg, int& at_coverage) {
  double worst = 0.0;
  at_coverage = 0;
  for (const GammaSample& s : gamma_table(fg, bg)) {
    if (s.delta() > worst) {
      worst = s.delta();
      at_coverage = s.coverage;
    }
  }
  return worst;
}

// ---------------------------------------------------------------------------
// Hinting policy (issue #52): the loading-mode comparison the chosen policy is
// argued from. This drives FreeType directly with the same face setup the cache
// uses (FT_Set_Pixel_Sizes at the pixel size, FT_Load_Glyph per mode) and
// measures printable ASCII, so the numbers in README and src/text.cpp stay
// reproducible from the repo rather than living in a throwaway probe.
// ---------------------------------------------------------------------------

/// One FreeType loading mode, named as it appears in the report.
struct HintMode {
  std::string_view name;
  long flags;  ///< FT_Load_Glyph flags, including any FT_LOAD_TARGET_*.
};

/// The modes worth comparing: the chosen policy plus the alternatives the issue
/// named. FT_LOAD_RENDER is included so "no explicit target" stays visible next
/// to the target it actually resolves to.
inline constexpr HintMode kHintModes[] = {
    {"RENDER (no target)", FT_LOAD_RENDER},
    {"TARGET_NORMAL", FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL},
    {"TARGET_LIGHT", FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT},
    {"TARGET_MONO", FT_LOAD_RENDER | FT_LOAD_TARGET_MONO},
    {"NO_HINTING", FT_LOAD_RENDER | FT_LOAD_NO_HINTING},
    {"FORCE_AUTOHINT", FT_LOAD_RENDER | FT_LOAD_FORCE_AUTOHINT},
};

struct HintStats {
  bool ok = false;
  std::uint64_t ink_pixels = 0;    ///< pixels with any coverage
  std::uint64_t coverage_sum = 0;  ///< summed coverage over those pixels
  std::uint64_t soft_pixels = 0;   ///< ink pixels in the partial-coverage band
  int max_width = 0;
  int max_height = 0;
  [[nodiscard]] double mean_coverage() const {
    return ink_pixels ? static_cast<double>(coverage_sum) / static_cast<double>(ink_pixels) : 0.0;
  }
  /// Share of ink pixels that are neither solid nor empty. Lower is crisper.
  [[nodiscard]] double soft_fraction() const {
    return ink_pixels ? static_cast<double>(soft_pixels) / static_cast<double>(ink_pixels) : 0.0;
  }
};

/// Coverage is what the shader multiplies into alpha, so any non-zero value
/// lights the pixel. "Soft" is the partial-coverage band in between: hinting a
/// stem onto the pixel grid moves coverage to the extremes and out of it, which
/// is what makes hinted text crisper.
inline constexpr int kSoftLow = 24;
inline constexpr int kSoftHigh = 208;

[[nodiscard]] inline HintStats measure_hint_mode(const std::string& path, int pixel_size,
                                                 const HintMode& mode, std::string& error) {
  HintStats stats;
  FT_Library library = nullptr;
  if (FT_Init_FreeType(&library) != 0) {
    error = "FreeType initialisation failed";
    return stats;
  }
  FT_Face face = nullptr;
  if (FT_New_Face(library, path.c_str(), 0, &face) != 0) {
    error = "cannot open font: " + path;
    FT_Done_FreeType(library);
    return stats;
  }
  if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(pixel_size)) != 0) {
    error = "cannot set pixel size";
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    return stats;
  }

  for (unsigned long code = 33; code <= 126; ++code) {
    const FT_UInt index = FT_Get_Char_Index(face, code);
    if (index == 0) continue;
    if (FT_Load_Glyph(face, index, static_cast<FT_Int32>(mode.flags)) != 0) continue;
    const FT_GlyphSlot slot = face->glyph;
    const int width = static_cast<int>(slot->bitmap.width);
    const int height = static_cast<int>(slot->bitmap.rows);
    stats.max_width = std::max(stats.max_width, width);
    stats.max_height = std::max(stats.max_height, height);
    const int pitch = slot->bitmap.pitch >= 0 ? slot->bitmap.pitch : -slot->bitmap.pitch;
    for (int row = 0; row < height; ++row) {
      const unsigned char* const src =
          slot->bitmap.buffer + static_cast<std::ptrdiff_t>(row) * pitch;
      for (int col = 0; col < width; ++col) {
        // TARGET_MONO renders 1 bit per pixel, packed; every other mode renders
        // one 8-bit coverage sample per pixel.
        const int value = slot->bitmap.pixel_mode == FT_PIXEL_MODE_MONO
                              ? ((src[col >> 3] >> (7 - (col & 7))) & 1) * 255
                              : src[col];
        if (value > 0) {
          ++stats.ink_pixels;
          stats.coverage_sum += static_cast<std::uint64_t>(value);
          if (value >= kSoftLow && value <= kSoftHigh) ++stats.soft_pixels;
        }
      }
    }
  }
  stats.ok = true;
  FT_Done_Face(face);
  FT_Done_FreeType(library);
  return stats;
}

// ---------------------------------------------------------------------------
// Interpreter version (the small-size sharpness lever). The TrueType bytecode
// interpreter is a driver-global property; older versions grid-fit stems harder,
// so the same face and size renders with harder edges. This measures the axis the
// loading-target table above cannot see.
// ---------------------------------------------------------------------------

/// The versions worth comparing: FreeType's default, the aggressive grid-fitter
/// many distros kept for small text, and its predecessor.
inline constexpr FT_UInt kInterpreterVersions[] = {40, 38, 35};

struct InterpreterStats {
  bool ok = false;
  FT_UInt requested = 0;          ///< the version asked for
  FT_UInt in_effect = 0;          ///< the version the build actually applied
  double edge_gradient = 0.0;     ///< mean |coverage delta| across ink boundaries
  double mean_coverage = 0.0;     ///< average coverage over ink (weight proxy)
  double solid_fraction = 0.0;    ///< share of ink pixels at full coverage
  double partial_fraction = 0.0;  ///< share of ink pixels that are partly see-through
  int max_width = 0;
  int max_height = 0;
};

/// Set an interpreter version on a fresh library and measure printable ASCII.
/// `gamma` shapes coverage before measuring (1.0 = as rendered); it is how the
/// weight-matched comparison below removes "bolder" from "sharper".
[[nodiscard]] inline InterpreterStats measure_interpreter_version(const std::string& path,
                                                                  int pixel_size, FT_UInt version,
                                                                  std::string& error,
                                                                  double gamma = 1.0) {
  InterpreterStats stats;
  stats.requested = version;
  FT_Library library = nullptr;
  if (FT_Init_FreeType(&library) != 0) {
    error = "FreeType initialisation failed";
    return stats;
  }
  FT_UInt wanted = version;
  if (FT_Property_Set(library, "truetype", "interpreter-version", &wanted) != 0) {
    error = "interpreter version " + std::to_string(version) + " unavailable";
    FT_Done_FreeType(library);
    return stats;
  }
  stats.in_effect = wanted;
  FT_Face face = nullptr;
  if (FT_New_Face(library, path.c_str(), 0, &face) != 0) {
    error = "cannot open font: " + path;
    FT_Done_FreeType(library);
    return stats;
  }
  if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(pixel_size)) != 0) {
    error = "cannot set pixel size";
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    return stats;
  }

  std::uint64_t ink = 0;
  std::uint64_t coverage = 0;
  std::uint64_t solid_pixels = 0;
  double gradient = 0.0;
  for (unsigned long code = 33; code <= 126; ++code) {
    const FT_UInt index = FT_Get_Char_Index(face, code);
    if (index == 0) continue;
    if (FT_Load_Glyph(face, index, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0) continue;
    const FT_GlyphSlot slot = face->glyph;
    const int width = static_cast<int>(slot->bitmap.width);
    const int height = static_cast<int>(slot->bitmap.rows);
    stats.max_width = std::max(stats.max_width, width);
    stats.max_height = std::max(stats.max_height, height);
    const int pitch = slot->bitmap.pitch >= 0 ? slot->bitmap.pitch : -slot->bitmap.pitch;
    const auto at = [&](int row, int col) -> double {
      if (row < 0 || col < 0 || row >= height || col >= width) return 0.0;
      const double raw =
          static_cast<double>(slot->bitmap.buffer[static_cast<std::ptrdiff_t>(row) * pitch + col]);
      return gamma == 1.0 ? raw : std::pow(raw / 255.0, gamma) * 255.0;
    };
    for (int row = 0; row < height; ++row) {
      for (int col = 0; col < width; ++col) {
        const double v = at(row, col);
        if (v > 0) {
          ++ink;
          coverage += static_cast<std::uint64_t>(v);
          // A coverage sample below fully-solid is partly see-through: the grey
          // fuzz around a stem. Counting pixels (not weight) needs no normalisation.
          if (v >= 230.0) {
            ++solid_pixels;
          }
        }
        gradient += std::fabs(v - at(row, col + 1)) + std::fabs(v - at(row + 1, col));
      }
    }
  }
  stats.edge_gradient = ink ? gradient / (2.0 * static_cast<double>(ink)) : 0.0;
  stats.mean_coverage = ink ? static_cast<double>(coverage) / static_cast<double>(ink) : 0.0;
  stats.solid_fraction = ink ? static_cast<double>(solid_pixels) / static_cast<double>(ink) : 0.0;
  stats.partial_fraction =
      ink ? static_cast<double>(ink - solid_pixels) / static_cast<double>(ink) : 0.0;
  stats.ok = true;
  FT_Done_Face(face);
  FT_Done_FreeType(library);
  return stats;
}

/// A single glyph rasterised straight from FreeType at a chosen interpreter
/// version, in the renderer's own layout terms, for texel-for-texel comparison
/// against the screen.
struct RawGlyph {
  bool ok = false;
  int width = 0;
  int height = 0;
  int left = 0;  ///< bitmap_left
  int top = 0;   ///< bitmap_top
  int ascent = 0;
  int version = 0;
  std::vector<std::uint8_t> pixels;  ///< width*height coverage samples
};

[[nodiscard]] inline RawGlyph rasterize_raw_glyph(const std::string& path, int pixel_size,
                                                  std::uint32_t version, char glyph,
                                                  std::string& error) {
  RawGlyph out;
  FT_Library library = nullptr;
  if (FT_Init_FreeType(&library) != 0) {
    error = "FreeType initialisation failed";
    return out;
  }
  FT_UInt wanted = version;
  (void)FT_Property_Set(library, "truetype", "interpreter-version", &wanted);
  FT_Face face = nullptr;
  if (FT_New_Face(library, path.c_str(), 0, &face) != 0) {
    error = "cannot open font: " + path;
    FT_Done_FreeType(library);
    return out;
  }
  if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(pixel_size)) != 0) {
    error = "cannot set pixel size";
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    return out;
  }
  out.version = static_cast<int>(wanted);
  out.ascent = static_cast<int>(face->size->metrics.ascender >> 6);
  const FT_UInt index = FT_Get_Char_Index(face, static_cast<unsigned long>(glyph));
  if (index == 0 || FT_Load_Glyph(face, index, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0) {
    error = "cannot load glyph";
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    return out;
  }
  const FT_GlyphSlot slot = face->glyph;
  out.width = static_cast<int>(slot->bitmap.width);
  out.height = static_cast<int>(slot->bitmap.rows);
  out.left = slot->bitmap_left;
  out.top = slot->bitmap_top;
  const int pitch = slot->bitmap.pitch >= 0 ? slot->bitmap.pitch : -slot->bitmap.pitch;
  out.pixels.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height), 0);
  for (int row = 0; row < out.height; ++row) {
    for (int col = 0; col < out.width; ++col) {
      const auto dst = static_cast<std::size_t>(row) * static_cast<std::size_t>(out.width) +
                       static_cast<std::size_t>(col);
      out.pixels[dst] = slot->bitmap.buffer[static_cast<std::ptrdiff_t>(row) * pitch + col];
    }
  }
  out.ok = true;
  FT_Done_Face(face);
  FT_Done_FreeType(library);
  return out;
}

// ---------------------------------------------------------------------------
// Cache behaviour under load: how much work a frame costs, and whether the
// bounded atlas can hold a frame's working set at all.
// ---------------------------------------------------------------------------

struct CacheRun {
  std::size_t lookups = 0;
  std::size_t glyphs_held = 0;
  std::size_t rasterized = 0;
  std::size_t evictions = 0;
  double first_frame_ms = 0.0;   ///< cold: every glyph rasterised
  double repeat_frame_ms = 0.0;  ///< warm: all cache hits
};

[[nodiscard]] inline CacheRun run_cache_workload(const zordak::FontFacePaths& faces, int pixel_size,
                                                 int atlas_size,
                                                 const std::vector<std::uint32_t>& codepoints) {
  using clock = std::chrono::steady_clock;
  CacheRun run;
  zordak::GlyphCache cache;
  std::string error;
  if (!cache.init(faces, pixel_size, atlas_size, error)) return run;

  std::vector<std::string> keys;
  keys.reserve(codepoints.size());
  for (std::uint32_t cp : codepoints) keys.push_back(utf8(cp));

  run.lookups = keys.size();
  cache.begin_frame();
  const auto start = clock::now();
  for (const std::string& key : keys) (void)cache.glyph(key);
  const auto mid = clock::now();
  cache.begin_frame();
  for (const std::string& key : keys) (void)cache.glyph(key);
  const auto end = clock::now();

  run.first_frame_ms = std::chrono::duration<double, std::milli>(mid - start).count();
  run.repeat_frame_ms = std::chrono::duration<double, std::milli>(end - mid).count();
  run.glyphs_held = cache.glyph_count();
  run.rasterized = cache.rasterize_count();
  run.evictions = cache.eviction_count();
  return run;
}

/// A mixed workload: every ASCII glyph plus a slice of the Nerd Font private
/// use area, which is what a real shell prompt with icons looks like.
[[nodiscard]] inline std::vector<std::uint32_t> mixed_workload(std::size_t pua_count) {
  std::vector<std::uint32_t> cps;
  for (std::uint32_t cp = 0x21; cp <= 0x7E; ++cp) cps.push_back(cp);
  for (std::uint32_t i = 0; i < pua_count; ++i) cps.push_back(0xE000u + i);
  return cps;
}

}  // namespace font_quality
