#include "zordak/zoom.hpp"

namespace zordak {

int next_zoom(int current_px) {
  for (const int level : kZoomLevels) {
    if (level > current_px) {
      return level;
    }
  }
  return kZoomLevels.back();
}

int previous_zoom(int current_px) {
  for (int i = static_cast<int>(kZoomLevels.size()) - 1; i >= 0; --i) {
    if (kZoomLevels[static_cast<std::size_t>(i)] < current_px) {
      return kZoomLevels[static_cast<std::size_t>(i)];
    }
  }
  return kZoomLevels.front();
}

}  // namespace zordak
