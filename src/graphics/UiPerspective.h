#pragma once
/**
 * @file UiPerspective.h
 * @brief UI のまとまりを奥行き方向へ傾けて描くための設定と計算
 * @details CSS の `perspective(P) rotateY(θ)`（変形の中心は origin）と同じ見え方にする。
 *          描画側はまとまりを一度オフスクリーンへ描いてから、この行列で貼る。
 *          マウスの当たり判定は、画面上の点を傾ける前の平面へ戻して行う。
 *          座標はすべて仮想解像度（1280x720）。
 */

#include <cmath>
#include <d2d1_1.h>
#include <d2d1_1helper.h>

namespace graphics {

/** @brief 傾けて描く UI のまとまり 1 つ分の設定です。 */
struct UiPerspective {
  /** @brief オフスクリーンに描く範囲（はみ出す影や輪も含める） */
  D2D1_RECT_F bounds = {0.0f, 0.0f, 0.0f, 0.0f};
  float originX = 0.0f;     ///< 回転の中心 X
  float originY = 0.0f;     ///< 回転の中心 Y
  float rotateYDeg = 0.0f;  ///< 縦軸まわりの回転（正で右端が奥へ下がる）
  float perspective = 1000.0f; ///< 視点までの距離（CSS の perspective）

#ifdef WIKIGOLF_DEBUG_TOOLS
  float debugOffsetX = 0.0f;
  float debugOffsetY = 0.0f;
  float debugScale = 1.0f;
#endif

  /** @brief 平面上の点を画面へ写す行列（行ベクトル、仮想座標） */
  D2D1_MATRIX_4X4_F Matrix() const {
    using M = D2D1::Matrix4x4F;
#ifdef WIKIGOLF_DEBUG_TOOLS
    return M::Translation(-originX, -originY, 0.0f) *
           M::Scale(debugScale, debugScale, 1.0f) * M::RotationY(rotateYDeg) *
           M::PerspectiveProjection(perspective) *
           M::Translation(originX + debugOffsetX, originY + debugOffsetY, 0.0f);
#else
    return M::Translation(-originX, -originY, 0.0f) * M::RotationY(rotateYDeg) *
           M::PerspectiveProjection(perspective) *
           M::Translation(originX, originY, 0.0f);
#endif
  }

  /** @brief 平面上の点 (x, y) が画面のどこに写るかを求めます。 */
  bool Project(float x, float y, float &outX, float &outY) const {
    const D2D1_MATRIX_4X4_F m = Matrix();
    const float X = x * m._11 + y * m._21 + m._41;
    const float Y = x * m._12 + y * m._22 + m._42;
    const float W = x * m._14 + y * m._24 + m._44;
    if (std::fabs(W) < 1.0e-6f) return false;
    outX = X / W;
    outY = Y / W;
    return true;
  }

  /**
   * @brief 画面上の点が、傾ける前の平面のどこに当たるかを求めます。
   * @details 平面 z=0 の写像は 3x3 の射影変換なので、その逆行列で戻す。
   */
  bool Unproject(float sx, float sy, float &outX, float &outY) const {
    const D2D1_MATRIX_4X4_F m = Matrix();
    // [x y 1] * H = [X Y W]
    const float h[3][3] = {{m._11, m._12, m._14},
                           {m._21, m._22, m._24},
                           {m._41, m._42, m._44}};
    const float det = h[0][0] * (h[1][1] * h[2][2] - h[1][2] * h[2][1]) -
                      h[0][1] * (h[1][0] * h[2][2] - h[1][2] * h[2][0]) +
                      h[0][2] * (h[1][0] * h[2][1] - h[1][1] * h[2][0]);
    if (std::fabs(det) < 1.0e-9f) return false;
    const float inv = 1.0f / det;
    float g[3][3];
    g[0][0] = (h[1][1] * h[2][2] - h[1][2] * h[2][1]) * inv;
    g[0][1] = (h[0][2] * h[2][1] - h[0][1] * h[2][2]) * inv;
    g[0][2] = (h[0][1] * h[1][2] - h[0][2] * h[1][1]) * inv;
    g[1][0] = (h[1][2] * h[2][0] - h[1][0] * h[2][2]) * inv;
    g[1][1] = (h[0][0] * h[2][2] - h[0][2] * h[2][0]) * inv;
    g[1][2] = (h[0][2] * h[1][0] - h[0][0] * h[1][2]) * inv;
    g[2][0] = (h[1][0] * h[2][1] - h[1][1] * h[2][0]) * inv;
    g[2][1] = (h[0][1] * h[2][0] - h[0][0] * h[2][1]) * inv;
    g[2][2] = (h[0][0] * h[1][1] - h[0][1] * h[1][0]) * inv;
    const float X = sx * g[0][0] + sy * g[1][0] + g[2][0];
    const float Y = sx * g[0][1] + sy * g[1][1] + g[2][1];
    const float W = sx * g[0][2] + sy * g[1][2] + g[2][2];
    if (std::fabs(W) < 1.0e-6f) return false;
    outX = X / W;
    outY = Y / W;
    return true;
  }
};

} // namespace graphics
