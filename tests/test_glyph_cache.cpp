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
  expect(cache.atlas_pixels().size() == 256U * 256U, "atlas pixel buffer size");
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

void test_glyph_cache_eviction_and_bounds() {
  zordak::GlyphCache cache;
  std::string error;
  expect(cache.init(ZORDAK_TEST_FONT, 30, 128, error), "init small atlas cache");
  expect(cache.atlas_pixels().size() == 128U * 128U, "small atlas buffer bounded");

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
  expect(cache.atlas_pixels().size() == 128U * 128U, "atlas stays bounded after eviction");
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
  test_glyph_cache_eviction_and_bounds();
  test_offscreen_unicode_rendering();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all glyph cache tests passed\n");
  return 0;
}
