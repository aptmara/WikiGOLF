#pragma once
/**
 * @file ResultSceneRandom.h
 * @brief リザルト画面の演出用の乱数ヘルパー
 * @details 花火や画面の揺れなど、見た目だけに使う乱数。再現性は要らないため、
 *          C 標準の rand() をそのまま使う。
*/

#include <cstdlib>

namespace game::scenes::result_scene_detail {

/** @brief minValue 以上 maxValue 未満の一様な乱数を返します。*/
inline float RandomRange(float minValue, float maxValue) {
  const float unit =
      static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX) + 1.0f);
  return minValue + (maxValue - minValue) * unit;
}

/** @brief 0 を中心にした -0.5 以上 0.5 未満の乱数を返します。*/
inline float RandomCentered() { return RandomRange(-0.5f, 0.5f); }

} // namespace game::scenes::result_scene_detail
