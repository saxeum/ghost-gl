#include "zordak/terminal.hpp"

#include <ghostty/vt.h>

#include <stdexcept>
#include <utility>

namespace zordak {
namespace {

void check(GhosttyResult result, const char* what) {
  if (result != GHOSTTY_SUCCESS) {
    throw std::runtime_error(std::string(what) + " failed: " + std::to_string(result));
  }
}

Color to_color(GhosttyColorRgb rgb) { return Color{rgb.r, rgb.g, rgb.b}; }

StyleColor to_style_color(GhosttyStyleColor color) {
  StyleColor out;
  switch (color.tag) {
    case GHOSTTY_STYLE_COLOR_PALETTE:
      out.source = ColorSource::Palette;
      out.palette = color.value.palette;
      break;
    case GHOSTTY_STYLE_COLOR_RGB:
      out.source = ColorSource::Rgb;
      out.rgb = to_color(color.value.rgb);
      break;
    case GHOSTTY_STYLE_COLOR_NONE:
    default:
      out.source = ColorSource::None;
      break;
  }
  return out;
}

UnderlineStyle to_underline(int underline) {
  switch (underline) {
    case GHOSTTY_SGR_UNDERLINE_SINGLE:
      return UnderlineStyle::Single;
    case GHOSTTY_SGR_UNDERLINE_DOUBLE:
      return UnderlineStyle::Double;
    case GHOSTTY_SGR_UNDERLINE_CURLY:
      return UnderlineStyle::Curly;
    case GHOSTTY_SGR_UNDERLINE_DOTTED:
      return UnderlineStyle::Dotted;
    case GHOSTTY_SGR_UNDERLINE_DASHED:
      return UnderlineStyle::Dashed;
    case GHOSTTY_SGR_UNDERLINE_NONE:
    default:
      return UnderlineStyle::None;
  }
}

Style to_style(GhosttyStyle style) {
  Style out;
  out.fg = to_style_color(style.fg_color);
  out.bg = to_style_color(style.bg_color);
  out.underline_color = to_style_color(style.underline_color);
  out.bold = (style.flags & GHOSTTY_STYLE_FLAG_BOLD) != 0;
  out.italic = (style.flags & GHOSTTY_STYLE_FLAG_ITALIC) != 0;
  out.faint = (style.flags & GHOSTTY_STYLE_FLAG_FAINT) != 0;
  out.blink = (style.flags & GHOSTTY_STYLE_FLAG_BLINK) != 0;
  out.inverse = (style.flags & GHOSTTY_STYLE_FLAG_INVERSE) != 0;
  out.invisible = (style.flags & GHOSTTY_STYLE_FLAG_INVISIBLE) != 0;
  out.strikethrough = (style.flags & GHOSTTY_STYLE_FLAG_STRIKETHROUGH) != 0;
  out.overline = (style.flags & GHOSTTY_STYLE_FLAG_OVERLINE) != 0;
  out.underline = to_underline(GHOSTTY_STYLE_UNDERLINE(style));
  return out;
}

CellWidth to_cell_width(GhosttyCellWide wide) {
  switch (wide) {
    case GHOSTTY_CELL_WIDE_WIDE:
      return CellWidth::Wide;
    case GHOSTTY_CELL_WIDE_SPACER_TAIL:
      return CellWidth::SpacerTail;
    case GHOSTTY_CELL_WIDE_SPACER_HEAD:
      return CellWidth::SpacerHead;
    case GHOSTTY_CELL_WIDE_NARROW:
    default:
      return CellWidth::Narrow;
  }
}

GhosttyCursorStyle from_cursor_style(CursorStyle style) {
  switch (style) {
    case CursorStyle::Bar:
      return GHOSTTY_CURSOR_STYLE_BAR;
    case CursorStyle::Underline:
      return GHOSTTY_CURSOR_STYLE_UNDERLINE;
    case CursorStyle::HollowBlock:
      return GHOSTTY_CURSOR_STYLE_BLOCK_HOLLOW;
    case CursorStyle::Block:
    default:
      return GHOSTTY_CURSOR_STYLE_BLOCK;
  }
}

CursorStyle to_cursor_style(GhosttyCursorStyle style) {
  switch (style) {
    case GHOSTTY_CURSOR_STYLE_BAR:
      return CursorStyle::Bar;
    case GHOSTTY_CURSOR_STYLE_UNDERLINE:
      return CursorStyle::Underline;
    case GHOSTTY_CURSOR_STYLE_BLOCK_HOLLOW:
      return CursorStyle::HollowBlock;
    case GHOSTTY_CURSOR_STYLE_BLOCK:
    default:
      return CursorStyle::Block;
  }
}

std::string cell_text(GhosttyRenderStateRowCells cells) {
  GhosttyBuffer buf{};
  GhosttyResult result = ghostty_render_state_row_cells_get(
      cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_UTF8, &buf);
  if (result == GHOSTTY_SUCCESS && buf.len == 0) return {};
  if (result != GHOSTTY_OUT_OF_SPACE) {
    throw std::runtime_error("reading cell graphemes failed: " + std::to_string(result));
  }
  std::string text(buf.len, '\0');
  GhosttyBuffer out{reinterpret_cast<std::uint8_t*>(text.data()), text.size(), 0};
  check(ghostty_render_state_row_cells_get(
            cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_UTF8, &out),
        "reading cell graphemes");
  text.resize(out.len);
  return text;
}

}  // namespace

struct Terminal::Impl {
  GhosttyTerminal handle = nullptr;
  std::function<void(std::string_view)> write_pty;
  std::function<void()> bell;
  std::function<void(std::string_view)> title_changed;
  Terminal::SizeCallback size;

  ~Impl() {
    if (handle != nullptr) ghostty_terminal_free(handle);
  }

  static void on_write_pty(GhosttyTerminal, void* userdata, const std::uint8_t* data,
                           std::size_t len) {
    auto* self = static_cast<Impl*>(userdata);
    if (!self->write_pty || data == nullptr || len == 0) return;
    self->write_pty(std::string_view(reinterpret_cast<const char*>(data), len));
  }

  static void on_bell(GhosttyTerminal, void* userdata) {
    auto* self = static_cast<Impl*>(userdata);
    if (self->bell) self->bell();
  }

  static void on_title_changed(GhosttyTerminal terminal, void* userdata) {
    auto* self = static_cast<Impl*>(userdata);
    if (!self->title_changed) return;
    GhosttyString title{};
    if (ghostty_terminal_get(terminal, GHOSTTY_TERMINAL_DATA_TITLE, &title) == GHOSTTY_SUCCESS &&
        title.ptr != nullptr) {
      self->title_changed(std::string_view(reinterpret_cast<const char*>(title.ptr), title.len));
    } else {
      self->title_changed(std::string_view{});
    }
  }

  static bool on_size(GhosttyTerminal, void* userdata, GhosttySizeReportSize* out) {
    auto* self = static_cast<Impl*>(userdata);
    if (!self->size || out == nullptr) return false;
    std::uint16_t rows = 0;
    std::uint16_t cols = 0;
    std::uint32_t cell_width = 0;
    std::uint32_t cell_height = 0;
    if (!self->size(rows, cols, cell_width, cell_height)) return false;
    out->rows = rows;
    out->columns = cols;
    out->cell_width = cell_width;
    out->cell_height = cell_height;
    return true;
  }

  static bool on_device_attributes(GhosttyTerminal, void*, GhosttyDeviceAttributes*) {
    // Return false so the library answers with its default VT220 attributes.
    return false;
  }

  static GhosttyString on_xtversion(GhosttyTerminal, void*) {
    static constexpr char kVersion[] = "zordak 0.1.0";
    GhosttyString result{};
    result.ptr = reinterpret_cast<const std::uint8_t*>(kVersion);
    result.len = sizeof(kVersion) - 1;
    return result;
  }

  static bool on_color_scheme(GhosttyTerminal, void*, GhosttyColorScheme* out_scheme) {
    if (out_scheme != nullptr) *out_scheme = GHOSTTY_COLOR_SCHEME_DARK;
    return true;
  }
};

Terminal::Terminal(std::uint16_t cols, std::uint16_t rows) : impl_(std::make_unique<Impl>()) {
  check(ghostty_terminal_new(nullptr, &impl_->handle, cols, rows), "ghostty_terminal_new");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_USERDATA, impl_.get()),
        "ghostty_terminal_set(userdata)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_WRITE_PTY,
                             reinterpret_cast<const void*>(&Impl::on_write_pty)),
        "ghostty_terminal_set(write_pty)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_BELL,
                             reinterpret_cast<const void*>(&Impl::on_bell)),
        "ghostty_terminal_set(bell)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_TITLE_CHANGED,
                             reinterpret_cast<const void*>(&Impl::on_title_changed)),
        "ghostty_terminal_set(title_changed)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_SIZE,
                             reinterpret_cast<const void*>(&Impl::on_size)),
        "ghostty_terminal_set(size)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_DEVICE_ATTRIBUTES,
                             reinterpret_cast<const void*>(&Impl::on_device_attributes)),
        "ghostty_terminal_set(device_attributes)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_XTVERSION,
                             reinterpret_cast<const void*>(&Impl::on_xtversion)),
        "ghostty_terminal_set(xtversion)");
  check(ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_COLOR_SCHEME,
                             reinterpret_cast<const void*>(&Impl::on_color_scheme)),
        "ghostty_terminal_set(color_scheme)");
}

Terminal::~Terminal() = default;
Terminal::Terminal(Terminal&&) noexcept = default;
Terminal& Terminal::operator=(Terminal&&) noexcept = default;

void Terminal::vt_write(std::string_view bytes) {
  if (bytes.empty()) return;
  ghostty_terminal_vt_write(impl_->handle, reinterpret_cast<const std::uint8_t*>(bytes.data()),
                            bytes.size());
}

void Terminal::resize(std::uint16_t cols, std::uint16_t rows, std::uint32_t cell_width_px,
                      std::uint32_t cell_height_px) {
  check(ghostty_terminal_resize(impl_->handle, cols, rows, cell_width_px, cell_height_px),
        "ghostty_terminal_resize");
}

void Terminal::reset() { ghostty_terminal_reset(impl_->handle); }

void Terminal::scroll_viewport_delta(std::intptr_t delta_rows) {
  GhosttyTerminalScrollViewport behavior{};
  behavior.tag = GHOSTTY_TERMINAL_SCROLL_VIEWPORT_DELTA;
  behavior.value.delta = delta_rows;
  check(ghostty_terminal_scroll_viewport(impl_->handle, behavior),
        "ghostty_terminal_scroll_viewport(delta)");
}

void Terminal::set_default_cursor_style(CursorStyle style) {
  const GhosttyCursorStyle cursor_style = from_cursor_style(style);
  check(
      ghostty_terminal_set(impl_->handle, GHOSTTY_TERMINAL_OPT_DEFAULT_CURSOR_STYLE, &cursor_style),
      "ghostty_terminal_set(default_cursor_style)");
}

void Terminal::set_write_pty_callback(std::function<void(std::string_view)> callback) {
  impl_->write_pty = std::move(callback);
}

void Terminal::set_bell_callback(std::function<void()> callback) {
  impl_->bell = std::move(callback);
}

void Terminal::set_title_changed_callback(std::function<void(std::string_view)> callback) {
  impl_->title_changed = std::move(callback);
}

void Terminal::set_size_callback(SizeCallback callback) { impl_->size = std::move(callback); }

std::uint16_t Terminal::cols() const {
  std::uint16_t value = 0;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_COLS, &value),
        "ghostty_terminal_get(cols)");
  return value;
}

std::uint16_t Terminal::rows() const {
  std::uint16_t value = 0;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_ROWS, &value),
        "ghostty_terminal_get(rows)");
  return value;
}

std::size_t Terminal::scrollback_rows() const {
  std::size_t value = 0;
  check(ghostty_terminal_get(impl_->handle, GHOSTTY_TERMINAL_DATA_SCROLLBACK_ROWS, &value),
        "ghostty_terminal_get(scrollback_rows)");
  return value;
}

std::string Terminal::plain_text() const {
  GhosttyFormatter formatter = nullptr;
  check(ghostty_formatter_terminal_new(nullptr, &formatter, impl_->handle),
        "ghostty_formatter_terminal_new");
  std::uint8_t* ptr = nullptr;
  std::size_t len = 0;
  const GhosttyResult result = ghostty_formatter_format_alloc(formatter, nullptr, &ptr, &len);
  ghostty_formatter_free(formatter);
  check(result, "ghostty_formatter_format_alloc");
  std::string text;
  if (ptr != nullptr) {
    text.assign(reinterpret_cast<const char*>(ptr), len);
    ghostty_free(nullptr, ptr, len);
  }
  return text;
}

struct RenderState::Impl {
  GhosttyRenderState state = nullptr;
  GhosttyRenderStateRowIterator rows = nullptr;
  GhosttyRenderStateRowCells cells = nullptr;

  ~Impl() {
    if (cells != nullptr) ghostty_render_state_row_cells_free(cells);
    if (rows != nullptr) ghostty_render_state_row_iterator_free(rows);
    if (state != nullptr) ghostty_render_state_free(state);
  }
};

RenderState::RenderState() : impl_(std::make_unique<Impl>()) {
  check(ghostty_render_state_new(nullptr, &impl_->state), "ghostty_render_state_new");
  check(ghostty_render_state_row_iterator_new(nullptr, &impl_->rows),
        "ghostty_render_state_row_iterator_new");
  check(ghostty_render_state_row_cells_new(nullptr, &impl_->cells),
        "ghostty_render_state_row_cells_new");
}

RenderState::~RenderState() = default;
RenderState::RenderState(RenderState&&) noexcept = default;
RenderState& RenderState::operator=(RenderState&&) noexcept = default;

void RenderState::update(const Terminal& terminal) {
  check(ghostty_render_state_update(impl_->state, terminal.impl_->handle),
        "ghostty_render_state_update");
}

RenderSnapshot RenderState::snapshot() const {
  RenderSnapshot snapshot;
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_COLS, &snapshot.cols),
        "render_state_get(cols)");
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_ROWS, &snapshot.rows),
        "render_state_get(rows)");

  GhosttyRenderStateDirty dirty = GHOSTTY_RENDER_STATE_DIRTY_FALSE;
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_DIRTY, &dirty),
        "render_state_get(dirty)");
  switch (dirty) {
    case GHOSTTY_RENDER_STATE_DIRTY_PARTIAL:
      snapshot.dirty = RenderDirty::Partial;
      break;
    case GHOSTTY_RENDER_STATE_DIRTY_FULL:
      snapshot.dirty = RenderDirty::Full;
      break;
    case GHOSTTY_RENDER_STATE_DIRTY_FALSE:
    default:
      snapshot.dirty = RenderDirty::Clean;
      break;
  }

  GhosttyRenderStateColors colors = GHOSTTY_INIT_SIZED(GhosttyRenderStateColors);
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_COLORS, &colors),
        "render_state_get(colors)");
  snapshot.colors.background = to_color(colors.background);
  snapshot.colors.foreground = to_color(colors.foreground);
  if (colors.cursor_has_value) snapshot.colors.cursor = to_color(colors.cursor);
  for (std::size_t i = 0; i < snapshot.colors.palette.size(); ++i) {
    snapshot.colors.palette[i] = to_color(colors.palette[i]);
  }

  GhosttyRenderStateCursor cursor = GHOSTTY_INIT_SIZED(GhosttyRenderStateCursor);
  check(ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_CURSOR, &cursor),
        "render_state_get(cursor)");
  snapshot.cursor.viewport_has_value = cursor.viewport_has_value;
  if (cursor.viewport_has_value) {
    snapshot.cursor.x = cursor.viewport_x;
    snapshot.cursor.y = cursor.viewport_y;
    snapshot.cursor.wide_tail = cursor.wide_tail;
  }
  snapshot.cursor.visible = cursor.visible;
  snapshot.cursor.blinking = cursor.blinking;
  snapshot.cursor.password_input = cursor.password_input;
  snapshot.cursor.style = to_cursor_style(cursor.visual_style);

  check(
      ghostty_render_state_get(impl_->state, GHOSTTY_RENDER_STATE_DATA_ROW_ITERATOR, &impl_->rows),
      "render_state_get(row_iterator)");

  while (ghostty_render_state_row_iterator_next(impl_->rows)) {
    Row row;
    bool row_dirty = false;
    check(ghostty_render_state_row_get(impl_->rows, GHOSTTY_RENDER_STATE_ROW_DATA_VIEWPORT_Y,
                                       &row.viewport_y),
          "render_state_row_get(viewport_y)");
    check(
        ghostty_render_state_row_get(impl_->rows, GHOSTTY_RENDER_STATE_ROW_DATA_DIRTY, &row_dirty),
        "render_state_row_get(dirty)");
    row.dirty = row_dirty;
    check(ghostty_render_state_row_get(impl_->rows, GHOSTTY_RENDER_STATE_ROW_DATA_CELLS,
                                       &impl_->cells),
          "render_state_row_get(cells)");
    while (ghostty_render_state_row_cells_next(impl_->cells)) {
      Cell cell;
      GhosttyStyle style{};
      check(ghostty_render_state_row_cells_get(impl_->cells,
                                               GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_STYLE, &style),
            "render_state_row_cells_get(style)");
      cell.style = to_style(style);
      GhosttyCell raw = 0;
      check(ghostty_render_state_row_cells_get(impl_->cells,
                                               GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_RAW, &raw),
            "render_state_row_cells_get(raw)");
      GhosttyCellWide wide = GHOSTTY_CELL_WIDE_NARROW;
      check(ghostty_cell_get(raw, GHOSTTY_CELL_DATA_WIDE, &wide), "ghostty_cell_get(wide)");
      cell.width = to_cell_width(wide);
      bool selected = false;
      check(ghostty_render_state_row_cells_get(
                impl_->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_SELECTED, &selected),
            "render_state_row_cells_get(selected)");
      cell.selected = selected;
      cell.graphemes = cell_text(impl_->cells);
      row.cells.push_back(std::move(cell));
    }
    snapshot.grid.push_back(std::move(row));
  }

  return snapshot;
}

}  // namespace zordak
