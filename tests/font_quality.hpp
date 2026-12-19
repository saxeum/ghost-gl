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
