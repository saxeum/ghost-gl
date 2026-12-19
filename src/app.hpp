#pragma once

#include <SDL.h>

#include <cstdint>
#include <string>
#include <vector>

#include "ghost_gl/text.hpp"
#include "ghost_gl/zoom.hpp"

namespace ghost_gl {

struct AppOptions {
  int window_width = 1200;
  int window_height = 800;
  int initial_zoom_px = kDefaultZoomPx;
  bool log_events = false;
};

/// Owns the SDL window, GL context, shaders, mesh/atlas upload, zoom/pan state,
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

  /// Handles scale/zoom changes, rebuilds the mesh if needed, and clamps pan.
  bool update(std::string& error);

  /// Issues the OpenGL draw for the current state (does not swap buffers).
  void draw();
  void present();

  /// Reads the current back buffer as top-down RGB8.
  bool read_pixels(std::vector<std::uint8_t>& rgb, int& width, int& height,
                   std::string& error) const;

  [[nodiscard]] int zoom_px() const { return zoom_px_; }
  [[nodiscard]] float pan_x() const { return pan_x_; }
  [[nodiscard]] float pan_y() const { return pan_y_; }
  [[nodiscard]] int content_width() const { return mesh_.width; }
  [[nodiscard]] int content_height() const { return mesh_.height; }
  [[nodiscard]] int current_effective_px() const { return current_effective_px_; }

 private:
  bool rebuild_mesh(int pixel_size, std::string& error);
  void upload_mesh();
  void update_title();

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
  int pan_uniform_ = -1;
  int color_uniform_ = -1;
  int atlas_uniform_ = -1;

  std::string font_path_;
  Mesh mesh_;
  int current_effective_px_ = 0;
  int zoom_px_ = kDefaultZoomPx;
  float pan_x_ = 0.0f;
  float pan_y_ = 0.0f;
  bool recenter_pan_ = false;
  bool ctrl_held_ = false;
  bool shift_held_ = false;
  int last_drawable_width_ = 0;
  int last_drawable_height_ = 0;
};

}  // namespace ghost_gl
