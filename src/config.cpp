#include "config.hpp"

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace zordak {
namespace {

std::string_view trim(std::string_view text) {
  std::size_t start = 0;
  while (start < text.size() &&
         (text[start] == ' ' || text[start] == '\t' || text[start] == '\r')) {
    ++start;
  }
  std::size_t end = text.size();
  while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) {
    --end;
  }
  return text.substr(start, end - start);
}

std::string_view strip_comment(std::string_view line) {
  char quote = '\0';
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char ch = line[i];
    if (quote != '\0') {
      if (ch == '\\' && quote == '"' && i + 1 < line.size()) {
        ++i;
      } else if (ch == quote) {
        quote = '\0';
      }
    } else if (ch == '"' || ch == '\'') {
      quote = ch;
    } else if (ch == '#') {
      return line.substr(0, i);
    }
  }
  return line;
}

int hex_digit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

bool parse_color(std::string_view text, Color& out, std::string& error) {
  text = trim(text);
  if (text.size() == 1 && (text[0] == '"' || text[0] == '\'')) {
    error = "unterminated string";
    return false;
  }
  if (text.size() < 2) {
    error = "color must be a quoted hex string like \"#c0caf5\"";
    return false;
  }
  const char quote = text.front();
  if ((quote != '"' && quote != '\'') || text.back() != quote) {
    error = "color must be a quoted hex string like \"#c0caf5\"";
    return false;
  }
  text = text.substr(1, text.size() - 2);
  if (!text.empty() && text.front() == '#') {
    text.remove_prefix(1);
  }
  if (text.size() != 6) {
    error = "color must have 6 hex digits like \"#c0caf5\"";
    return false;
  }
  int digits[6];
  for (std::size_t i = 0; i < 6; ++i) {
    digits[i] = hex_digit(text[i]);
    if (digits[i] < 0) {
      error = "invalid hex color";
      return false;
    }
  }
  out.r = static_cast<std::uint8_t>(digits[0] * 16 + digits[1]);
  out.g = static_cast<std::uint8_t>(digits[2] * 16 + digits[3]);
  out.b = static_cast<std::uint8_t>(digits[4] * 16 + digits[5]);
  return true;
}

}  // namespace

std::string default_config_path() {
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg != nullptr && xdg[0] != '\0') {
    return std::string(xdg) + "/zordak/config.toml";
  }
  const char* home = std::getenv("HOME");
  if (home != nullptr && home[0] != '\0') {
    return std::string(home) + "/.config/zordak/config.toml";
  }
  return "config.toml";
}

bool parse_config_text(std::string_view text, AppConfig& config, std::string& error) {
  AppConfig next;
  std::string section;
  int line_number = 0;
  for (std::size_t start = 0; start <= text.size();) {
    ++line_number;
    const std::size_t newline = text.find('\n', start);
    const std::size_t end = newline == std::string_view::npos ? text.size() : newline;
    const std::string_view raw_line = text.substr(start, end - start);
    const std::string_view line = trim(strip_comment(raw_line));
    if (!line.empty()) {
      if (line.front() == '[') {
        if (line.back() != ']' || line.size() < 2) {
          error = "line " + std::to_string(line_number) + ": invalid section header";
          return false;
        }
        section = std::string(trim(line.substr(1, line.size() - 2)));
        if (section.empty()) {
          error = "line " + std::to_string(line_number) + ": empty section name";
          return false;
        }
      } else {
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
          error = "line " + std::to_string(line_number) + ": expected key = value";
          return false;
        }
        const std::string_view key = trim(line.substr(0, equals));
        const std::string_view value = trim(line.substr(equals + 1));
        if (key.empty() || value.empty()) {
          error = "line " + std::to_string(line_number) + ": empty key or value";
          return false;
        }
        if (section == "theme" && (key == "fg" || key == "bg")) {
          Color color;
          std::string color_error;
          if (!parse_color(value, color, color_error)) {
            error = "line " + std::to_string(line_number) + ": " + color_error;
            return false;
          }
          if (key == "fg") {
            next.theme.foreground = color;
          } else {
            next.theme.background = color;
          }
        }
        // Unknown keys/sections are ignored for forward compatibility.
      }
    }
    if (newline == std::string_view::npos) {
      break;
    }
    start = newline + 1;
  }
  next.loaded = true;
  config = next;
  return true;
}

bool load_config_file(const std::string& path, AppConfig& config, std::string& error) {
  config = AppConfig{};
  std::error_code ec;
  if (!std::filesystem::exists(path, ec)) {
    return true;
  }
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    error = "cannot read config file: " + path;
    return false;
  }
  std::ostringstream buffer;
  buffer << file.rdbuf();
  std::string parse_error;
  if (!parse_config_text(buffer.str(), config, parse_error)) {
    error = path + ": " + parse_error;
    return false;
  }
  return true;
}

}  // namespace zordak
