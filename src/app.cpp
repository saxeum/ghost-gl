#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <utility>

#include "ghost_gl/specimen.hpp"
#include "ghost_gl/zoom.hpp"
#include "gl.hpp"

namespace ghost_gl {
namespace {

constexpr float kPanStep = 80.0f;
constexpr std::string_view kFontFile = "MonofurNerdFontMono-Regular.ttf";

constexpr std::string_view kVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
uniform vec2 u_viewport;
uniform vec2 u_pan;
out vec2 v_uv;
void main() {
  vec2 clip = (a_pos - u_pan) / u_viewport * 2.0 - 1.0;
  gl_Position = vec4(clip.x, -clip.y, 0.0, 1.0);
  v_uv = a_uv;
}
)GLSL";

constexpr std::string_view kFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
uniform sampler2D u_atlas;
uniform vec3 u_color;
out vec4 frag_color;
void main() {
  float alpha = texture(u_atlas, v_uv).r;
  frag_color = vec4(u_color, alpha);
}
)GLSL";

float window_scale(SDL_Window* window) {
  int window_width = 0;
  int window_height = 0;
  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GetWindowSize(window, &window_width, &window_height);
  SDL_GL_GetDrawableSize(window, &drawable_width, &drawable_height);
  if (window_width <= 0 || window_height <= 0 || drawable_width <= 0 || drawable_height <= 0) {
    return 1.0f;
  }
  return static_cast<float>(drawable_width) / static_cast<float>(window_width);
}

int effective_pixel_size(int zoom_px, float scale) {
  return std::max(1, static_cast<int>(std::lround(static_cast<float>(zoom_px) * scale)));
}

const char* window_event_name(Uint8 event) {
  switch (event) {
    case SDL_WINDOWEVENT_SHOWN:
      return "shown";
    case SDL_WINDOWEVENT_HIDDEN:
      return "hidden";
    case SDL_WINDOWEVENT_EXPOSED:
      return "exposed";
    case SDL_WINDOWEVENT_MOVED:
      return "moved";
    case SDL_WINDOWEVENT_RESIZED:
      return "resized";
    case SDL_WINDOWEVENT_SIZE_CHANGED:
      return "size_changed";
    case SDL_WINDOWEVENT_MINIMIZED:
      return "minimized";
    case SDL_WINDOWEVENT_MAXIMIZED:
      return "maximized";
    case SDL_WINDOWEVENT_RESTORED:
      return "restored";
    case SDL_WINDOWEVENT_ENTER:
      return "pointer_enter";
    case SDL_WINDOWEVENT_LEAVE:
      return "pointer_leave";
    case SDL_WINDOWEVENT_FOCUS_GAINED:
      return "focus_gained";
    case SDL_WINDOWEVENT_FOCUS_LOST:
      return "focus_lost";
    case SDL_WINDOWEVENT_CLOSE:
      return "close";
    default:
      return "other";
  }
}

void log_event(const SDL_Event& event) {
  switch (event.type) {
    case SDL_QUIT:
      std::fprintf(stderr, "[event] quit\n");
      break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
      std::fprintf(stderr, "[event] %s sym=%d key='%s' scancode=%d sc='%s' mod=0x%x repeat=%d\n",
                   event.type == SDL_KEYDOWN ? "KEYDOWN" : "KEYUP",
                   static_cast<int>(event.key.keysym.sym), SDL_GetKeyName(event.key.keysym.sym),
                   static_cast<int>(event.key.keysym.scancode),
                   SDL_GetScancodeName(event.key.keysym.scancode),
                   static_cast<unsigned>(event.key.keysym.mod), event.key.repeat);
      break;
    case SDL_MOUSEWHEEL:
      std::fprintf(stderr, "[event] WHEEL x=%d y=%d precise=(%.2f, %.2f) dir=%u mod=0x%x\n",
                   event.wheel.x, event.wheel.y, event.wheel.preciseX, event.wheel.preciseY,
                   static_cast<unsigned>(event.wheel.direction),
                   static_cast<unsigned>(SDL_GetModState()));
      break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
      std::fprintf(stderr, "[event] %s button=%u x=%d y=%d clicks=%u\n",
                   event.type == SDL_MOUSEBUTTONDOWN ? "MOUSEDOWN" : "MOUSEUP",
                   static_cast<unsigned>(event.button.button), event.button.x, event.button.y,
                   static_cast<unsigned>(event.button.clicks));
      break;
    case SDL_WINDOWEVENT:
      std::fprintf(stderr, "[event] WINDOW %s (%u) data1=%d data2=%d\n",
                   window_event_name(event.window.event), static_cast<unsigned>(event.window.event),
                   event.window.data1, event.window.data2);
      break;
    default:
      break;
  }
  std::fflush(stderr);
}

GLuint compile_shader(GLenum type, std::string_view source) {
  const GLuint shader = gl::CreateShader(type);
  const char* const text = source.data();
  const auto length = static_cast<GLint>(source.size());
  gl::ShaderSource(shader, 1, &text, &length);
  gl::CompileShader(shader);

  GLint ok = 0;
  gl::GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (ok == GL_FALSE) {
    char log[1024] = {};
    GLsizei log_length = 0;
    gl::GetShaderInfoLog(shader, static_cast<GLsizei>(sizeof(log)), &log_length, log);
    std::fprintf(stderr, "ghost_gl: shader compile failed: %s\n", log);
    gl::DeleteShader(shader);
    return 0;
  }
  return shader;
}

GLuint build_program() {
  const GLuint vertex_shader = compile_shader(GL_VERTEX_SHADER, kVertexShader);
  if (vertex_shader == 0) {
    return 0;
  }
  const GLuint fragment_shader = compile_shader(GL_FRAGMENT_SHADER, kFragmentShader);
  if (fragment_shader == 0) {
    gl::DeleteShader(vertex_shader);
    return 0;
  }

  const GLuint program = gl::CreateProgram();
  gl::AttachShader(program, vertex_shader);
  gl::AttachShader(program, fragment_shader);
  gl::LinkProgram(program);
  gl::DeleteShader(vertex_shader);
  gl::DeleteShader(fragment_shader);

  GLint ok = 0;
  gl::GetProgramiv(program, GL_LINK_STATUS, &ok);
  if (ok == GL_FALSE) {
    char log[1024] = {};
    GLsizei log_length = 0;
    gl::GetProgramInfoLog(program, static_cast<GLsizei>(sizeof(log)), &log_length, log);
    std::fprintf(stderr, "ghost_gl: program link failed: %s\n", log);
    gl::DeleteProgram(program);
    return 0;
  }
  return program;
}

}  // namespace

App::~App() { shutdown(); }

bool App::init(const AppOptions& options, std::string& error) {
  log_events_ = options.log_events;
  zoom_px_ = options.initial_zoom_px;

  // sdl2-compat on Wayland defaults to scale-to-display compatibility mode,
  // which sizes windows in physical pixels and lets them jump between outputs
  // with different scale factors. We handle backing scale explicitly instead.
  SDL_SetHintWithPriority("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY", "0", SDL_HINT_OVERRIDE);
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    error = SDL_GetError();
    return false;
  }
  sdl_inited_ = true;

  char* const base_path = SDL_GetBasePath();
  if (base_path == nullptr) {
    error = SDL_GetError();
    shutdown();
    return false;
  }
  font_path_ = std::string{base_path} + std::string{kFontFile};
  SDL_free(base_path);

  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

  window_ = SDL_CreateWindow("ghost-gl", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             options.window_width, options.window_height,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (window_ == nullptr) {
    error = SDL_GetError();
    shutdown();
    return false;
  }

  context_ = SDL_GL_CreateContext(window_);
  if (context_ == nullptr) {
    error = SDL_GetError();
    shutdown();
    return false;
  }
  SDL_GL_MakeCurrent(window_, context_);
  SDL_GL_SetSwapInterval(1);
  SDL_RaiseWindow(window_);
  if (log_events_) {
    std::fprintf(stderr, "ghost-gl: window id=%u focused=%d, logging SDL events\n",
                 static_cast<unsigned>(SDL_GetWindowID(window_)),
                 (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0 ? 1 : 0);
    std::fflush(stderr);
  }

  if (!gl::load(error)) {
    shutdown();
    return false;
  }
  gl_loaded_ = true;

  program_ = build_program();
  if (program_ == 0) {
    error = "shader program failed";
    shutdown();
    return false;
  }

  viewport_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_viewport"));
  pan_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_pan"));
  color_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_color"));
  atlas_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_atlas"));
  gl::UseProgram(program_);
  gl::Uniform1i(atlas_uniform_, 0);

  gl::GenTextures(1, &atlas_texture_);
  gl::BindTexture(GL_TEXTURE_2D, atlas_texture_);
  gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  gl::GenVertexArrays(1, &vao_);
  gl::BindVertexArray(vao_);
  gl::GenBuffers(1, &vbo_);
  gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
  gl::EnableVertexAttribArray(0);
  gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)), nullptr);
  gl::EnableVertexAttribArray(1);
  gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(offsetof(Vertex, u)));

  gl::Enable(GL_BLEND);
  gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  const float scale = window_scale(window_);
  if (!rebuild_mesh(effective_pixel_size(zoom_px_, scale), error)) {
    shutdown();
    return false;
  }
  update_title();
  return true;
}

void App::shutdown() {
  if (gl_loaded_) {
    if (vbo_ != 0) {
      gl::DeleteBuffers(1, &vbo_);
    }
    if (vao_ != 0) {
      gl::DeleteVertexArrays(1, &vao_);
    }
    if (atlas_texture_ != 0) {
      gl::DeleteTextures(1, &atlas_texture_);
    }
    if (program_ != 0) {
      gl::DeleteProgram(program_);
    }
  }
  vbo_ = 0;
  vao_ = 0;
  atlas_texture_ = 0;
  program_ = 0;
  gl_loaded_ = false;

  if (context_ != nullptr) {
    SDL_GL_DeleteContext(context_);
    context_ = nullptr;
  }
  if (window_ != nullptr) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }
  if (sdl_inited_) {
    SDL_Quit();
    sdl_inited_ = false;
  }
}

void App::update_title() {
  const std::string title = "ghost-gl - " + std::to_string(zoom_px_) + " px";
  SDL_SetWindowTitle(window_, title.c_str());
}

void App::upload_mesh() {
  gl::BindTexture(GL_TEXTURE_2D, atlas_texture_);
  gl::TexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(GL_R8), mesh_.atlas.width, mesh_.atlas.height,
                 0, GL_RED, GL_UNSIGNED_BYTE, mesh_.atlas.pixels.data());
  gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
  gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh_.vertices.size() * sizeof(Vertex)),
                 mesh_.vertices.data(), GL_STATIC_DRAW);
}

bool App::rebuild_mesh(int pixel_size, std::string& error) {
  const int old_width = mesh_.width;
  const int old_height = mesh_.height;
  Mesh next;
  std::string build_error;
  const int margin = pixel_size;
  if (!build_text(font_path_, kSpecimenText, pixel_size, margin, next, build_error)) {
    error = build_error;
    return false;
  }
  mesh_ = std::move(next);
  current_effective_px_ = pixel_size;

  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);
  preserve_center(last_drawable_width_, last_drawable_height_, drawable_width, drawable_height,
                  old_width, old_height, mesh_.width, mesh_.height, pan_x_, pan_y_);
  clamp_pan(pan_x_, pan_y_, drawable_width, drawable_height, mesh_.width, mesh_.height);
  last_drawable_width_ = drawable_width;
  last_drawable_height_ = drawable_height;
  upload_mesh();
  return true;
}

bool App::handle_event(const SDL_Event& event) {
  if (log_events_) {
    log_event(event);
  }
  if (event.type == SDL_QUIT) {
    return false;
  }

  const float pan_step = kPanStep * window_scale(window_);

  if (event.type == SDL_KEYUP) {
    const SDL_Scancode sc = event.key.keysym.scancode;
    if (sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL) {
      ctrl_held_ = false;
    } else if (sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT) {
      shift_held_ = false;
    }
    return true;
  }

  if (event.type == SDL_KEYDOWN) {
    const SDL_Keysym& key = event.key.keysym;
    if (key.scancode == SDL_SCANCODE_LCTRL || key.scancode == SDL_SCANCODE_RCTRL) {
      ctrl_held_ = true;
    } else if (key.scancode == SDL_SCANCODE_LSHIFT || key.scancode == SDL_SCANCODE_RSHIFT) {
      shift_held_ = true;
    }
    const bool ctrl = ctrl_held_ || ((key.mod | SDL_GetModState()) & KMOD_CTRL) != 0;
    const bool reset_key = key.sym == SDLK_0 || key.sym == SDLK_KP_0 || key.sym == SDLK_o ||
                           key.scancode == SDL_SCANCODE_0 || key.scancode == SDL_SCANCODE_KP_0 ||
                           key.scancode == SDL_SCANCODE_O;
    if (key.sym == SDLK_ESCAPE || (ctrl && key.sym == SDLK_q)) {
      return false;
    }
    if (ctrl && reset_key) {
      if (log_events_) {
        std::fprintf(stderr, "[action] reset zoom %d -> %d, pan was (%.1f, %.1f)\n", zoom_px_,
                     kDefaultZoomPx, pan_x_, pan_y_);
        std::fflush(stderr);
      }
      zoom_px_ = kDefaultZoomPx;
      recenter_pan_ = true;
      update_title();
      return true;
    }
    if (key.sym == SDLK_LEFT) {
      pan_x_ -= pan_step;
    } else if (key.sym == SDLK_RIGHT) {
      pan_x_ += pan_step;
    } else if (key.sym == SDLK_UP) {
      pan_y_ -= pan_step;
    } else if (key.sym == SDLK_DOWN) {
      pan_y_ += pan_step;
    }
    return true;
  }

  if (event.type == SDL_MOUSEWHEEL) {
    auto wheel_x = static_cast<float>(event.wheel.x);
    auto wheel_y = static_cast<float>(event.wheel.y);
    // sdl2-compat's SDL_PushEvent path leaves the integer wheel fields zero and
    // fills only preciseX/preciseY. Fall back to the precise values when needed.
    if (wheel_x == 0.0f) {
      wheel_x = event.wheel.preciseX;
    }
    if (wheel_y == 0.0f) {
      wheel_y = event.wheel.preciseY;
    }
    if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
      wheel_x = -wheel_x;
      wheel_y = -wheel_y;
    }
    const SDL_Keymod mod = SDL_GetModState();
    const bool ctrl = ctrl_held_ || ((mod & KMOD_CTRL) != 0);
    const bool shift = shift_held_ || ((mod & KMOD_SHIFT) != 0);
    if (ctrl) {
      if (wheel_y > 0.0f) {
        zoom_px_ = next_zoom(zoom_px_);
      } else if (wheel_y < 0.0f) {
        zoom_px_ = previous_zoom(zoom_px_);
      }
      update_title();
    } else if (shift) {
      pan_x_ -= (wheel_y != 0.0f ? wheel_y : wheel_x) * pan_step;
    } else {
      pan_x_ -= wheel_x * pan_step;
      pan_y_ -= wheel_y * pan_step;
    }
  }
  return true;
}

bool App::update(std::string& error) {
  const float scale = window_scale(window_);
  const int target_effective_px = effective_pixel_size(zoom_px_, scale);
  if (target_effective_px != current_effective_px_) {
    if (!rebuild_mesh(target_effective_px, error)) {
      return false;
    }
  }

  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);
  last_drawable_width_ = drawable_width;
  last_drawable_height_ = drawable_height;
  if (recenter_pan_) {
    center_pan(pan_x_, pan_y_, drawable_width, drawable_height, mesh_.width, mesh_.height);
    if (log_events_) {
      std::fprintf(stderr, "[action] recentered pan=(%.1f, %.1f) viewport=%dx%d content=%dx%d\n",
                   pan_x_, pan_y_, drawable_width, drawable_height, mesh_.width, mesh_.height);
      std::fflush(stderr);
    }
    recenter_pan_ = false;
  }
  clamp_pan(pan_x_, pan_y_, drawable_width, drawable_height, mesh_.width, mesh_.height);
  return true;
}

void App::draw() {
  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);

  gl::Viewport(0, 0, drawable_width, drawable_height);
  gl::ClearColor(0.07f, 0.08f, 0.10f, 1.0f);
  gl::Clear(GL_COLOR_BUFFER_BIT);

  gl::UseProgram(program_);
  gl::Uniform2f(viewport_uniform_, static_cast<float>(drawable_width),
                static_cast<float>(drawable_height));
  gl::Uniform2f(pan_uniform_, pan_x_, pan_y_);
  gl::Uniform3f(color_uniform_, 0.95f, 0.95f, 0.90f);
  gl::ActiveTexture(GL_TEXTURE0);
  gl::BindTexture(GL_TEXTURE_2D, atlas_texture_);
  gl::BindVertexArray(vao_);
  gl::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(mesh_.vertices.size()));
}

void App::present() { SDL_GL_SwapWindow(window_); }

bool App::read_pixels(std::vector<std::uint8_t>& rgb, int& width, int& height,
                      std::string& error) const {
  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);
  if (drawable_width <= 0 || drawable_height <= 0) {
    error = "window has zero drawable size";
    return false;
  }
  const auto row_bytes = static_cast<std::size_t>(drawable_width) * 3;
  const std::size_t total = row_bytes * static_cast<std::size_t>(drawable_height);
  std::vector<std::uint8_t> raw(total);
  gl::PixelStorei(GL_PACK_ALIGNMENT, 1);
  gl::ReadPixels(0, 0, drawable_width, drawable_height, GL_RGB, GL_UNSIGNED_BYTE, raw.data());

  rgb.resize(total);
  for (int y = 0; y < drawable_height; ++y) {
    const auto source_offset = static_cast<std::size_t>(drawable_height - 1 - y) * row_bytes;
    const auto dest_offset = static_cast<std::size_t>(y) * row_bytes;
    std::copy(raw.begin() + static_cast<std::ptrdiff_t>(source_offset),
              raw.begin() + static_cast<std::ptrdiff_t>(source_offset + row_bytes),
              rgb.begin() + static_cast<std::ptrdiff_t>(dest_offset));
  }
  width = drawable_width;
  height = drawable_height;
  return true;
}

}  // namespace ghost_gl
