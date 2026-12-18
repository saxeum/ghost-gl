#pragma once

#include <array>

namespace ghost_gl {

inline constexpr int kDefaultZoomPx = 40;
inline constexpr std::array<int, 18> kZoomLevels{12, 14, 16, 18, 20, 24,  28,  32,  40,
                                                 48, 56, 64, 80, 96, 120, 144, 168, 200};

/// Returns the next larger zoom level, or the largest level if already at max.
[[nodiscard]] int next_zoom(int current_px);

/// Returns the next smaller zoom level, or the smallest level if already at min.
[[nodiscard]] int previous_zoom(int current_px);

/// Centers the content in the viewport.
void center_pan(float& pan_x, float& pan_y, int viewport_width, int viewport_height,
                int content_width, int content_height);

/// Clamps pan so the content stays inside the viewport when smaller than it, or
/// the viewport stays inside the content when content is larger.
void clamp_pan(float& pan_x, float& pan_y, int viewport_width, int viewport_height,
               int content_width, int content_height);

/// Keeps the content point under the viewport center fixed across a content or
/// viewport resize, then leaves clamping to clamp_pan.
void preserve_center(int old_viewport_width, int old_viewport_height, int new_viewport_width,
                     int new_viewport_height, int old_content_width, int old_content_height,
                     int new_content_width, int new_content_height, float& pan_x, float& pan_y);

}  // namespace ghost_gl
