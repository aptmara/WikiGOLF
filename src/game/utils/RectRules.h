#pragma once
/**
 * @file RectRules.h
 * @brief 画面上の矩形と点の当たり判定
 * @details 矩形は左上 (x, y) と幅・高さで表す。境界の扱いが違う 2 つの関数を用意し、
 *          呼び出し側が今までの挙動を保てるようにしている。
*/

namespace game::utils {

/**
 * @brief 点が矩形の内側または境界上にあるかを返します（4 辺とも含む）。
 * @param x 矩形の左端
 * @param y 矩形の上端
 * @param width 矩形の幅
 * @param height 矩形の高さ
 * @param px 点のx座標
 * @param py 点のy座標
*/
inline bool Contains(float x, float y, float width, float height, float px,
                     float py) {
  return px >= x && px <= x + width && py >= y && py <= y + height;
}

/**
 * @brief 点が矩形の内側にあるかを返します（左・上の辺は含み、右・下の辺は含まない）。
 * @details 隣り合う矩形を並べたとき、境界上の点がどちらか一方にだけ属する。
 *          幅か高さが 0 以下の矩形には、どの点も含まれない。
*/
inline bool ContainsHalfOpen(float x, float y, float width, float height,
                             float px, float py) {
  return width > 0.0f && px >= x && px < x + width && py >= y &&
         py < y + height;
}

} // namespace game::utils
