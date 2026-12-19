#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <utility>

#include "config.hpp"
#include "gl.hpp"
#include "input.hpp"
#include <zordak/pty.hpp>

namespace zordak {
namespace {

constexpr std::string_view kFontFileRegular = "MonofurNerdFontMono-Regular.ttf";
constexpr std::string_view kFontFileBold = "MonofurNerdFontMono-Bold.ttf";
constexpr std::string_view kFontFileItalic = "MonofurNerdFontMono-Italic.ttf";
constexpr std::string_view kFontFileBoldItalic = "MonofurNerdFontMono-BoldItalic.ttf";

constexpr std::string_view kVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
uniform vec2 u_viewport;
out vec2 v_uv;
out vec4 v_color;
void main() {
  vec2 clip = a_pos / u_viewport * 2.0 - 1.0;
  gl_Position = vec4(clip.x, -clip.y, 0.0, 1.0);
  v_uv = a_uv;
  v_color = a_color;
}
)GLSL";

constexpr std::string_view kFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
in vec4 v_color;
uniform sampler2D u_atlas;
// 1 when the default framebuffer is sRGB-encoded (SDL_GL_FRAMEBUFFER_SRGB_CAPABLE).
// An sRGB target decodes its stored values and encodes the result around each
// fixed-function blend, so blending happens in linear light; the vertex colours
// arrive as sRGB bytes and must be decoded here to match. Coverage (the GL_R8
// atlas) is already a linear-light quantity and is used as alpha unmodified.
uniform int u_linear_light;
out vec4 frag_color;
void main() {
  float alpha = texture(u_atlas, v_uv).r;
  vec3 rgb = v_color.rgb;
  if (u_linear_light == 1) {
    vec3 hi = pow((rgb + 0.055) / 1.055, vec3(2.4));
    vec3 lo = rgb / 12.92;
    rgb = mix(lo, hi, vec3(greaterThan(rgb, vec3(0.04045))));
  }
  frag_color = vec4(rgb, v_color.a * alpha);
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

int effective_pixel_size(int font_px, float scale) {
  return std::max(1, static_cast<int>(std::lround(static_cast<float>(font_px) * scale)));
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
    case SDL_TEXTINPUT:
      std::fprintf(stderr, "[event] TEXTINPUT text='%s'\n", event.text.text);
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
    std::fprintf(stderr, "zordak: shader compile failed: %s\n", log);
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
    std::fprintf(stderr, "zordak: program link failed: %s\n", log);
    gl::DeleteProgram(program);
    return 0;
  }
  return program;
}

float unit(std::uint8_t channel) { return static_cast<float>(channel) / 255.0f; }

/// sRGB byte -> linear light, the space an sRGB-encoded framebuffer blends in.
/// Mirrors the decode kFragmentShader applies to vertex colours; only glClear
/// needs it on the CPU (it bypasses the shader).
float linear_channel(std::uint8_t channel) {
  const float c = unit(channel);
  return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

void push_quad(std::vector<GridVertex>& vertices, float x0, float y0, float x1, float y1, float u0,
               float v0, float u1, float v1, Color color, float slant = 0.0f) {
  const float r = unit(color.r);
  const float g = unit(color.g);
  const float b = unit(color.b);
  vertices.push_back({x0 + slant, y0, u0, v0, r, g, b, 1.0f});
  vertices.push_back({x1 + slant, y0, u1, v0, r, g, b, 1.0f});
  vertices.push_back({x1, y1, u1, v1, r, g, b, 1.0f});
  vertices.push_back({x0 + slant, y0, u0, v0, r, g, b, 1.0f});
  vertices.push_back({x1, y1, u1, v1, r, g, b, 1.0f});
  vertices.push_back({x0, y1, u0, v1, r, g, b, 1.0f});
}

void push_solid(std::vector<GridVertex>& vertices, float x0, float y0, float x1, float y1,
                float solid_u, float solid_v, Color color) {
  push_quad(vertices, x0, y0, x1, y1, solid_u, solid_v, solid_u, solid_v, color);
}

void push_underline(std::vector<GridVertex>& vertices, UnderlineStyle style, float x0, float x1,
                    float py0, float py1, float baseline, float thickness, float solid_u,
                    float solid_v, Color color) {
  const float t = thickness;
  switch (style) {
    case UnderlineStyle::None:
      return;
    case UnderlineStyle::Double: {
      const float y = std::min(py1 - (2.0f * t + 1.0f), baseline);
      const float top = std::max(py0, y);
      push_solid(vertices, x0, top, x1, top + t, solid_u, solid_v, color);
      push_solid(vertices, x0, top + t + 1.0f, x1, std::min(py1, top + 2.0f * t + 1.0f), solid_u,
                 solid_v, color);
      return;
    }
    case UnderlineStyle::Curly: {
      const float y = std::clamp(baseline + t, py0, std::max(py0, py1 - 2.0f * t));
      const float step = std::max(3.0f, t * 2.0f);
      const int segments = std::max(1, static_cast<int>(std::ceil((x1 - x0) / step)));
      for (int i = 0; i < segments; ++i) {
        const float x = x0 + static_cast<float>(i) * step;
        if (x >= x1) break;
        const float seg_end = std::min(x1, x + step);
        const float sy = (i % 2 == 0) ? y : y + t;
        push_solid(vertices, x, sy, seg_end, std::min(py1, sy + t), solid_u, solid_v, color);
      }
      return;
    }
    case UnderlineStyle::Dotted: {
      const float y = std::min(py1 - t, baseline + t);
      const float step = t * 2.0f;
      const int segments = std::max(1, static_cast<int>(std::ceil((x1 - x0) / step)));
      for (int i = 0; i < segments; ++i) {
        const float x = x0 + static_cast<float>(i) * step;
        if (x >= x1) break;
        push_solid(vertices, x, y, std::min(x1, x + t), std::min(py1, y + t), solid_u, solid_v,
                   color);
      }
      return;
    }
    case UnderlineStyle::Dashed: {
      const float y = std::min(py1 - t, baseline + t);
      const float dash = std::max(3.0f, t * 3.0f);
      const float step = dash + t;
      const int segments = std::max(1, static_cast<int>(std::ceil((x1 - x0) / step)));
      for (int i = 0; i < segments; ++i) {
        const float x = x0 + static_cast<float>(i) * step;
        if (x >= x1) break;
        push_solid(vertices, x, y, std::min(x1, x + dash), std::min(py1, y + t), solid_u, solid_v,
                   color);
      }
      return;
    }
    case UnderlineStyle::Single:
    default: {
      const float y = std::min(py1 - t, baseline + t);
      push_solid(vertices, x0, std::max(py0, y), x1, py1, solid_u, solid_v, color);
      return;
    }
  }
}

void push_cursor_shape(std::vector<GridVertex>& vertices, CursorStyle style, float x0, float y0,
                       float x1, float y1, float solid_u, float solid_v, Color color) {
  const float cell_w = x1 - x0;
  const float cell_h = y1 - y0;
  const float bar_w = std::max(2.0f, std::round(cell_w / 8.0f));
  const float und_h = std::max(2.0f, std::round(cell_h / 12.0f));
  const float border = std::max(2.0f, std::round(cell_w / 8.0f));
  switch (style) {
    case CursorStyle::Bar:
      push_solid(vertices, x0, y0, x0 + bar_w, y1, solid_u, solid_v, color);
      break;
    case CursorStyle::Underline:
      push_solid(vertices, x0, y1 - und_h, x1, y1, solid_u, solid_v, color);
      break;
    case CursorStyle::HollowBlock:
      push_solid(vertices, x0, y0, x1, y0 + border, solid_u, solid_v, color);
      push_solid(vertices, x0, y1 - border, x1, y1, solid_u, solid_v, color);
      push_solid(vertices, x0, y0, x0 + border, y1, solid_u, solid_v, color);
      push_solid(vertices, x1 - border, y0, x1, y1, solid_u, solid_v, color);
      break;
    case CursorStyle::Block:
    default:
      push_solid(vertices, x0, y0, x1, y1, solid_u, solid_v, color);
      break;
  }
}

FontStyle font_style_for(const Style& style) {
  if (style.bold && style.italic) return FontStyle::BoldItalic;
  if (style.bold) return FontStyle::Bold;
  if (style.italic) return FontStyle::Italic;
  return FontStyle::Regular;
}

}  // namespace

App::~App() { shutdown(); }

bool App::init(const AppOptions& options, std::string& error) {
  log_events_ = options.log_events;
  zoom_px_ = options.initial_zoom_px;
  config_ = AppConfig{};
  if (options.load_config) {
    const std::string path =
        options.config_path.empty() ? default_config_path() : options.config_path;
    std::string config_error;
    if (!load_config_file(path, config_, config_error)) {
      std::fprintf(stderr, "zordak: config: %s\n", config_error.c_str());
      std::fflush(stderr);
      config_ = AppConfig{};
    }
  }
  pty_command_ = options.command;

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
  const std::string font_dir(base_path);
  font_paths_.regular = font_dir + std::string{kFontFileRegular};
  font_paths_.bold = font_dir + std::string{kFontFileBold};
  font_paths_.italic = font_dir + std::string{kFontFileItalic};
  font_paths_.bold_italic = font_dir + std::string{kFontFileBoldItalic};
  SDL_free(base_path);

  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  // Ask for an sRGB-encoded framebuffer: with one, glyph coverage (a linear
  // light quantity) can be blended as alpha in linear light, which is what makes
  // antialiased text correct rather than "too light" (issue #51).
  SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 1);

  window_ = SDL_CreateWindow("zordak", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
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
  SDL_StartTextInput();
  if (log_events_) {
    std::fprintf(stderr, "zordak: window id=%u focused=%d, logging SDL events\n",
                 static_cast<unsigned>(SDL_GetWindowID(window_)),
                 (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0 ? 1 : 0);
    std::fflush(stderr);
  }

  if (!gl::load(error)) {
    shutdown();
    return false;
  }
  gl_loaded_ = true;

  // SDL reports the visual it actually gave us, which is the only thing that
  // decides whether GL_FRAMEBUFFER_SRGB-enabled blending is linear light.
  int srgb_capable = 0;
  SDL_GL_GetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, &srgb_capable);
  linear_light_ = srgb_capable != 0;
  if (linear_light_) {
    gl::Enable(GL_FRAMEBUFFER_SRGB);
  } else {
    std::fprintf(stderr,
                 "zordak: no sRGB framebuffer available; glyph coverage blends in sRGB "
                 "space and antialiased text renders slightly light\n");
    std::fflush(stderr);
  }

  program_ = build_program();
  if (program_ == 0) {
    error = "shader program failed";
    shutdown();
    return false;
  }

  viewport_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_viewport"));
  atlas_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_atlas"));
  linear_uniform_ = static_cast<int>(gl::GetUniformLocation(program_, "u_linear_light"));
  gl::UseProgram(program_);
  gl::Uniform1i(atlas_uniform_, 0);
  gl::Uniform1i(linear_uniform_, linear_light_ ? 1 : 0);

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
  gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(GridVertex)),
                          nullptr);
  gl::EnableVertexAttribArray(1);
  gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(GridVertex)),
                          reinterpret_cast<void*>(offsetof(GridVertex, u)));
  gl::EnableVertexAttribArray(2);
  gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(GridVertex)),
                          reinterpret_cast<void*>(offsetof(GridVertex, r)));

  gl::Enable(GL_BLEND);
  gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  mouse_encoder_.set_track_last_cell(true);

  if (!update(error)) {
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

  pty_.reset();
  terminal_.reset();
  render_state_.reset();
  frame_ = TerminalFrame{};
  vertices_.clear();
  pty_eof_ = false;
  child_result_ = Pty::ChildResult{};
  title_.clear();
  bell_count_ = 0;
  any_mouse_button_pressed_ = false;
  selecting_ = false;
  ctrl_held_ = false;

  if (context_ != nullptr) {
    SDL_GL_DeleteContext(context_);
    context_ = nullptr;
  }
  if (window_ != nullptr) {
    SDL_StopTextInput();
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }
  if (sdl_inited_) {
    SDL_Quit();
    sdl_inited_ = false;
  }
}

bool App::load_font(int font_px, std::string& error) {
  if (!font_.init(font_paths_, font_px, 2048, error)) {
    return false;
  }
  font_px_ = font_px;
  gl::BindTexture(GL_TEXTURE_2D, atlas_texture_);
  gl::TexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(GL_R8), font_.atlas_width(),
                 font_.atlas_height(), 0, GL_RED, GL_UNSIGNED_BYTE, font_.atlas_pixels().data());
  font_.clear_atlas_dirty();
  return true;
}

void App::write_to_pty(std::string_view bytes) {
  if (!pty_ || !pty_->open() || bytes.empty()) {
    return;
  }
  std::string write_error;
  if (!pty_->write(bytes, write_error) && log_events_) {
    std::fprintf(stderr, "zordak: pty write failed: %s\n", write_error.c_str());
    std::fflush(stderr);
  }
}

void App::send_key_event(const KeyEvent& event) {
  if (!terminal_ || !pty_ || !pty_->open()) {
    return;
  }
  key_encoder_.sync_from_terminal(*terminal_);
  const std::string bytes = key_encoder_.encode(event);
  if (bytes.empty()) {
    return;
  }
  if (log_events_) {
    std::fprintf(stderr, "[key] send %zu byte(s):", bytes.size());
    for (const char ch : bytes) {
      std::fprintf(stderr, " %02x", static_cast<unsigned char>(ch));
    }
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
  }
  write_to_pty(bytes);
}

void App::send_mouse_event(MouseAction action, MouseButton button, float x, float y) {
  if (!terminal_ || !pty_ || !pty_->open() || !terminal_->mouse_tracking_enabled()) {
    return;
  }
  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);
  mouse_encoder_.sync_from_terminal(*terminal_);
  mouse_encoder_.set_size(static_cast<std::uint32_t>(drawable_width),
                          static_cast<std::uint32_t>(drawable_height),
                          static_cast<std::uint32_t>(cell_w_), static_cast<std::uint32_t>(cell_h_));
  mouse_encoder_.set_any_button_pressed(any_mouse_button_pressed_);
  MouseEvent event;
  event.action = action;
  event.button = button;
  event.mods = map_sdl_mods(SDL_GetModState());
  event.x = x;
  event.y = y;
  const std::string bytes = mouse_encoder_.encode(event);
  if (bytes.empty()) {
    return;
  }
  if (log_events_) {
    std::fprintf(stderr, "[mouse] send %zu byte(s)\n", bytes.size());
    std::fflush(stderr);
  }
  write_to_pty(bytes);
}

void App::update_selection_to_pixel(float x, float y) {
  if (!terminal_ || cols_ <= 0 || rows_ <= 0 || cell_w_ <= 0 || cell_h_ <= 0) {
    return;
  }
  const int col = std::clamp(static_cast<int>(x / static_cast<float>(cell_w_)), 0, cols_ - 1);
  const int row = std::clamp(static_cast<int>(y / static_cast<float>(cell_h_)), 0, rows_ - 1);
  terminal_->set_selection(select_start_col_, select_start_row_, col, row);
  grid_dirty_ = true;
}

void App::copy_selection() {
  if (!terminal_ || !terminal_->has_selection()) {
    return;
  }
  const std::string text = terminal_->selection_text();
  if (SDL_SetClipboardText(text.c_str()) == 0 && log_events_) {
    std::fprintf(stderr, "[copy] %zu byte(s)\n", text.size());
    std::fflush(stderr);
  }
}

void App::update_title() {
  if (window_ == nullptr) {
    return;
  }
  const std::string base = title_.empty() ? std::string("zordak") : title_;
  const std::string full = base + " - " + std::to_string(zoom_px_) + " px";
  SDL_SetWindowTitle(window_, full.c_str());
}

void App::paste_clipboard() {
  if (!terminal_) {
    return;
  }
  char* clipboard = SDL_GetClipboardText();
  if (clipboard == nullptr) {
    return;
  }
  const std::string text(clipboard);
  SDL_free(clipboard);
  if (text.empty()) {
    return;
  }
  const Terminal::PasteOutcome outcome = terminal_->paste(text);
  if (log_events_) {
    const char* name = "error";
    switch (outcome) {
      case Terminal::PasteOutcome::Pasted:
        name = "pasted";
        break;
      case Terminal::PasteOutcome::Empty:
        name = "empty";
        break;
      case Terminal::PasteOutcome::UnsafeRejected:
        name = "unsafe rejected";
        break;
      case Terminal::PasteOutcome::Error:
      default:
        break;
    }
    std::fprintf(stderr, "[paste] %s (%zu byte(s))\n", name, text.size());
    std::fflush(stderr);
  }
}

void App::install_terminal_callbacks() {
  terminal_->set_write_pty_callback([this](std::string_view data) { write_to_pty(data); });
  terminal_->set_bell_callback([this]() {
    ++bell_count_;
    if (log_events_) {
      std::fprintf(stderr, "[bell]\n");
      std::fflush(stderr);
    }
  });
  terminal_->set_title_changed_callback([this](std::string_view title) {
    title_.assign(title);
    update_title();
    if (log_events_) {
      std::fprintf(stderr, "[title] %s\n", title_.c_str());
      std::fflush(stderr);
    }
  });
  terminal_->set_size_callback([this](std::uint16_t& rows, std::uint16_t& cols,
                                      std::uint32_t& cell_width, std::uint32_t& cell_height) {
    rows = static_cast<std::uint16_t>(rows_);
    cols = static_cast<std::uint16_t>(cols_);
    cell_width = static_cast<std::uint32_t>(cell_w_);
    cell_height = static_cast<std::uint32_t>(cell_h_);
    return true;
  });
  terminal_->set_clipboard_read_callback([this](std::string_view mime, std::string& out) {
    if (!mime.starts_with("text/") && mime != "UTF8_STRING" && mime != "STRING") {
      return false;
    }
    char* clipboard = SDL_GetClipboardText();
    if (clipboard == nullptr) {
      return false;
    }
    out.assign(clipboard);
    SDL_free(clipboard);
    if (log_events_) {
      std::fprintf(stderr, "[clipboard] read %zu byte(s) for %.*s\n", out.size(),
                   static_cast<int>(mime.size()), mime.data());
      std::fflush(stderr);
    }
    return true;
  });
  terminal_->set_clipboard_write_callback(
      [this](Terminal::ClipboardLocation location,
             const std::vector<Terminal::ClipboardContent>& contents) {
        (void)location;
        if (contents.empty()) {
          if (log_events_) {
            std::fprintf(stderr, "[clipboard] clear\n");
            std::fflush(stderr);
          }
          return SDL_SetClipboardText("") == 0;
        }
        for (const Terminal::ClipboardContent& entry : contents) {
          if (entry.mime.starts_with("text/")) {
            if (log_events_) {
              std::fprintf(stderr, "[clipboard] write %zu byte(s) (%s)\n", entry.data.size(),
                           entry.mime.c_str());
              std::fflush(stderr);
            }
            return SDL_SetClipboardText(entry.data.c_str()) == 0;
          }
        }
        return false;
      });
}

void App::refresh_frame() {
  render_state_->update(*terminal_);
  frame_ = TerminalFrame::from_snapshot(render_state_->snapshot());
  cursor_col_ = frame_.cursor.viewport_has_value ? static_cast<int>(frame_.cursor.x) : -1;
  cursor_row_ = frame_.cursor.viewport_has_value ? static_cast<int>(frame_.cursor.y) : -1;
  build_vertices();
  if (font_.atlas_dirty()) {
    gl::BindTexture(GL_TEXTURE_2D, atlas_texture_);
    gl::TexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(GL_R8), font_.atlas_width(),
                   font_.atlas_height(), 0, GL_RED, GL_UNSIGNED_BYTE, font_.atlas_pixels().data());
    font_.clear_atlas_dirty();
  }
  upload_vertices();
  grid_dirty_ = false;
}

bool App::sync_grid(int font_px, int drawable_width, int drawable_height, std::string& error) {
  if (font_px != font_px_) {
    if (!load_font(font_px, error)) {
      return false;
    }
  }
  const int new_cols = std::max(1, drawable_width / std::max(1, font_.cell_width()));
  const int new_rows = std::max(1, drawable_height / std::max(1, font_.line_height()));
  const int new_cell_w = font_.cell_width();
  const int new_cell_h = font_.line_height();
  const auto ucols = static_cast<std::uint16_t>(new_cols);
  const auto urows = static_cast<std::uint16_t>(new_rows);
  const auto pixel_width =
      static_cast<std::uint32_t>(new_cols) * static_cast<std::uint32_t>(new_cell_w);
  const auto pixel_height =
      static_cast<std::uint32_t>(new_rows) * static_cast<std::uint32_t>(new_cell_h);

  const bool first = !terminal_;
  if (first) {
    cols_ = new_cols;
    rows_ = new_rows;
    cell_w_ = new_cell_w;
    cell_h_ = new_cell_h;
    terminal_ = std::make_unique<Terminal>(ucols, urows);
    render_state_ = std::make_unique<RenderState>();
    install_terminal_callbacks();
    if (config_.theme.foreground.has_value()) {
      terminal_->set_foreground_color(*config_.theme.foreground);
    }
    if (config_.theme.background.has_value()) {
      terminal_->set_background_color(*config_.theme.background);
    }
    terminal_->resize(ucols, urows, static_cast<std::uint32_t>(new_cell_w),
                      static_cast<std::uint32_t>(new_cell_h));
    pty_ = std::make_unique<Pty>();
    Pty::Options options;
    options.argv = pty_command_;
    options.cols = ucols;
    options.rows = urows;
    options.pixel_width = pixel_width;
    options.pixel_height = pixel_height;
    if (!pty_->spawn(options, error)) {
      return false;
    }
  } else if (new_cols != cols_ || new_rows != rows_ || new_cell_w != cell_w_ ||
             new_cell_h != cell_h_) {
    cols_ = new_cols;
    rows_ = new_rows;
    cell_w_ = new_cell_w;
    cell_h_ = new_cell_h;
    terminal_->resize(ucols, urows, static_cast<std::uint32_t>(new_cell_w),
                      static_cast<std::uint32_t>(new_cell_h));
    if (pty_ && pty_->open()) {
      std::string resize_error;
      if (!pty_->resize(ucols, urows, pixel_width, pixel_height, &resize_error) && log_events_) {
        std::fprintf(stderr, "zordak: pty resize failed: %s\n", resize_error.c_str());
        std::fflush(stderr);
      }
    }
  } else {
    cols_ = new_cols;
    rows_ = new_rows;
    cell_w_ = new_cell_w;
    cell_h_ = new_cell_h;
  }

  mouse_encoder_.set_size(static_cast<std::uint32_t>(drawable_width),
                          static_cast<std::uint32_t>(drawable_height),
                          static_cast<std::uint32_t>(cell_w_), static_cast<std::uint32_t>(cell_h_));
  refresh_frame();
  if (log_events_) {
    std::fprintf(stderr, "[resize] grid=%dx%d cell=%dx%d drawable=%dx%d\n", cols_, rows_, cell_w_,
                 cell_h_, drawable_width, drawable_height);
    std::fflush(stderr);
  }
  return true;
}

void App::build_vertices() {
  vertices_.clear();
  if (font_.atlas_width() <= 0 || font_.atlas_height() <= 0 || frame_.grid.empty()) {
    return;
  }
  font_.begin_frame();

  // Pre-pass: rasterise/pin every glyph needed by this frame before building
  // quads, so any atlas eviction/repack cannot invalidate UVs built earlier.
  for (const FrameRow& row : frame_.grid) {
    if (row.viewport_y < 0 || row.viewport_y >= rows_) {
      continue;
    }
    const int row_cols = std::min(cols_, static_cast<int>(row.cells.size()));
    for (int col = 0; col < row_cols; ++col) {
      const FrameCell& cell = row.cells[static_cast<std::size_t>(col)];
      if (cell.style.invisible || cell.graphemes.empty() || cell.width == CellWidth::SpacerTail ||
          cell.width == CellWidth::SpacerHead) {
        continue;
      }
      (void)font_.glyph(cell.graphemes, font_style_for(cell.style));
    }
  }

  const auto atlas_w = static_cast<float>(font_.atlas_width());
  const auto atlas_h = static_cast<float>(font_.atlas_height());
  const float solid_u = 0.5f / atlas_w;
  const float solid_v = 0.5f / atlas_h;
  const Color cursor_color = frame_.colors.cursor.value_or(frame_.colors.foreground);
  const float decoration_thickness = static_cast<float>(std::max(2, font_px_ / 15));

  for (const FrameRow& row : frame_.grid) {
    if (row.viewport_y < 0 || row.viewport_y >= rows_) {
      continue;
    }
    const int row_cols = std::min(cols_, static_cast<int>(row.cells.size()));
    const auto py0 = static_cast<float>(row.viewport_y * cell_h_);
    const auto py1 = py0 + static_cast<float>(cell_h_);

    const auto effective_bg = [](const FrameCell& cell) {
      return cell.selected ? cell.fg : cell.bg;
    };
    // Merge adjacent cells with the same (selection-adjusted) background into
    // horizontal run quads.
    for (int start = 0; start < row_cols;) {
      const Color bg = effective_bg(row.cells[static_cast<std::size_t>(start)]);
      int end = start + 1;
      while (end < row_cols && effective_bg(row.cells[static_cast<std::size_t>(end)]) == bg) {
        ++end;
      }
      const auto x0 = static_cast<float>(start * cell_w_);
      const auto x1 = static_cast<float>(end * cell_w_);
      push_solid(vertices_, x0, py0, x1, py1, solid_u, solid_v, bg);
      start = end;
    }

    for (int col = 0; col < row_cols; ++col) {
      const FrameCell& cell = row.cells[static_cast<std::size_t>(col)];
      const auto x0 = static_cast<float>(col * cell_w_);
      const float x1 = x0 + static_cast<float>(cell_w_);
      const bool is_cursor = frame_.cursor.visible && frame_.cursor.viewport_has_value &&
                             col == cursor_col_ && row.viewport_y == cursor_row_;
      const bool block_cursor = is_cursor && frame_.cursor.style == CursorStyle::Block;
      const Color cell_bg = cell.selected ? cell.fg : cell.bg;
      const Color cell_fg = cell.selected ? cell.bg : cell.fg;
      const Color glyph_color = block_cursor ? cell_bg : cell_fg;

      // Block cursor fills the cell; bar/underline/hollow are overlaid after
      // text so they stay visible.
      if (block_cursor) {
        push_solid(vertices_, x0, py0, x1, py1, solid_u, solid_v, cursor_color);
      }

      if (cell.width != CellWidth::SpacerTail && cell.width != CellWidth::SpacerHead &&
          !cell.style.invisible) {
        // Unicode grapheme quads using the face selected from style flags.
        if (!cell.graphemes.empty()) {
          const Glyph* glyph = font_.find(cell.graphemes, font_style_for(cell.style));
          if (glyph != nullptr && glyph->width > 0 && glyph->height > 0) {
            const float gx0 = x0 + static_cast<float>(glyph->bitmap_left);
            const float gy0 = py0 + static_cast<float>(font_.ascent() - glyph->bitmap_top);
            const float gx1 = gx0 + static_cast<float>(glyph->width);
            const float gy1 = gy0 + static_cast<float>(glyph->height);
            const float u0 = static_cast<float>(glyph->atlas_x) / atlas_w;
            const float v0 = static_cast<float>(glyph->atlas_y) / atlas_h;
            const float u1 = static_cast<float>(glyph->atlas_x + glyph->width) / atlas_w;
            const float v1 = static_cast<float>(glyph->atlas_y + glyph->height) / atlas_h;
            push_quad(vertices_, gx0, gy0, gx1, gy1, u0, v0, u1, v1, glyph_color);
          }
        }

        if (cell.width == CellWidth::Narrow) {
          // Decorations span the full cell width so blank styled cells show them.
          const float baseline = py0 + static_cast<float>(font_.ascent());
          if (cell.style.underline != UnderlineStyle::None) {
            push_underline(vertices_, cell.style.underline, x0, x1, py0, py1, baseline,
                           decoration_thickness, solid_u, solid_v,
                           block_cursor ? cell_bg : cell.underline);
          }
          if (cell.style.strikethrough) {
            const float sy = py0 + static_cast<float>(cell_h_) * 0.5f - decoration_thickness * 0.5f;
            push_solid(vertices_, x0, sy, x1, sy + decoration_thickness, solid_u, solid_v,
                       glyph_color);
          }
        }
      }

      if (is_cursor && frame_.cursor.style != CursorStyle::Block) {
        push_cursor_shape(vertices_, frame_.cursor.style, x0, py0, x1, py1, solid_u, solid_v,
                          cursor_color);
      }
    }
  }
}

void App::upload_vertices() {
  gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
  gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(GridVertex)),
                 vertices_.data(), GL_STATIC_DRAW);
}

bool App::handle_event(const SDL_Event& event) {
  if (log_events_) {
    log_event(event);
  }
  if (event.type == SDL_QUIT) {
    return false;
  }
  if (event.type == SDL_TEXTINPUT) {
    if (!suppress_text_input_) {
      send_key_event(map_sdl_text_event(event.text));
    }
    return true;
  }
  if (event.type == SDL_KEYUP) {
    const SDL_Scancode sc = event.key.keysym.scancode;
    if (sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL) {
      ctrl_held_ = false;
    }
    suppress_text_input_ = false;
    send_key_event(map_sdl_key_event(event.key, true));
    return true;
  }
  if (event.type == SDL_KEYDOWN) {
    const SDL_Scancode sc = event.key.keysym.scancode;
    if (sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL) {
      ctrl_held_ = true;
    }
    if (is_quit_shortcut(event.key)) {
      return false;
    }
    const bool ctrl = ctrl_held_ || ((event.key.keysym.mod | SDL_GetModState()) & KMOD_CTRL) != 0;
    if (ctrl && (event.key.keysym.sym == SDLK_0 || event.key.keysym.sym == SDLK_KP_0 ||
                 sc == SDL_SCANCODE_0 || sc == SDL_SCANCODE_KP_0)) {
      zoom_px_ = kDefaultTerminalFontPx;
      update_title();
      return true;
    }
    const bool ctrl_shift = (event.key.keysym.mod & KMOD_CTRL) != 0 &&
                            (event.key.keysym.mod & KMOD_SHIFT) != 0 &&
                            (event.key.keysym.mod & KMOD_ALT) == 0;
    if (ctrl_shift &&
        (event.key.keysym.sym == SDLK_c || event.key.keysym.scancode == SDL_SCANCODE_C)) {
      copy_selection();
      return true;
    }
    if (ctrl_shift &&
        (event.key.keysym.sym == SDLK_v || event.key.keysym.scancode == SDL_SCANCODE_V)) {
      paste_clipboard();
      return true;
    }
    const KeyEvent key_event = map_sdl_key_event(event.key, false);
    const bool text_mod = has_text_modifier(key_event.mods);
    suppress_text_input_ = text_mod;
    if (is_printable_key(key_event.key) && !text_mod) {
      // Printable keys are delivered through SDL_TEXTINPUT/IME.
      return true;
    }
    send_key_event(key_event);
    return true;
  }
  const float scale = window_ ? window_scale(window_) : 1.0f;
  if (event.type == SDL_MOUSEMOTION) {
    const float x = static_cast<float>(event.motion.x) * scale;
    const float y = static_cast<float>(event.motion.y) * scale;
    if (selecting_) {
      update_selection_to_pixel(x, y);
      return true;
    }
    // Motion during a drag must report the held button: button-event tracking
    // (DECSET 1002, used by vim/nvim) drops motion events that carry no button,
    // which is why a drag selection only appeared after the release.
    send_mouse_event(MouseAction::Motion, held_mouse_button_, x, y);
    return true;
  }
  if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
    const MouseButton button = map_sdl_mouse_button(event.button.button);
    if (button == MouseButton::None) {
      return true;
    }
    const bool press = event.type == SDL_MOUSEBUTTONDOWN;
    const float x = static_cast<float>(event.button.x) * scale;
    const float y = static_cast<float>(event.button.y) * scale;
    if (button == MouseButton::Left && terminal_ && !terminal_->mouse_tracking_enabled()) {
      any_mouse_button_pressed_ = press;
      if (press) {
        if (cols_ > 0 && rows_ > 0 && cell_w_ > 0 && cell_h_ > 0) {
          select_start_col_ =
              std::clamp(static_cast<int>(x / static_cast<float>(cell_w_)), 0, cols_ - 1);
          select_start_row_ =
              std::clamp(static_cast<int>(y / static_cast<float>(cell_h_)), 0, rows_ - 1);
          selecting_ = true;
          terminal_->set_selection(select_start_col_, select_start_row_, select_start_col_,
                                   select_start_row_);
          grid_dirty_ = true;
        }
      } else if (selecting_) {
        selecting_ = false;
        update_selection_to_pixel(x, y);
      }
      return true;
    }
    any_mouse_button_pressed_ = press;
    send_mouse_event(press ? MouseAction::Press : MouseAction::Release, button, x, y);
    if (press) {
      held_mouse_button_ = button;
    } else if (held_mouse_button_ == button) {
      held_mouse_button_ = MouseButton::None;
    }
    return true;
  }
  if (event.type == SDL_MOUSEWHEEL) {
    int wheel_x = event.wheel.x;
    int wheel_y = event.wheel.y;
    if (wheel_x == 0) {
      wheel_x = static_cast<int>(std::lround(event.wheel.preciseX));
    }
    if (wheel_y == 0) {
      wheel_y = static_cast<int>(std::lround(event.wheel.preciseY));
    }
    if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
      wheel_x = -wheel_x;
      wheel_y = -wheel_y;
    }
    const float x = static_cast<float>(event.wheel.mouseX) * scale;
    const float y = static_cast<float>(event.wheel.mouseY) * scale;
    const bool ctrl = ctrl_held_ || ((SDL_GetModState() & KMOD_CTRL) != 0);
    if (ctrl) {
      if (wheel_y > 0) {
        zoom_px_ = next_zoom(zoom_px_);
      } else if (wheel_y < 0) {
        zoom_px_ = previous_zoom(zoom_px_);
      }
      update_title();
      return true;
    }
    if (terminal_ && terminal_->mouse_tracking_enabled()) {
      const MouseButton vertical = wheel_y > 0 ? MouseButton::Four : MouseButton::Five;
      for (int i = 0; i < std::abs(wheel_y); ++i) {
        send_mouse_event(MouseAction::Press, vertical, x, y);
      }
      const MouseButton horizontal = wheel_x > 0 ? MouseButton::Six : MouseButton::Seven;
      for (int i = 0; i < std::abs(wheel_x); ++i) {
        send_mouse_event(MouseAction::Press, horizontal, x, y);
      }
      return true;
    }
    if (terminal_ && wheel_y != 0) {
      if (terminal_->alternate_screen_active() && terminal_->mode_enabled(1007, false)) {
        // Alternate scroll mode: send cursor keys to the alternate-screen app.
        const Key key = wheel_y > 0 ? Key::ArrowUp : Key::ArrowDown;
        for (int i = 0; i < std::abs(wheel_y); ++i) {
          KeyEvent key_event;
          key_event.key = key;
          key_event.action = KeyAction::Press;
          send_key_event(key_event);
        }
      } else {
        constexpr int kScrollLinesPerNotch = 3;
        terminal_->scroll_viewport_delta(static_cast<std::intptr_t>(-wheel_y) *
                                         kScrollLinesPerNotch);
        grid_dirty_ = true;
      }
    }
    return true;
  }
  if (event.type == SDL_WINDOWEVENT) {
    const bool gained = event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED;
    const bool lost = event.window.event == SDL_WINDOWEVENT_FOCUS_LOST;
    if ((gained || lost) && terminal_ && pty_ && pty_->open() &&
        terminal_->mode_enabled(1004, false)) {
      write_to_pty(encode_focus_event(gained));
    }
    return true;
  }
  return true;
}

void App::resize_window(int width, int height) {
  if (window_ != nullptr) {
    SDL_SetWindowSize(window_, std::max(1, width), std::max(1, height));
  }
}

void App::feed(std::string_view bytes) {
  if (!terminal_) {
    return;
  }
  terminal_->vt_write(bytes);
  grid_dirty_ = true;
}

void App::set_default_cursor_style(CursorStyle style) {
  if (terminal_) {
    terminal_->set_default_cursor_style(style);
  }
}

bool App::update(std::string& error) {
  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);
  if (drawable_width <= 0 || drawable_height <= 0) {
    return true;
  }
  const int font_px = effective_pixel_size(zoom_px_, window_scale(window_));
  const bool grid_changed = !terminal_ || font_px != font_px_ ||
                            drawable_width != last_drawable_width_ ||
                            drawable_height != last_drawable_height_;
  if (grid_changed) {
    if (!sync_grid(font_px, drawable_width, drawable_height, error)) {
      return false;
    }
    last_drawable_width_ = drawable_width;
    last_drawable_height_ = drawable_height;
  }
  if (grid_dirty_ && terminal_ && render_state_) {
    refresh_frame();
  }

  if (pty_) {
    std::string chunk;
    const Pty::ReadStatus status = pty_->drain(chunk, error);
    if (status == Pty::ReadStatus::Error) {
      return false;
    }
    if (!chunk.empty()) {
      terminal_->vt_write(chunk);
      grid_dirty_ = true;
    }
    if (status == Pty::ReadStatus::Eof) {
      pty_eof_ = true;
    }
    const Pty::ChildResult result = pty_->poll_child();
    if (result.status != Pty::ChildStatus::Running) {
      child_result_ = result;
    }
    if (grid_dirty_) {
      refresh_frame();
    }
  }
  return true;
}

std::string App::terminal_text() const {
  return terminal_ ? terminal_->plain_text() : std::string{};
}

std::string App::selection_text() const {
  return terminal_ ? terminal_->selection_text() : std::string{};
}

std::string App::viewport_text() const {
  std::string out;
  for (const FrameRow& row : frame_.grid) {
    for (const FrameCell& cell : row.cells) {
      out += cell.graphemes.empty() ? std::string(" ") : cell.graphemes;
    }
    out.push_back('\n');
  }
  return out;
}

bool App::should_close() const {
  return pty_ != nullptr && pty_eof_ && child_result_.status != Pty::ChildStatus::Running;
}

void App::draw() {
  int drawable_width = 0;
  int drawable_height = 0;
  SDL_GL_GetDrawableSize(window_, &drawable_width, &drawable_height);

  gl::Viewport(0, 0, drawable_width, drawable_height);
  const Color bg = frame_.colors.background;
  if (linear_light_) {
    gl::ClearColor(linear_channel(bg.r), linear_channel(bg.g), linear_channel(bg.b), 1.0f);
  } else {
    gl::ClearColor(unit(bg.r), unit(bg.g), unit(bg.b), 1.0f);
  }
  gl::Clear(GL_COLOR_BUFFER_BIT);

  gl::UseProgram(program_);
  gl::Uniform2f(viewport_uniform_, static_cast<float>(drawable_width),
                static_cast<float>(drawable_height));
  gl::ActiveTexture(GL_TEXTURE0);
  gl::BindTexture(GL_TEXTURE_2D, atlas_texture_);
  gl::BindVertexArray(vao_);
  gl::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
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

}  // namespace zordak
