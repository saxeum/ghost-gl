// On-demand golden comparison for glyph rasterisation.
//
// Records per-glyph coverage and geometry for a fixed set of codepoints, in a
// text format that diffs well. Two modes:
//
//   --write <file>   record the current pipeline's output
//   --check <file>   compare against a recording, reporting per-glyph deltas
//
// Deliberately a coverage recording rather than a framebuffer screenshot:
// framebuffer goldens vary across GPU drivers, whereas FreeType coverage is
// driver-independent. Geometry (box, advance, offsets) is compared exactly;
// coverage is compared within a tolerance, because a FreeType or hinting change
// is expected to move it slightly and that should be a visible delta, not a
// red build. This tool is not part of `make test`.

#include "font_quality.hpp"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kPixelSize = 30;
constexpr int kTolerance = 64;  // per-glyph summed-coverage tolerance

struct Record {
  int width = 0;
  int height = 0;
  int left = 0;
  int top = 0;
  int advance = 0;
  std::uint64_t coverage = 0;
};

const char* arg_value(int argc, char** argv, int& i) { return i + 1 < argc ? argv[++i] : nullptr; }

/// Parses a whole integer, rejecting trailing junk rather than truncating.
bool parse_int(const char* text, int& out) {
  if (text == nullptr || *text == '\0') return false;
  char* end = nullptr;
  errno = 0;
  const long value = std::strtol(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || value <= 0 || value > 1000000) return false;
  out = static_cast<int>(value);
  return true;
}

std::map<std::uint32_t, Record> record(const std::string& font, int atlas) {
  std::map<std::uint32_t, Record> out;
  zordak::GlyphCache cache;
  std::string error;
  if (!cache.init(font_quality::regular_only(font), kPixelSize, atlas, error)) {
    // Report rather than returning an empty map: an unloadable font otherwise
    // looks like "every glyph is missing" and sends the reader hunting for a
    // rasterisation regression that does not exist.
    std::fprintf(stderr, "cannot load font %s: %s\n", font.c_str(),
                 error.empty() ? "unknown error" : error.c_str());
    return out;
  }
  for (const font_quality::CodepointRange& range : font_quality::kRanges) {
    for (const font_quality::GlyphBox& box : font_quality::rasterize_range(cache, range)) {
      if (!box.has_ink()) continue;
      Record r;
      r.width = box.width;
      r.height = box.height;
      r.left = box.left;
      r.top = box.top;
      r.advance = box.advance;
      r.coverage = font_quality::glyph_coverage(cache, box);
      out[box.codepoint] = r;
    }
  }
  return out;
}

int write_golden(const std::string& font, int atlas, const std::string& path) {
  const std::map<std::uint32_t, Record> rec = record(font, atlas);
  if (rec.empty()) return 2;
  std::ofstream out(path);
  if (!out) {
    std::fprintf(stderr, "cannot write %s\n", path.c_str());
    return 1;
  }
  out << "# zordak font coverage golden\n";
  out << "# font=" << font << "\n";
  out << "# pixel_size=" << kPixelSize << "\n";
  out << "# columns: codepoint width height left top advance coverage\n";
  for (const auto& [cp, r] : rec) {
    char line[128];
    std::snprintf(line, sizeof(line), "U+%04X %d %d %d %d %d %llu\n", cp, r.width, r.height, r.left,
                  r.top, r.advance, static_cast<unsigned long long>(r.coverage));
    out << line;
  }
  std::printf("wrote %zu glyph records to %s\n", rec.size(), path.c_str());
  return 0;
}

int check_golden(const std::string& font, int atlas, const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    std::fprintf(stderr, "cannot read %s\n", path.c_str());
    return 1;
  }
  std::map<std::uint32_t, Record> expected;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    // First token is "U+XXXX"; the codepoint lives inside it.
    std::istringstream stream(line);
    std::string tag;
    Record r;
    unsigned long long cov = 0;
    stream >> tag;
    if (tag.size() < 3 || tag[0] != 'U' || tag[1] != '+') continue;
    unsigned cp = 0;
    {
      std::istringstream hex_stream(tag.substr(2));
      hex_stream >> std::hex >> cp;
      if (!hex_stream) continue;
    }
    stream >> r.width >> r.height >> r.left >> r.top >> r.advance >> cov;
    if (!stream) continue;
    r.coverage = cov;
    expected[cp] = r;
  }

  const std::map<std::uint32_t, Record> actual = record(font, atlas);
  if (actual.empty()) {
    std::fprintf(stderr, "no glyphs rasterised from %s — refusing to compare\n", font.c_str());
    return 2;
  }
  int geometry_diffs = 0;
  int coverage_diffs = 0;
  std::uint64_t worst_delta = 0;
  std::uint32_t worst_cp = 0;
  for (const auto& [cp, want] : expected) {
    const auto it = actual.find(cp);
    if (it == actual.end()) {
      std::printf("missing glyph U+%04X\n", cp);
      ++geometry_diffs;
      continue;
    }
    const Record& got = it->second;
    if (got.width != want.width || got.height != want.height || got.left != want.left ||
        got.top != want.top || got.advance != want.advance) {
      std::printf("U+%04X geometry: box %dx%d@(%d,%d) adv %d -> %dx%d@(%d,%d) adv %d\n", cp,
                  want.width, want.height, want.left, want.top, want.advance, got.width, got.height,
                  got.left, got.top, got.advance);
      ++geometry_diffs;
    }
    const std::uint64_t delta =
        got.coverage > want.coverage ? got.coverage - want.coverage : want.coverage - got.coverage;
    if (delta > worst_delta) {
      worst_delta = delta;
      worst_cp = cp;
    }
    if (delta > static_cast<std::uint64_t>(kTolerance)) {
      ++coverage_diffs;
      if (coverage_diffs <= 10) {
        std::printf("U+%04X coverage: %llu -> %llu (delta %llu)\n", cp,
                    static_cast<unsigned long long>(want.coverage),
                    static_cast<unsigned long long>(got.coverage),
                    static_cast<unsigned long long>(delta));
      }
    }
  }
  std::printf("\n%zu expected glyphs, %d geometry diff(s), %d coverage diff(s) over tolerance %d\n",
              expected.size(), geometry_diffs, coverage_diffs, kTolerance);
  std::printf("worst coverage delta %llu at U+%04X\n", static_cast<unsigned long long>(worst_delta),
              worst_cp);
  return (geometry_diffs == 0 && coverage_diffs == 0) ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::string font = "assets/MonofurNerdFontMono-Regular.ttf";
  std::string write_path;
  std::string check_path;
  int atlas = 2048;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--font") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return 2;
      font = v;
    } else if (arg == "--atlas") {
      if (!parse_int(arg_value(argc, argv, i), atlas)) {
        std::fprintf(stderr, "--atlas needs a positive integer\n");
        return 2;
      }
    } else if (arg == "--write") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return 2;
      write_path = v;
    } else if (arg == "--check") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return 2;
      check_path = v;
    } else {
      std::fprintf(stderr, "unknown argument: %s\n", argv[i]);
      return 2;
    }
  }
  if (!write_path.empty()) return write_golden(font, atlas, write_path);
  if (!check_path.empty()) return check_golden(font, atlas, check_path);
  std::fprintf(stderr, "usage: %s [--font PATH] [--atlas N] (--write PATH | --check PATH)\n",
               argc > 0 ? argv[0] : "font_quality_golden");
  return 2;
}
