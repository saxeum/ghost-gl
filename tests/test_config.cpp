#include "app.hpp"
#include "config.hpp"

#include <SDL.h>

#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

void expect_color(zordak::Color actual, zordak::Color expected, const char* what) {
  if (!(actual == expected)) {
    std::fprintf(stderr, "FAIL %s: expected (%d,%d,%d), got (%d,%d,%d)\n", what, expected.r,
                 expected.g, expected.b, actual.r, actual.g, actual.b);
    ++failures;
  }
}

void test_parse_config_text() {
  zordak::AppConfig config;
  std::string error;
  expect(
      zordak::parse_config_text("# zordak config\n[theme]\nfg = \"#c0caf5\" # tokyonight storm fg\n"
                                "bg = '#24283b'\n",
                                config, error),
      "parse tokyonight storm theme");
  expect(config.loaded, "config marked loaded");
  expect(config.theme.foreground.has_value(), "fg parsed");
  expect(config.theme.background.has_value(), "bg parsed");
  if (config.theme.foreground.has_value()) {
    expect_color(*config.theme.foreground, zordak::Color{0xc0, 0xca, 0xf5}, "fg color");
  }
  if (config.theme.background.has_value()) {
    expect_color(*config.theme.background, zordak::Color{0x24, 0x28, 0x3b}, "bg color");
  }

  zordak::AppConfig ignored;
  expect(zordak::parse_config_text(
             "[other]\nfoo = \"bar\"\n[theme]\nfg = \"#112233\"\nunknown = \"ignored\"\n", ignored,
             error),
         "unknown sections/keys ignored");
  expect(ignored.theme.foreground.has_value(), "known key still parsed");
  if (ignored.theme.foreground.has_value()) {
    expect_color(*ignored.theme.foreground, zordak::Color{0x11, 0x22, 0x33}, "known key color");
  }
  expect(!ignored.theme.background.has_value(), "missing bg remains unset");

  zordak::AppConfig bad;
  std::string bad_error;
  expect(!zordak::parse_config_text("[theme]\nfg = \"#12345\"\n", bad, bad_error),
         "short hex color rejected");
  expect(bad_error.find("line 2") != std::string::npos, "error includes line number");
  bad_error.clear();
  expect(!zordak::parse_config_text("[theme]\nfg = #c0caf5\n", bad, bad_error),
         "unquoted color rejected");
  bad_error.clear();
  expect(!zordak::parse_config_text("not a config line\n", bad, bad_error),
         "malformed line rejected");
  bad_error.clear();
  expect(!zordak::parse_config_text("[theme\nfg = \"#112233\"\n", bad, bad_error),
         "malformed section rejected");
  bad_error.clear();
  expect(!zordak::parse_config_text("[theme]\nfg = \"#112233\n", bad, bad_error),
         "unterminated string rejected");
}

std::string temp_dir_path(const char* name) {
  return (std::filesystem::temp_directory_path() /
          ("zordak-" + std::string(name) + "-" + std::to_string(getpid())))
      .string();
}

void test_missing_and_invalid_files() {
  const std::string missing = temp_dir_path("missing") + "/config.toml";
  zordak::AppConfig config;
  std::string error;
  expect(zordak::load_config_file(missing, config, error), "missing config file is not an error");
  expect(!config.loaded && !config.theme.foreground && !config.theme.background,
         "missing config has no colors");

  const std::string dir = temp_dir_path("badfile");
  std::filesystem::create_directories(dir);
  const std::string path = dir + "/config.toml";
  {
    std::ofstream out(path);
    out << "[theme]\nbg = \"not-a-color\"\n";
  }
  zordak::AppConfig bad;
  std::string bad_error;
  expect(!zordak::load_config_file(path, bad, bad_error), "invalid config file rejected");
  expect(!bad_error.empty() && bad_error.find(path) != std::string::npos, "file error names path");
  std::filesystem::remove_all(dir);
}

void test_default_config_path() {
  const char* old_xdg = std::getenv("XDG_CONFIG_HOME");
  const char* old_home = std::getenv("HOME");
  const std::string saved_xdg = old_xdg != nullptr ? old_xdg : "";
  const std::string saved_home = old_home != nullptr ? old_home : "";
  const bool had_xdg = old_xdg != nullptr;
  const bool had_home = old_home != nullptr;

  setenv("XDG_CONFIG_HOME", "/tmp/zordak-xdg", 1);
  expect(zordak::default_config_path() == "/tmp/zordak-xdg/zordak/config.toml",
         "XDG_CONFIG_HOME config path");
  unsetenv("XDG_CONFIG_HOME");
  setenv("HOME", "/tmp/zordak-home", 1);
  expect(zordak::default_config_path() == "/tmp/zordak-home/.config/zordak/config.toml",
         "HOME config path");

  if (had_xdg) {
    setenv("XDG_CONFIG_HOME", saved_xdg.c_str(), 1);
  } else {
    unsetenv("XDG_CONFIG_HOME");
  }
  if (had_home) {
    setenv("HOME", saved_home.c_str(), 1);
  } else {
    unsetenv("HOME");
  }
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

void test_app_theme_from_config_file() {
  const std::string dir = temp_dir_path("theme");
  std::filesystem::create_directories(dir);
  const std::string path = dir + "/config.toml";
  {
    std::ofstream out(path);
    out << "[theme]\nfg = \"#c0caf5\"\nbg = \"#24283b\"\n";
  }

  zordak::App app;
  zordak::AppOptions options;
  options.window_width = 800;
  options.window_height = 600;
  options.log_events = false;
  options.spawn_pty = false;
  options.load_config = true;
  options.config_path = path;
  std::string error;
  expect(app.init(options, error), "init themed app");
  if (!error.empty()) {
    std::fprintf(stderr, "themed app error: %s\n", error.c_str());
  }
  app.feed("\x1b[2J\x1b[H\x1b[6;10H");
  expect(pump_frame(app, error), "render themed app");
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  expect(app.read_pixels(rgb, width, height, error), "read themed pixels");
  const int cell_w = app.cell_width();
  const int cell_h = app.cell_height();
  const Rgb background = pixel_at(rgb, width, 2, 2);
  expect(background == Rgb{0x24, 0x28, 0x3b}, "rendered background is tokyonight storm bg");
  const Rgb cursor = pixel_at(rgb, width, app.cursor_col() * cell_w + cell_w / 2,
                              app.cursor_row() * cell_h + cell_h / 2);
  expect(cursor == Rgb{0xc0, 0xca, 0xf5}, "cursor uses themed foreground color");
  app.shutdown();

  // Invalid config warns but leaves default colors.
  const std::string bad_path = dir + "/bad.toml";
  {
    std::ofstream out(bad_path);
    out << "[theme]\nfg = \"oops\"\n";
  }
  zordak::App fallback;
  zordak::AppOptions fallback_options;
  fallback_options.window_width = 800;
  fallback_options.window_height = 600;
  fallback_options.log_events = false;
  fallback_options.spawn_pty = false;
  fallback_options.load_config = true;
  fallback_options.config_path = bad_path;
  std::string fallback_error;
  expect(fallback.init(fallback_options, fallback_error), "invalid config does not prevent init");
  fallback.feed("\x1b[2J\x1b[H\x1b[6;10H");
  expect(pump_frame(fallback, fallback_error), "render fallback app");
  expect(fallback.read_pixels(rgb, width, height, fallback_error), "read fallback pixels");
  expect(pixel_at(rgb, width, 2, 2) == Rgb{0, 0, 0}, "invalid config keeps default background");
  fallback.shutdown();

  std::filesystem::remove_all(dir);
}

}  // namespace

int main() {
  test_parse_config_text();
  test_missing_and_invalid_files();
  test_default_config_path();
  test_app_theme_from_config_file();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all config tests passed\n");
  return 0;
}
