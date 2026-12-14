#pragma once
/** @file TitleMenuDrawing.h
 * @brief 検索欄とプレビューの座標変換、文字スタイル、透過レイヤーの操作。
 */
#include "../../graphics/TextRenderer.h"
#include <algorithm>

namespace game::scenes::title_menu {
inline D2D1::Matrix3x2F AsMatrix(const D2D1_MATRIX_3X2_F &m) {
  return *reinterpret_cast<const D2D1::Matrix3x2F *>(&m);
}

inline D2D1_COLOR_F WithAlpha(const D2D1_COLOR_F &c, float a) {
  return D2D1::ColorF(c.r, c.g, c.b, c.a * a);
}

inline graphics::TextStyle TextOf(const char *family, float size, const D2D1_COLOR_F &color,
                                  graphics::TextAlign align = graphics::TextAlign::Left) {
  graphics::TextStyle s;
  s.fontFamily = family;
  s.fontSize = size;
  s.color = {color.r, color.g, color.b, color.a};
  s.align = align;
  return s;
}

inline bool PushFade(graphics::TextRenderer &tr, float opacity) {
  auto *d2d = tr.GetD2DContext();
  if (!d2d || opacity >= 0.999f) {
    return false;
  }
  d2d->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr,
                                        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                        std::clamp(opacity, 0.0f, 1.0f)),
                 nullptr);
  return true;
}
inline void PopLayer(graphics::TextRenderer &tr) {
  tr.GetD2DContext()->PopLayer();
}
} // namespace game::scenes::title_menu
