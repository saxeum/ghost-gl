#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "zordak/terminal.hpp"

namespace zordak {

struct ThemeConfig {
  std::optional<Color> foreground;
  std::optional<Color> background;
};

struct AppConfig {
  ThemeConfig theme;
  bool loaded = false;
};

/// Path to the user config: $XDG_CONFIG_HOME/zordak/config.toml, falling back
/// to ~/.config/zordak/config.toml.
[[nodiscard]] std::string default_config_path();

/// Parses the minimal TOML subset used by config.toml (currently [theme] with
/// fg/bg hex strings). Unknown sections/keys are ignored.
[[nodiscard]] bool parse_config_text(std::string_view text, AppConfig& config, std::string& error);

/// Loads a config file. A missing file succeeds with `config.loaded = false`.
[[nodiscard]] bool load_config_file(const std::string& path, AppConfig& config, std::string& error);

}  // namespace zordak
