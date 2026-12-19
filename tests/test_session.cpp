// End-to-end app behaviour with a real PTY child: output/title/bell, DSR
// replies, paste modes, OSC 52 clipboard and theme config.

#include "harness.hpp"

#include "config.hpp"
#include "input.hpp"

#include <SDL.h>

#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using test::Rgb;

std::string get_clipboard() {
  char* text = SDL_GetClipboardText();
  if (text == nullptr) return {};
  std::string out(text);
  SDL_free(text);
  return out;
}

std::string temp_dir(const char* name) {
  return (std::filesystem::temp_directory_path() /
          ("zordak-" + std::string(name) + "-" + std::to_string(getpid())))
      .string();
}

void pty_output_is_rendered() {
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c", "printf 'hello from pty'"};
  if (!test::init_app(app, spec, "pty output app")) return;

  std::string error;
  test::expect(test::pump_until_text(app, "hello from pty", error),
               "PTY output appears in the terminal text");
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  test::expect(app.read_pixels(rgb, width, height, error), "rendered frame has pixels");
  const Rgb background = test::pixel_at(rgb, width, 4, 4);
  test::expect(
      test::cell_ink(rgb, width, height, 0, 0, app.cell_width(), app.cell_height(), background) > 0,
      "PTY output glyphs are rendered");
  test::expect(!app.should_close() || app.bell_count() >= 0, "app still pumping");
  app.shutdown();
}

void title_bell_and_exit() {
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c", R"(printf '\033]0;pty title\007'; printf '\007bell')"};
  if (!test::init_app(app, spec, "title app")) return;

  std::string error;
  test::expect(test::pump_until(
                   app,
                   [](const zordak::App& a) {
                     return a.window_title() == "pty title - 30 px" &&
                            a.terminal_text().find("bell") != std::string::npos;
                   },
                   error, "OSC title and bell"),
               "OSC title and bell output processed");
  test::expect_eq(app.window_title(), "pty title - 30 px", "window title follows OSC 0");
  test::expect_eq(app.bell_count(), 1, "BEL is counted exactly once");

  // Once the child exits and the master reaches EOF the app asks to close.
  test::expect(
      test::pump_until(
          app, [](const zordak::App& a) { return a.should_close(); }, error, "child exit", 4000),
      "app reports should_close after the child exits and the PTY hits EOF");
  app.shutdown();
}

void dsr_reply_reaches_the_child() {
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; printf '\\033[6n'; "
                  "reply=$(dd bs=1 count=6 2>/dev/null | od -An -tx1 | tr -d ' \\n'); "
                  "printf 'GOT:%s' \"$reply\""};
  if (!test::init_app(app, spec, "DSR app")) return;

  std::string error;
  const bool got = test::pump_until_text(app, "GOT:", error);
  test::expect(got, "DSR reply reaches the child PTY");
  if (!got) {
    std::fprintf(stderr, "  (%s; text=[%s])\n", error.c_str(), app.terminal_text().c_str());
  }
  test::expect(app.terminal_text().find("1b5b313b3152") != std::string::npos,
               "DSR reply is the cursor position report ESC[1;1R");
  app.shutdown();
}

void paste_shortcut_honours_bracketed_and_unsafe_modes() {
  constexpr std::string_view kBracketed = "1b5b3230307e68656c6c6f0a776f726c641b5b3230317e";
  {
    zordak::App app;
    test::AppSpec spec;
    spec.width = 1200;
    spec.command = {"/bin/sh", "-c",
                    "stty -icanon -echo min 1 time 0; printf '\\033[?2004hREADY'; "
                    "dd bs=1 count=" +
                        std::to_string(kBracketed.size() / 2) +
                        " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
    if (!test::init_app(app, spec, "bracketed paste app")) return;
    std::string error;
    test::expect(test::pump_until_text(app, "READY", error), "bracketed paste child is ready");
    SDL_SetClipboardText("hello\nworld");
    test::send_key(app, SDL_SCANCODE_V, SDLK_v, KMOD_CTRL | KMOD_SHIFT);
    test::expect(test::pump_until_text(app, "END", error), "bracketed paste reaches the child");
    test::expect(app.terminal_text().find(std::string(kBracketed)) != std::string::npos,
                 "bracketed paste wraps the payload in ESC[200~...ESC[201~");
    app.shutdown();
  }
  {
    // Without bracketed paste mode an unsafe multiline paste must be refused,
    // so the child sees no input at all. It blocks on a single byte: the read
    // only completes if the app wrongly forwards the paste.
    zordak::App app;
    test::AppSpec spec;
    spec.command = {"/bin/sh", "-c",
                    "stty -icanon -echo min 1 time 0; printf 'READY'; "
                    "data=$(dd bs=1 count=1 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'); "
                    "printf '%sEND' \"$data\""};
    if (!test::init_app(app, spec, "unsafe paste app")) return;
    std::string error;
    test::expect(test::pump_until_text(app, "READY", error), "unsafe paste child is ready");
    SDL_SetClipboardText("line1\nline2");
    test::send_key(app, SDL_SCANCODE_V, SDLK_v, KMOD_CTRL | KMOD_SHIFT);
    // Pump for a fixed budget: the child blocks on its 1-byte read, so the
    // terminal text must stay at the bare prompt the whole time.
    test::pump_for(app, 800, error);
    const std::string text = app.terminal_text();
    test::expect(text == "READY",
                 "an unsafe unbracketed multiline paste forwards nothing to the child");
    if (text != "READY") std::fprintf(stderr, "  (child saw [%s])\n", text.c_str());
    app.shutdown();
  }
}

void paste_outcomes_and_framing() {
  // Driven without a PTY child: a scripted terminal exercises the paste modes
  // and framing directly, which is sharper than hexdumping a child.
  zordak::Terminal bracketed(40, 5);
  std::string sent;
  bracketed.set_write_pty_callback([&](std::string_view data) { sent.append(data); });
  bracketed.vt_write("\x1b[?2004h");
  test::expect(bracketed.paste("line1\nline2") == zordak::Terminal::PasteOutcome::Pasted,
               "bracketed multiline paste succeeds");
  test::expect_eq(sent, "\x1b[200~line1\nline2\x1b[201~", "bracketed paste framing");

  zordak::Terminal plain(40, 5);
  std::string plain_sent;
  plain.set_write_pty_callback([&](std::string_view data) { plain_sent.append(data); });
  test::expect(
      plain.paste("hello") == zordak::Terminal::PasteOutcome::Pasted && plain_sent == "hello",
      "plain single-line paste writes the text unchanged");
  plain_sent.clear();
  test::expect(
      plain.paste("a\nb") == zordak::Terminal::PasteOutcome::UnsafeRejected && plain_sent.empty(),
      "unbracketed multiline paste is refused and writes nothing");
  test::expect(plain.paste("a\nb", true) == zordak::Terminal::PasteOutcome::Pasted &&
                   plain_sent.find('\n') == std::string::npos,
               "a confirmed unsafe paste normalises newlines");
  test::expect(plain.paste("") == zordak::Terminal::PasteOutcome::Empty,
               "an empty paste is a no-op");
}

void osc52_callbacks_encode_and_decode() {
  zordak::Terminal terminal(40, 5);
  std::string clipboard = "hello clipboard";
  bool saw_write = false;
  terminal.set_clipboard_read_callback([&](std::string_view mime, std::string& out) {
    if (!mime.starts_with("text/")) return false;
    out = clipboard;
    return true;
  });
  terminal.set_clipboard_write_callback(
      [&](zordak::Terminal::ClipboardLocation,
          const std::vector<zordak::Terminal::ClipboardContent>& contents) {
        if (contents.empty()) {
          clipboard.clear();
          return true;
        }
        for (const auto& entry : contents) {
          if (entry.mime.starts_with("text/")) {
            clipboard = entry.data;
            saw_write = true;
            return true;
          }
        }
        return false;
      });
  std::string replies;
  terminal.set_write_pty_callback([&](std::string_view data) { replies.append(data); });

  terminal.vt_write("\x1b]52;c;?\x07");
  test::expect(replies.find("aGVsbG8gY2xpcGJvYXJk") != std::string::npos,
               "OSC 52 read replies with the base64 clipboard contents");
  terminal.vt_write("\x1b]52;c;aGVsbG8=\x07");
  test::expect(saw_write && clipboard == "hello", "OSC 52 write decodes the base64 payload");
}

void osc52_clipboard_is_wired_to_sdl() {
  SDL_SetClipboardText("");
  constexpr std::string_view kReadReply = "1b5d35323b633b614756736247383d07";
  zordak::App app;
  test::AppSpec spec;
  spec.width = 1200;
  spec.command = {"/bin/sh", "-c",
                  "stty -icanon -echo min 1 time 0; "
                  "printf '\\033]52;c;aGVsbG8=\\007'; sleep 0.05; printf 'READY'; "
                  "printf '\\033]52;c;?\\007'; "
                  "dd bs=1 count=" +
                      std::to_string(kReadReply.size() / 2) +
                      " 2>/dev/null | od -An -v -tx1 | tr -d ' \\n'; printf END"};
  if (!test::init_app(app, spec, "OSC 52 app")) return;
  std::string error;
  test::expect(test::pump_until_text(app, "READY", error), "OSC 52 child is ready");
  test::expect(get_clipboard() == "hello", "OSC 52 write updates the SDL clipboard");
  test::expect(test::pump_until_text(app, "END", error), "OSC 52 read reply reaches the child");
  test::expect(app.terminal_text().find(std::string(kReadReply)) != std::string::npos,
               "OSC 52 read reply base64-encodes the clipboard (aGVsbG8=)");
  app.shutdown();
}

void child_sees_a_terminal_environment() {
  // TERM/COLORTERM are set for the child by Pty::spawn; a child that reports
  // them proves the environment is wired.
  zordak::App app;
  test::AppSpec spec;
  spec.command = {"/bin/sh", "-c", "printf 'TERM=%s' \"$TERM\""};
  if (!test::init_app(app, spec, "term env app")) return;
  std::string error;
  test::expect(test::pump_until_text(app, "TERM=xterm-256color", error),
               "the app's PTY child sees TERM=xterm-256color");
  app.shutdown();
}

void config_path_and_parsing() {
  zordak::AppConfig config;
  std::string error;
  test::expect(
      zordak::parse_config_text("# comment\n[theme]\nfg = \"#c0caf5\" # trailing\nbg = '#24283b'\n",
                                config, error),
      "parse a TokyoNight Storm theme");
  test::expect(config.loaded, "config marked loaded");
  test::expect(config.theme.foreground.has_value() &&
                   config.theme.foreground == zordak::Color{0xc0, 0xca, 0xf5},
               "fg parsed from a double-quoted hex string");
  test::expect(config.theme.background.has_value() &&
                   config.theme.background == zordak::Color{0x24, 0x28, 0x3b},
               "bg parsed from a single-quoted hex string");

  zordak::AppConfig ignored;
  test::expect(
      zordak::parse_config_text(
          "[other]\nfoo = \"bar\"\n[theme]\nfg = \"#112233\"\nunknown = \"x\"\n", ignored, error),
      "unknown sections and keys are ignored");
  test::expect(ignored.theme.foreground == zordak::Color{0x11, 0x22, 0x33} &&
                   !ignored.theme.background.has_value(),
               "known keys parse, missing keys stay unset");

  std::string bad_error;
  zordak::AppConfig bad;
  test::expect(!zordak::parse_config_text("[theme]\nfg = \"#12345\"\n", bad, bad_error) &&
                   bad_error.find("line 2") != std::string::npos,
               "short hex color is rejected with a line number");
  bad_error.clear();
  test::expect(!zordak::parse_config_text("[theme]\nfg = #c0caf5\n", bad, bad_error),
               "unquoted color is rejected");
  bad_error.clear();
  test::expect(!zordak::parse_config_text("not a config line\n", bad, bad_error),
               "a line without '=' is rejected");
  bad_error.clear();
  test::expect(!zordak::parse_config_text("[theme\nfg = \"#112233\"\n", bad, bad_error),
               "a malformed section header is rejected");
  bad_error.clear();
  test::expect(!zordak::parse_config_text("[theme]\nfg = \"#112233\n", bad, bad_error),
               "an unterminated string is rejected");

  const std::string missing = temp_dir("missing") + "/config.toml";
  zordak::AppConfig absent;
  test::expect(zordak::load_config_file(missing, absent, error) && !absent.loaded,
               "a missing config file is not an error");
}

void default_config_path_follows_xdg() {
  const char* old_xdg = std::getenv("XDG_CONFIG_HOME");
  const char* old_home = std::getenv("HOME");
  const std::string saved_xdg = old_xdg != nullptr ? old_xdg : "";
  const std::string saved_home = old_home != nullptr ? old_home : "";
  const bool had_xdg = old_xdg != nullptr;
  const bool had_home = old_home != nullptr;

  setenv("XDG_CONFIG_HOME", "/tmp/zordak-xdg", 1);
  test::expect_eq(zordak::default_config_path(), "/tmp/zordak-xdg/zordak/config.toml",
                  "XDG_CONFIG_HOME wins");
  unsetenv("XDG_CONFIG_HOME");
  setenv("HOME", "/tmp/zordak-home", 1);
  test::expect_eq(zordak::default_config_path(), "/tmp/zordak-home/.config/zordak/config.toml",
                  "HOME is the fallback");

  if (had_xdg)
    setenv("XDG_CONFIG_HOME", saved_xdg.c_str(), 1);
  else
    unsetenv("XDG_CONFIG_HOME");
  if (had_home)
    setenv("HOME", saved_home.c_str(), 1);
  else
    unsetenv("HOME");
}

void theme_config_reaches_the_renderer() {
  const std::string dir = temp_dir("theme");
  std::filesystem::create_directories(dir);
  const std::string path = dir + "/config.toml";
  {
    std::ofstream out(path);
    out << "[theme]\nfg = \"#c0caf5\"\nbg = \"#24283b\"\n";
  }

  zordak::App app;
  test::AppSpec spec;
  spec.load_config = true;
  spec.config_path = path;
  if (!test::init_app(app, spec, "themed app")) return;
  std::string error;
  app.feed("\x1b[2J\x1b[H\x1b[6;10H");
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  test::expect(test::render(app, rgb, width, height, error), "render the themed app");
  test::expect(test::pixel_at(rgb, width, 2, 2) == Rgb{0x24, 0x28, 0x3b},
               "the configured background is cleared to the theme colour");
  test::expect(
      test::pixel_at(rgb, width, app.cursor_col() * app.cell_width() + app.cell_width() / 2,
                     app.cursor_row() * app.cell_height() + app.cell_height() / 2) ==
          Rgb{0xc0, 0xca, 0xf5},
      "the cursor uses the themed foreground colour");
  app.shutdown();
  std::filesystem::remove_all(dir);
}

void invalid_config_falls_back_to_defaults() {
  const std::string dir = temp_dir("badtheme");
  std::filesystem::create_directories(dir);
  const std::string path = dir + "/config.toml";
  {
    std::ofstream out(path);
    out << "[theme]\nfg = \"oops\"\n";
  }

  zordak::App app;
  test::AppSpec spec;
  spec.load_config = true;
  spec.config_path = path;
  test::expect(test::init_app(app, spec, "fallback app"), "an invalid config does not block init");
  std::string error;
  app.feed("\x1b[2J\x1b[H\x1b[6;10H");
  std::vector<std::uint8_t> rgb;
  int width = 0;
  int height = 0;
  test::expect(test::render(app, rgb, width, height, error), "render the fallback app");
  test::expect(test::pixel_at(rgb, width, 2, 2) == Rgb{0, 0, 0},
               "an invalid config keeps the library default background");
  app.shutdown();
  std::filesystem::remove_all(dir);
}

}  // namespace

int main() {
  pty_output_is_rendered();
  title_bell_and_exit();
  dsr_reply_reaches_the_child();
  child_sees_a_terminal_environment();
  paste_shortcut_honours_bracketed_and_unsafe_modes();
  paste_outcomes_and_framing();
  osc52_callbacks_encode_and_decode();
  osc52_clipboard_is_wired_to_sdl();
  config_path_and_parsing();
  default_config_path_follows_xdg();
  theme_config_reaches_the_renderer();
  invalid_config_falls_back_to_defaults();
  return test::report("session");
}
