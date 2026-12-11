#pragma once
/**
 * @file UICustomDraw.h
 * @brief 描き方を呼び出し側が決める UI 要素（Direct2D で直接描く）
 */

#include <functional>

namespace graphics {
class TextRenderer;
}

namespace game::components {

/**
 * @brief UIText / UIImage と同じ層の並びに混ぜて描く、自由な描画 1 つ分
 * @details draw は UIRenderSystem の描画中（BeginDraw 〜 EndDraw の間）に呼ばれる。
 *          perspectiveGroup を指定すると、そのまとまりと同じ傾いた面に描かれる
 *          （描画先と座標は UIText と同じ仮想解像度）。
 */
struct UICustomDraw {
  std::function<void(graphics::TextRenderer &)> draw;
  int layer = 0;
  /** @brief 傾けて描くまとまりの番号（0 = 傾けない） */
  int perspectiveGroup = 0;
  bool visible = true;
};

} // namespace game::components
