#pragma once

#include <array>

namespace zordak {

inline constexpr int kDefaultZoomPx = 40;
inline constexpr std::array<int, 18> kZoomLevels{12, 14, 16, 18, 20, 24,  28,  32,  40,
                                                 48, 56, 64, 80, 96, 120, 144, 168, 200};

/// Returns the next larger zoom level, or the largest level if already at max.
[[nodiscard]] int next_zoom(int current_px);

/// Returns the next smaller zoom level, or the smallest level if already at min.
[[nodiscard]] int previous_zoom(int current_px);

}  // namespace zordak
