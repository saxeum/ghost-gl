#include "ghost_gl/zoom.hpp"

#include <algorithm>
#include <ranges>

namespace ghost_gl {
namespace {

float clamp_axis(float pan, int viewport, int content) {
  if (viewport <= 0 || content <= 0) {
    return pan;
  }
  const auto delta = static_cast<float>(content - viewport);
  return std::clamp(pan, std::min(0.0f, delta), std::max(0.0f, delta));
}

}  // namespace

int next_zoom(int current_px) {
  for (const int level : kZoomLevels) {
    if (level > current_px) {
      return level;
    }
  }
  return kZoomLevels.back();
}

int previous_zoom(int current_px) {
  for (const int level : std::views::reverse(kZoomLevels)) {
    if (level < current_px) {
      return level;
    }
  }
  return kZoomLevels.front();
}

void center_pan(float& pan_x, float& pan_y, int viewport_width, int viewport_height,
                int content_width, int content_height) {
  pan_x = (static_cast<float>(content_width) - static_cast<float>(viewport_width)) / 2.0f;
  pan_y = (static_cast<float>(content_height) - static_cast<float>(viewport_height)) / 2.0f;
}

void clamp_pan(float& pan_x, float& pan_y, int viewport_width, int viewport_height,
               int content_width, int content_height) {
  pan_x = clamp_axis(pan_x, viewport_width, content_width);
  pan_y = clamp_axis(pan_y, viewport_height, content_height);
}

void preserve_center(int old_viewport_width, int old_viewport_height, int new_viewport_width,
                     int new_viewport_height, int old_content_width, int old_content_height,
                     int new_content_width, int new_content_height, float& pan_x, float& pan_y) {
  if (old_content_width <= 0 || old_content_height <= 0) {
    center_pan(pan_x, pan_y, new_viewport_width, new_viewport_height, new_content_width,
               new_content_height);
    return;
  }
  if (old_viewport_width <= 0 || old_viewport_height <= 0 || new_viewport_width <= 0 ||
      new_viewport_height <= 0 || new_content_width <= 0 || new_content_height <= 0) {
    pan_x = 0.0f;
    pan_y = 0.0f;
    return;
  }
  const float center_x = (pan_x + static_cast<float>(old_viewport_width) / 2.0f) /
                         static_cast<float>(old_content_width);
  const float center_y = (pan_y + static_cast<float>(old_viewport_height) / 2.0f) /
                         static_cast<float>(old_content_height);
  pan_x = center_x * static_cast<float>(new_content_width) -
          static_cast<float>(new_viewport_width) / 2.0f;
  pan_y = center_y * static_cast<float>(new_content_height) -
          static_cast<float>(new_viewport_height) / 2.0f;
}

}  // namespace ghost_gl
