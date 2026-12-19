#pragma once

#include <SDL.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "config.hpp"
#include <zordak/pty.hpp>
#include "zordak/terminal.hpp"
#include "zordak/terminal_frame.hpp"
#include "zordak/text.hpp"
#include "zordak/zoom.hpp"

namespace zordak {

inline constexpr int kDefaultTerminalFontPx = 30;

struct AppOptions {
  int window_width = 1200;
  int window_height = 800;
  int initial_zoom_px = kDefaultTerminalFontPx;
  bool log_events = false;
  /// Command for the PTY child; empty spawns the user's shell. Tests that need a
  /// static screen pass a command that prints one.
  std::vector<std::string> command;
  /// Load theme config from config_path (or the default XDG path when empty).
  bool load_config = true;
  /// Explicit config path override; empty uses default_config_path().
  std::string config_path;
};

struct GridVertex {
  float x;
  float y;
  float u;
  float v;
  float r;
  float g;
  float b;
  float a;
};

/// Owns the SDL window, GL context, shaders, terminal grid and font atlas,
/// and input handling. Used by both the real app and the synthetic-event test.
class App {
 public:
  App() = default;
  ~App();
  App(const App&) = delete;
  App& operator=(const App&) = delete;

  bool init(const AppOptions& options, std::string& error);
  void shutdown();

  /// Processes one SDL event. Returns false when the app should quit.
  bool handle_event(const SDL_Event& event);

  /// Writes raw VT bytes into the terminal (no-op before init or after shutdown).
  void feed(std::string_view bytes);

  /// Resizes the SDL window (forwards to SDL_SetWindowSize; useful in tests).
  void resize_window(int width, int height);

  /// Sets the cursor shape restored by DECSCUSR 0 (default cursor style).
  void set_default_cursor_style(CursorStyle style);

  /// Handles scale/font/grid changes and rebuilds the terminal frame and quads.
  bool update(std::string& error);

  /// Issues the OpenGL draw for the current state (does not swap buffers).
  void draw();
  void present();

  /// Reads the current back buffer as top-down RGB8.
  bool read_pixels(std::vector<std::uint8_t>& rgb, int& width, int& height,
                   std::string& error) const;

  [[nodiscard]] int grid_cols() const { return cols_; }
  [[nodiscard]] int grid_rows() const { return rows_; }
  [[nodiscard]] int cell_width() const { return cell_w_; }
  [[nodiscard]] int cell_height() const { return cell_h_; }
  [[nodiscard]] int cursor_col() const { return cursor_col_; }
  [[nodiscard]] int cursor_row() const { return cursor_row_; }
  [[nodiscard]] bool cursor_visible() const { return frame_.cursor.visible; }
  /// True when glyph coverage is blended in linear light (an sRGB framebuffer).
  [[nodiscard]] bool linear_light_blending() const { return linear_light_; }

  /// The TrueType interpreter version the font cache is using (see src/text.cpp).
  [[nodiscard]] long font_interpreter_version() const { return font_.interpreter_version(); }
  [[nodiscard]] bool cursor_blinking() const { return frame_.cursor.blinking; }
  [[nodiscard]] CursorStyle cursor_style() const { return frame_.cursor.style; }
  [[nodiscard]] std::string window_title() const {
    const std::string base = title_.empty() ? std::string("zordak") : title_;
    return base + " - " + std::to_string(zoom_px_) + " px";
  }
  [[nodiscard]] int zoom_px() const { return zoom_px_; }
  [[nodiscard]] std::string terminal_text() const;
  /// Visible viewport rows as plain text (one row per line, spaces for blanks).
  [[nodiscard]] std::string viewport_text() const;
  [[nodiscard]] std::string selection_text() const;
  [[nodiscard]] int bell_count() const { return bell_count_; }
  /// True once the PTY reached EOF and the child has been reaped.
  [[nodiscard]] bool should_close() const;

 private:
  bool load_font(int font_px, std::string& error);
  bool sync_grid(int font_px, int drawable_width, int drawable_height, std::string& error);
  void install_terminal_callbacks();
  void write_to_pty(std::string_view bytes);
  void send_key_event(const KeyEvent& event);
  void send_mouse_event(MouseAction action, MouseButton button, float x, float y);
  void update_selection_to_pixel(float x, float y);
  void copy_selection();
  void paste_clipboard();
  void update_title();
  void refresh_frame();
  void build_vertices();
  void upload_vertices();

  bool log_events_ = false;
  SDL_Window* window_ = nullptr;
  SDL_GLContext context_ = nullptr;
  bool sdl_inited_ = false;
  bool gl_loaded_ = false;

  unsigned int program_ = 0;
  unsigned int atlas_texture_ = 0;
  unsigned int vao_ = 0;
  unsigned int vbo_ = 0;
  int viewport_uniform_ = -1;
  int atlas_uniform_ = -1;
  int linear_uniform_ = -1;
  /// True when the framebuffer is sRGB-encoded, so coverage blends in linear light.
  bool linear_light_ = false;

  AppConfig config_;
  FontFacePaths font_paths_;
  GlyphCache font_;
  int font_px_ = 0;

  std::unique_ptr<Terminal> terminal_;
  std::unique_ptr<RenderState> render_state_;
  std::unique_ptr<Pty> pty_;
  Pty::ChildResult child_result_{};
  std::vector<std::string> pty_command_;
  bool pty_eof_ = false;
  int bell_count_ = 0;
  std::string title_;
  TerminalFrame frame_;
  std::vector<GridVertex> vertices_;
  int cols_ = 0;
  int rows_ = 0;
  int cell_w_ = 0;
  int cell_h_ = 0;
  int zoom_px_ = kDefaultTerminalFontPx;
  int cursor_col_ = -1;
  int cursor_row_ = -1;
  int last_drawable_width_ = 0;
  int last_drawable_height_ = 0;
  bool grid_dirty_ = false;
  bool suppress_text_input_ = false;
  bool ctrl_held_ = false;
  bool any_mouse_button_pressed_ = false;
  MouseButton held_mouse_button_ = MouseButton::None;
  bool selecting_ = false;
  int select_start_col_ = 0;
  int select_start_row_ = 0;
  KeyEncoder key_encoder_;
  MouseEncoder mouse_encoder_;
};

}  // namespace zordak
