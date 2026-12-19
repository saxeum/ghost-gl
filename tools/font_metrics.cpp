// Headless font-quality metrics for zordak's rasterisation pipeline.
//
// Reports, for the shipped faces and a range of pixel sizes: per-face metrics,
// ink overflow past the cell box, atlas packing health (overlaps and neighbour
// gaps), summed glyph coverage, the FreeType loading-mode comparison behind the
// hinting policy (#52), the gap between the sRGB-space and linear-light blending
// of coverage (the bug fixed in #51), and what a cache costs when a frame's
// working set does not fit the atlas.
//
// The numbers this prints are the measurements the font-quality epic cites. It
// reads the pipeline through its public API and never mutates anything.
//
// Usage:
//   font_metrics [--font <path>] [--pixel-size N] [--sizes N,N,...]
//                [--atlas N] [--json <path>] [--quiet]

#include "font_quality.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

struct Options {
  std::string font;
  std::string bold;
  std::string italic;
  std::vector<int> sizes{12, 16, 20, 24, 30, 40};
  int atlas = 2048;
  std::string json_path;
  bool quiet = false;
};

const char* arg_value(int argc, char** argv, int& i) {
  if (i + 1 >= argc) return nullptr;
  return argv[++i];
}

/// Parses a whole integer, rejecting trailing junk rather than silently
/// truncating it the way atoi() does.
bool parse_int(const char* text, int& out) {
  if (text == nullptr || *text == '\0') return false;
  char* end = nullptr;
  errno = 0;
  const long value = std::strtol(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || value <= 0 || value > 1000000) return false;
  out = static_cast<int>(value);
  return true;
}

bool parse_options(int argc, char** argv, Options& opts) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--font") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return false;
      opts.font = v;
    } else if (arg == "--bold") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return false;
      opts.bold = v;
    } else if (arg == "--italic") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return false;
      opts.italic = v;
    } else if (arg == "--atlas") {
      const char* v = arg_value(argc, argv, i);
      if (!parse_int(v, opts.atlas)) {
        std::fprintf(stderr, "--atlas needs a positive integer\n");
        return false;
      }
    } else if (arg == "--json") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return false;
      opts.json_path = v;
    } else if (arg == "--quiet") {
      opts.quiet = true;
    } else if (arg == "--pixel-size") {
      int size = 0;
      if (!parse_int(arg_value(argc, argv, i), size)) {
        std::fprintf(stderr, "--pixel-size needs a positive integer\n");
        return false;
      }
      opts.sizes.assign(1, size);
    } else if (arg == "--sizes") {
      const char* v = arg_value(argc, argv, i);
      if (v == nullptr) return false;
      opts.sizes.clear();
      std::string text = v;
      std::size_t start = 0;
      while (start < text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::string piece = text.substr(start, comma - start);
        int size = 0;
        if (!parse_int(piece.c_str(), size)) {
          std::fprintf(stderr, "--sizes took a non-numeric entry: %s\n", piece.c_str());
          return false;
        }
        opts.sizes.push_back(size);
        if (comma == std::string::npos) break;
        start = comma + 1;
      }
    } else {
      std::fprintf(stderr, "unknown argument: %s\n", argv[i]);
      return false;
    }
  }
  return !opts.sizes.empty();
}

/// "…-Regular.ttf" -> "…-Bold.ttf", so the usual Nerd Font naming needs no flags.
std::string sibling(const std::string& path, const std::string& style) {
  const std::string needle = "Regular";
  const std::size_t at = path.rfind(needle);
  if (at == std::string::npos) return {};
  return path.substr(0, at) + style + path.substr(at + needle.size());
}

void print_face_table(const Options& opts) {
  const int px = opts.sizes.front();
  std::printf("== faces at %d px ==\n", px);
  const std::string bold = opts.bold.empty() ? sibling(opts.font, "Bold") : opts.bold;
  const std::string italic = opts.italic.empty() ? sibling(opts.font, "Italic") : opts.italic;
  const std::pair<const char*, const std::string*> faces[] = {
      {"Regular", &opts.font}, {"Bold", &bold}, {"Italic", &italic}};

  std::printf("%-10s %-8s %-8s %-8s %-8s %s\n", "face", "ascent", "line_h", "cell_w", "gap",
              "status");
  font_quality::FaceMetrics regular;
  bool have_regular = false;
  for (const auto& [name, path] : faces) {
    if (path->empty()) {
      std::printf("%-10s %-8s %-8s %-8s %-8s %s\n", name, "-", "-", "-", "-", "no path");
      continue;
    }
    std::string error;
    const font_quality::FaceMetrics m = font_quality::measure_face(*path, px, error);
    if (!m.ok) {
      std::printf("%-10s %-8s %-8s %-8s %-8s cannot load: %s\n", name, "-", "-", "-", "-",
                  error.c_str());
      continue;
    }
    if (!have_regular) {
      regular = m;
      have_regular = true;
      std::printf("%-10s %-8d %-8d %-8d %-8d %s\n", name, m.ascent, m.line_height, m.cell_width,
                  m.line_height - m.ascent, "(grid baseline)");
      continue;
    }
    // The grid pitch comes from the Regular face, so any divergence here means
    // this style will sit off the grid. See issue #53.
    std::string status = "consistent";
    if (m.line_height != regular.line_height || m.ascent != regular.ascent) {
      status = "DIVERGES from Regular: line_h " +
               std::to_string(m.line_height - regular.line_height) + ", ascent " +
               std::to_string(m.ascent - regular.ascent) + " (see issue #53)";
    } else if (m.cell_width != regular.cell_width) {
      status = "cell width differs by " + std::to_string(m.cell_width - regular.cell_width);
    }
    std::printf("%-10s %-8d %-8d %-8d %-8d %s\n", name, m.ascent, m.line_height, m.cell_width,
                m.line_height - m.ascent, status.c_str());
  }
}

void print_gamma() {
  std::printf("\n== coverage blending: sRGB space vs linear light ==\n");
  std::printf(
      "(the renderer blends in linear light on an sRGB framebuffer since #51; the sRGB-space\n"
      " column is the value it produced before, and the gap is what the fix removed)\n");
  int at = 0;
  const double worst = font_quality::blending_space_gap(242, 18, at);
  std::printf("fg=242 bg=18 over R: spaces differ by up to %.1f/255 (%.1f%%) at coverage=%d\n",
              worst, worst / 255.0 * 100.0, at);
  std::printf("%-10s %-14s %-14s %s\n", "coverage", "sRGB-space", "linear-space", "delta");
  for (const font_quality::GammaSample& s : font_quality::gamma_table(242, 18)) {
    std::printf("%-10d %-14.1f %-14.1f %.1f\n", s.coverage, s.srgb_channel, s.linear_channel,
                s.delta());
  }
}

void print_hinting(const Options& opts) {
  std::printf("\n== FreeType loading modes over printable ASCII (issue #52) ==\n");
  std::printf(
      "(ink = pixels with any coverage; mean/ink = average coverage on those pixels; soft%% =\n"
      " share that is partial coverage; the chosen policy is TARGET_NORMAL, see src/text.cpp)\n");
  std::printf("%-6s %-19s %9s %10s %8s %8s\n", "px", "mode", "ink", "mean/ink", "soft%", "maxdim");
  for (int px : opts.sizes) {
    for (const font_quality::HintMode& mode : font_quality::kHintModes) {
      std::string error;
      const font_quality::HintStats st =
          font_quality::measure_hint_mode(opts.font, px, mode, error);
      if (!st.ok) {
        std::printf("%-6d %-19s  failed: %s\n", px, std::string(mode.name).c_str(), error.c_str());
        continue;
      }
      char maxdim[16];
      std::snprintf(maxdim, sizeof(maxdim), "%dx%d", st.max_width, st.max_height);
      std::printf("%-6d %-19s %9llu %10.1f %7.1f%% %8s\n", px, std::string(mode.name).c_str(),
                  static_cast<unsigned long long>(st.ink_pixels), st.mean_coverage(),
                  st.soft_fraction() * 100.0, maxdim);
    }
    std::printf("\n");
  }
}

void print_interpreter(const Options& opts) {
  std::printf("\n== TrueType interpreter versions over printable ASCII ==\n");
  std::printf(
      "(solid%% = share of ink pixels that are fully solid, higher is crisper and needs no\n"
      " weight normalisation; partial%% = the grey fuzz that remains; edge = mean coverage\n"
      " delta across ink boundaries, kept for reference since it flatters v35 for being\n"
      " bolder. The policy uses v35 at or below %d px raster, v40 above; see src/text.cpp)\n",
      80);
  std::printf("%-6s %-10s %8s %9s %10s %9s %8s\n", "px", "version", "solid%", "partial%",
              "mean/ink", "edge", "note");
  for (int px : opts.sizes) {
    const auto chosen = static_cast<FT_UInt>(zordak::GlyphCache::interpreter_version_for_size(px));
    for (FT_UInt version : font_quality::kInterpreterVersions) {
      std::string error;
      const font_quality::InterpreterStats st =
          font_quality::measure_interpreter_version(opts.font, px, version, error);
      if (!st.ok) {
        std::printf("%-6d v%-9u  %s\n", px, version, error.c_str());
        continue;
      }
      std::printf("%-6d v%-9u %7.1f%% %8.1f%% %10.1f %8.3f %8s\n", px, version,
                  st.solid_fraction * 100.0, st.partial_fraction * 100.0, st.mean_coverage,
                  st.edge_gradient, version == chosen ? "chosen" : "");
    }
    std::printf("\n");
  }
}

void print_overflow(const Options& opts) {
  std::printf("\n== ink overflow past the cell box at %d px ==\n", opts.sizes.front());
  zordak::GlyphCache cache;
  std::string error;
  if (!cache.init(font_quality::regular_only(opts.font), opts.sizes.front(), opts.atlas, error)) {
    std::printf("  init failed: %s\n", error.c_str());
    return;
  }
  const int cw = cache.cell_width();
  const int lh = cache.line_height();
  const int asc = cache.ascent();
  std::printf("cell %dx%d, ascent %d\n", cw, lh, asc);
  std::printf("%-16s %6s %6s %6s %6s %6s  %s\n", "class", "n", "right", "left", "below", "above",
              "worst");
  for (const font_quality::CodepointRange& range : font_quality::kRanges) {
    const std::vector<font_quality::GlyphBox> boxes = font_quality::rasterize_range(cache, range);
    font_quality::Overflow total;
    std::uint32_t worst_cp = 0;
    int n = 0;
    for (const font_quality::GlyphBox& box : boxes) {
      if (!box.has_ink()) continue;
      ++n;
      const font_quality::Overflow o = font_quality::overflow_of(box, cw, lh, asc);
      if (o.worst() > total.worst()) {
        total = o;
        worst_cp = box.codepoint;
      }
    }
    char worst_label[16] = "-";
    if (worst_cp != 0) std::snprintf(worst_label, sizeof(worst_label), "U+%04X", worst_cp);
    const std::string name(range.name);
    std::printf("%-16s %6d %6d %6d %6d %6d  %s\n", name.c_str(), n, total.right, total.left,
                total.below, total.above, worst_label);
  }
}

void print_packing(const Options& opts) {
  std::printf("\n== atlas packing health ==\n");
  zordak::GlyphCache cache;
  std::string error;
  if (!cache.init(font_quality::regular_only(opts.font), opts.sizes.front(), opts.atlas, error)) {
    std::printf("  init failed: %s\n", error.c_str());
    return;
  }
  std::vector<font_quality::GlyphBox> all;
  std::size_t glyphs = 0;
  std::uint64_t coverage = 0;
  for (const font_quality::CodepointRange& range : font_quality::kRanges) {
    const std::vector<font_quality::GlyphBox> boxes = font_quality::rasterize_range(cache, range);
    for (const font_quality::GlyphBox& box : boxes) {
      ++glyphs;
      coverage += font_quality::glyph_coverage(cache, box);
      all.push_back(box);
    }
  }
  std::printf("atlas %dx%d (%zu packed glyphs)\n", cache.atlas_width(), cache.atlas_height(),
              glyphs);
  std::printf("overlapping glyph pairs: %zu (0 expected: the packer's pad exceeds any overhang)\n",
              font_quality::count_atlas_overlaps(all));
  std::printf("total summed coverage: %llu\n", static_cast<unsigned long long>(coverage));
}

void print_cache_cost(const Options& opts) {
  std::printf("\n== cache cost under a mixed-glyph workload ==\n");
  const std::vector<std::uint32_t> workload = font_quality::mixed_workload(6400);
  for (const int atlas : {2048, 512}) {
    const font_quality::CacheRun run = font_quality::run_cache_workload(
        font_quality::regular_only(opts.font), opts.sizes.front(), atlas, workload);
    std::printf(
        "atlas %4d: cold %7.2f ms  warm %6.3f ms  held %5zu  rasterized %6zu  evictions %6zu\n",
        atlas, run.first_frame_ms, run.repeat_frame_ms, run.glyphs_held, run.rasterized,
        run.evictions);
  }
  std::printf(
      "warm cost far above the cold cost means the atlas cannot hold one frame's working\n");
  std::printf("set, so every frame re-rasterises from scratch.\n");
}

void write_json(const Options& opts) {
  std::string error;
  const font_quality::FaceMetrics m =
      font_quality::measure_face(opts.font, opts.sizes.front(), error);
  int at = 0;
  const double worst = font_quality::blending_space_gap(242, 18, at);
  const font_quality::CacheRun run =
      font_quality::run_cache_workload(font_quality::regular_only(opts.font), opts.sizes.front(),
                                       2048, font_quality::mixed_workload(6400));

  std::ofstream out(opts.json_path);
  if (!out) {
    std::fprintf(stderr, "cannot write %s\n", opts.json_path.c_str());
    return;
  }
  out << R"({)" << '\n';
  out << R"(  "font": ")" << opts.font << R"(",)" << '\n';
  out << R"(  "pixel_size": )" << opts.sizes.front() << R"(,)" << '\n';
  out << R"(  "metrics": {"ascent": )" << m.ascent << R"(, "line_height": )" << m.line_height
      << R"(, "cell_width": )" << m.cell_width << R"(},)" << '\n';
  // The hinting-policy comparison, machine-readable: the chosen mode first, then
  // the alternatives, so a caller can diff one loading choice against the rest.
  out << R"(  "hinting": [)" << '\n';
  for (const font_quality::HintMode& mode : font_quality::kHintModes) {
    std::string hint_error;
    const font_quality::HintStats st =
        font_quality::measure_hint_mode(opts.font, opts.sizes.front(), mode, hint_error);
    out << R"(    {"mode": ")" << mode.name << R"(", "ink_pixels": )" << st.ink_pixels
        << R"(, "mean_coverage": )" << st.mean_coverage() << R"(, "soft_fraction": )"
        << st.soft_fraction() << R"(},)" << '\n';
  }
  out << R"(  ],)" << '\n';
  // Interpreter-version comparison, machine-readable: the edge gradient at each
  // version and the chosen version for this size.
  out << R"(  "interpreter_chosen": )"
      << zordak::GlyphCache::interpreter_version_for_size(opts.sizes.front()) << R"(,)" << '\n';
  out << R"(  "interpreter": [)" << '\n';
  for (FT_UInt version : font_quality::kInterpreterVersions) {
    std::string interp_error;
    const font_quality::InterpreterStats st = font_quality::measure_interpreter_version(
        opts.font, opts.sizes.front(), version, interp_error);
    out << R"(    {"version": )" << version << R"(, "solid_fraction": )" << st.solid_fraction
        << R"(, "partial_fraction": )" << st.partial_fraction << R"(, "mean_coverage": )"
        << st.mean_coverage << R"(, "edge_gradient": )" << st.edge_gradient << R"(},)" << '\n';
  }
  out << R"(  ],)" << '\n';
  out << R"(  "sRGB_vs_linear_gap_255": )" << worst << R"(,)" << '\n';
  out << R"(  "sRGB_vs_linear_gap_at_coverage": )" << at << R"(,)" << '\n';
  out << R"(  "cache_2048": {"cold_ms": )" << run.first_frame_ms << R"(, "warm_ms": )"
      << run.repeat_frame_ms << R"(, "held": )" << run.glyphs_held << R"(, "rasterized": )"
      << run.rasterized << R"(, "evictions": )" << run.evictions << R"(})" << '\n';
  out << R"(})" << '\n';
  std::printf("\nwrote %s\n", opts.json_path.c_str());
}

}  // namespace

int main(int argc, char** argv) {
  Options opts;
  opts.font = "assets/MonofurNerdFontMono-Regular.ttf";
  if (!parse_options(argc, argv, opts)) {
    std::fprintf(stderr,
                 "usage: %s [--font PATH] [--pixel-size N | --sizes N,N,...] [--atlas N]\n"
                 "          [--json PATH] [--quiet]\n",
                 argc > 0 ? argv[0] : "font_metrics");
    return 2;
  }
  if (!opts.quiet) {
    std::printf("zordak font metrics — font=%s\n\n", opts.font.c_str());
    print_face_table(opts);
    print_gamma();
    print_hinting(opts);
    print_interpreter(opts);
    print_overflow(opts);
    print_packing(opts);
    print_cache_cost(opts);
  }
  if (!opts.json_path.empty()) write_json(opts);
  return 0;
}
