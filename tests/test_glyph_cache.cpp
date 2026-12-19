#include "app.hpp"
#include "zordak/text.hpp"

#include <SDL.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

void test_glyph_cache_lookup_and_metrics() {
  zordak::GlyphCache cache;
  std::string error;
  expect(cache.init(ZORDAK_TEST_FONT, 30, 256, error), "init glyph cache");
  if (!error.empty()) {
    std::fprintf(stderr, "glyph cache error: %s\n", error.c_str());
  }
  expect(cache.pixel_size() == 30, "pixel size recorded");
  expect(cache.ascent() > 0 && cache.line_height() >= cache.ascent(), "font metrics");
  expect(cache.cell_width() > 0, "cell width based on monospace advance");
  expect(cache.atlas_width() == 256 && cache.atlas_height() == 256, "bounded atlas size");
  expect(cache.atlas_pixels().size() == static_cast<std::size_t>(256) * 256U,
         "atlas pixel buffer size");
  expect(cache.atlas_pixels()[0] == 255, "solid texel reserved at atlas origin");

  cache.begin_frame();
  const zordak::Glyph& ascii = cache.glyph("A");
  expect(ascii.width > 0 && ascii.height > 0, "ASCII glyph has bitmap");
  expect(ascii.advance == cache.cell_width(), "ASCII advance matches cell width");
  const std::size_t raster_after_ascii = cache.rasterize_count();
  expect(raster_after_ascii == 1, "ASCII glyph rasterised once");
  (void)cache.glyph("A");
  cache.begin_frame();
  (void)cache.glyph("A");
  expect(cache.rasterize_count() == raster_after_ascii, "cached glyph not re-rasterised");
  expect(cache.glyph_count() == 1, "single cached entry for repeated lookup");
  expect(cache.find("A") != nullptr, "find returns cached glyph");
  expect(cache.find("Z") == nullptr, "find misses uncached glyph");

  cache.begin_frame();
  const zordak::Glyph& latin1 = cache.glyph("\xC3\xA9");
  expect(latin1.width > 0 && latin1.height > 0, "Latin-1 e-acute glyph rasterised");
  expect(cache.find("\xC3\xA9") != nullptr, "Latin-1 glyph cached under UTF-8 key");

  cache.begin_frame();
  const zordak::Glyph& combining = cache.glyph("e\xCC\x81");
  expect(combining.width > 0 && combining.height > 0, "combining grapheme rasterised");
  expect(combining.width >= cache.cell_width(), "combining grapheme covers multiple parts");

  cache.begin_frame();
  const zordak::Glyph& wide = cache.glyph("\xE4\xB8\xAD");
  expect(wide.width > 0 && wide.height > 0, "wide/CJK grapheme falls back to a glyph");

  cache.begin_frame();
  const zordak::Glyph& space = cache.glyph(" ");
  expect(space.width == 0 && space.height == 0, "whitespace has empty bitmap");
  expect(space.advance == cache.cell_width(), "whitespace keeps cell advance");
  cache.begin_frame();
  const zordak::Glyph& empty = cache.glyph("");
  expect(empty.width == 0 && empty.height == 0, "empty grapheme has empty bitmap");
  cache.begin_frame();
  const zordak::Glyph& invalid = cache.glyph("\xFF");
  expect(invalid.width > 0 && invalid.height > 0, "invalid UTF-8 falls back to replacement");
}

std::vector<std::uint8_t> glyph_bitmap(const zordak::GlyphCache& cache,
                                       const zordak::Glyph& glyph) {
  std::vector<std::uint8_t> out(static_cast<std::size_t>(glyph.width) *
                                static_cast<std::size_t>(glyph.height));
  const auto& atlas = cache.atlas_pixels();
  const int aw = cache.atlas_width();
  for (int row = 0; row < glyph.height; ++row) {
    for (int col = 0; col < glyph.width; ++col) {
      out[static_cast<std::size_t>(row) * static_cast<std::size_t>(glyph.width) +
          static_cast<std::size_t>(col)] =
          atlas[static_cast<std::size_t>(glyph.atlas_y + row) * static_cast<std::size_t>(aw) +
                static_cast<std::size_t>(glyph.atlas_x + col)];
    }
  }
  return out;
}

void test_font_faces_and_fallback() {
  zordak::GlyphCache cache;
  zordak::FontFacePaths paths;
  paths.regular = ZORDAK_TEST_FONT;
  paths.bold = ZORDAK_TEST_FONT_BOLD;
  paths.italic = ZORDAK_TEST_FONT_ITALIC;
  std::string error;
  expect(cache.init(paths, 30, 512, error), "init multi-face glyph cache");
  if (!error.empty()) {
    std::fprintf(stderr, "multi-face error: %s\n", error.c_str());
  }
  expect(cache.resolved_style(zordak::FontStyle::Regular) == zordak::FontStyle::Regular,
         "regular face resolves to regular");
  expect(cache.resolved_style(zordak::FontStyle::Bold) == zordak::FontStyle::Bold,
         "bold asset resolves to bold");
  expect(cache.resolved_style(zordak::FontStyle::Italic) == zordak::FontStyle::Italic,
         "italic asset resolves to italic");
  expect(cache.resolved_style(zordak::FontStyle::BoldItalic) == zordak::FontStyle::Bold,
         "missing bold-italic falls back to bold");

  cache.begin_frame();
  const zordak::Glyph& regular = cache.glyph("A", zordak::FontStyle::Regular);
  const std::size_t after_regular = cache.rasterize_count();
  const zordak::Glyph& bold = cache.glyph("A", zordak::FontStyle::Bold);
  const std::size_t after_bold = cache.rasterize_count();
  const zordak::Glyph& italic = cache.glyph("A", zordak::FontStyle::Italic);
  const std::size_t after_italic = cache.rasterize_count();
  expect(after_regular == 1, "regular glyph rasterised once");
  expect(after_bold == 2, "bold glyph uses separate cache entry");
  expect(after_italic == 3, "italic glyph uses separate cache entry");
  expect(cache.glyph_count() == 3, "face/style included in cache key");
  expect(regular.width > 0 && bold.width > 0 && italic.width > 0, "styled glyphs have bitmaps");
  expect(glyph_bitmap(cache, regular) != glyph_bitmap(cache, bold),
         "bold face bitmap differs from regular");
  expect(glyph_bitmap(cache, regular) != glyph_bitmap(cache, italic),
         "italic face bitmap differs from regular");

  const zordak::Glyph& bold_italic = cache.glyph("A", zordak::FontStyle::BoldItalic);
  expect(cache.rasterize_count() == after_italic, "bold-italic fallback reuses bold cache entry");
  expect(bold_italic.atlas_x == bold.atlas_x && bold_italic.atlas_y == bold.atlas_y,
         "bold-italic fallback points at bold bitmap");

  cache.begin_frame();
  (void)cache.glyph("A", zordak::FontStyle::Bold);
  expect(cache.rasterize_count() == after_italic, "repeated styled lookup hits cache");

  // Missing optional faces fall back to regular.
  zordak::GlyphCache fallback;
  zordak::FontFacePaths missing;
  missing.regular = ZORDAK_TEST_FONT;
  missing.bold = "/nonexistent/monofur-bold.ttf";
  missing.italic = "/nonexistent/monofur-italic.ttf";
  missing.bold_italic = "";
  std::string fallback_error;
  expect(fallback.init(missing, 30, 256, fallback_error),
         "missing optional faces still initialise");
  expect(fallback.resolved_style(zordak::FontStyle::Bold) == zordak::FontStyle::Regular,
         "missing bold falls back to regular");
  expect(fallback.resolved_style(zordak::FontStyle::Italic) == zordak::FontStyle::Regular,
         "missing italic falls back to regular");
  expect(fallback.resolved_style(zordak::FontStyle::BoldItalic) == zordak::FontStyle::Regular,
         "missing bold-italic falls back to regular");
  fallback.begin_frame();
  expect(fallback.glyph("A", zordak::FontStyle::Bold).width > 0, "fallback style still renders");

  // Missing required regular face fails with an error.
  zordak::GlyphCache bad;
  zordak::FontFacePaths bad_paths;
  bad_paths.regular = "/nonexistent/monofur-regular.ttf";
  std::string bad_error;
  expect(!bad.init(bad_paths, 30, 256, bad_error), "missing regular font fails to init");
  expect(!bad_error.empty(), "missing regular font sets error message");
}

void test_glyph_cache_eviction_and_bounds() {
  zordak::GlyphCache cache;
  std::string error;
  expect(cache.init(ZORDAK_TEST_FONT, 30, 128, error), "init small atlas cache");
  expect(cache.atlas_pixels().size() == static_cast<std::size_t>(128) * 128U,
         "small atlas buffer bounded");

  for (int i = 0; i < 400; ++i) {
    char key[3];
    key[0] = static_cast<char>('A' + (i % 26));
    key[1] = static_cast<char>('a' + ((i / 26) % 26));
    key[2] = '\0';
    cache.begin_frame();
    const zordak::Glyph& glyph = cache.glyph(std::string_view(key, 2));
    expect(glyph.width > 0 && glyph.height > 0, "eviction stress glyph has ink");
  }
  expect(cache.eviction_count() > 0, "atlas full triggers eviction");
  expect(cache.atlas_pixels().size() == static_cast<std::size_t>(128) * 128U,
         "atlas stays bounded after eviction");
  expect(cache.glyph_count() < 400, "glyph cache bounded after eviction");

  // A previously evicted key can be rasterised again and reused.
  cache.begin_frame();
  const zordak::Glyph& again = cache.glyph("Aa");
  expect(again.width > 0 && again.height > 0, "evicted glyph can be recreated");
}

struct Rgb {
  int r = 0;
  int g = 0;
  int b = 0;
  friend bool operator==(const Rgb&, const Rgb&) = default;
};

Rgb pixel_at(const std::vector<std::uint8_t>& rgb, int width, int x, int y) {
  const auto index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)) *
                     3;
  return Rgb{rgb[index], rgb[index + 1], rgb[index + 2]};
}

int cell_ink(const std::vector<std::uint8_t>& rgb, int width, int height, int col, int row,
             int cell_w, int cell_h, Rgb background) {
  const int x0 = col * cell_w;
  const int y0 = row * cell_h;
  int count = 0;
  for (int y = y0; y < y0 + cell_h && y < height; ++y) {
    for (int x = x0; x < x0 + cell_w && x < width; ++x) {
      if (!(pixel_at(rgb, width, x, y) == background)) {
        ++count;
      }
    }
  }
  return count;
}

bool pump_frame(zordak::App& app, std::string& error) {
  SDL_Event event;
  while (SDL_PollEvent(&event) != 0) {
    if (!app.handle_event(event)) {
      error = "unexpected quit event";
      return false;
    }
  }
  if (!app.update(error)) {
    return false;
  }
  app.draw();
  app.present();
  return true;
}

void test_offscreen_unicode_rendering() {
  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.load_config = false;
  options.spawn_pty = false;
  std::string error;
  expect(app.init(options, error), "init unicode app");
  app.feed(
      "\x1b[2J\x1b[H"
      "caf\xC3\xA9"
      "\x1b[1;10H\xE4\xB8\xAD"
      "\x1b[2;1He\xCC\x81");
  expect(pump_frame(app, error), "render unicode frame");
  expect(app.terminal_text().find("caf\xC3\xA9") != std::string::npos,
         "terminal text contains Latin-1 bytes");
  expect(app.terminal_text().find("\xE4\xB8\xAD") != std::string::npos,
         "terminal text contains CJK bytes");
  expect(app.terminal_text().find("e\xCC\x81") != std::string::npos,
         "terminal text contains combining grapheme");

  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  expect(app.read_pixels(rgb, width, height, error), "read unicode pixels");
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  const Rgb background = pixel_at(rgb, width, 10 * cell_w + 2, 5 * cell_h + 2);
  expect(cell_ink(rgb, width, height, 3, 0, cell_w, cell_h, background) > 0,
         "Latin-1 glyph renders in its cell");
  expect(cell_ink(rgb, width, height, 9, 0, cell_w, cell_h, background) > 0,
         "wide/CJK fallback glyph renders in its cell");
  expect(cell_ink(rgb, width, height, 0, 1, cell_w, cell_h, background) > 0,
         "combining grapheme renders in its cell");

  // Repeated renders remain identical (no atlas corruption/re-rasterisation).
  std::vector<std::uint8_t> second;
  int second_w = 0;
  int second_h = 0;
  expect(pump_frame(app, error), "render second unicode frame");
  expect(app.read_pixels(second, second_w, second_h, error), "read second unicode pixels");
  expect(second == rgb, "repeated unicode frame renders identically");
  app.shutdown();
}

}  // namespace

int main() {
  test_glyph_cache_lookup_and_metrics();
  test_font_faces_and_fallback();
  test_glyph_cache_eviction_and_bounds();
  test_offscreen_unicode_rendering();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all glyph cache tests passed\n");
  return 0;
}
