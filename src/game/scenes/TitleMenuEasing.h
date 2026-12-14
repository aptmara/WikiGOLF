#pragma once
#include <algorithm>

namespace game::scenes::title_menu {
/** @brief 横座標 t に対応する3次ベジェ曲線の縦座標を二分法で求める。 */
inline float CubicBezier(float x1, float y1, float x2, float y2, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  float lo = 0.0f, hi = 1.0f, s = t;
  for (int i = 0; i < 24; ++i) {
    s = 0.5f * (lo + hi);
    const float inv = 1.0f - s;
    const float x = 3.0f * inv * inv * s * x1 + 3.0f * inv * s * s * x2 + s * s * s;
    if (x < t) {
      lo = s;
    } else {
      hi = s;
    }
  }
  const float inv = 1.0f - s;
  return 3.0f * inv * inv * s * y1 + 3.0f * inv * s * s * y2 + s * s * s;
}

inline float EaseInOut(float t) {
  return CubicBezier(0.25f, 0.1f, 0.25f, 1.0f, t);
}
} // namespace game::scenes::title_menu
