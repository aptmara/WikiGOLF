#pragma once
/**
 * @file ScreenConstants.h
 * @brief UI の仮想解像度（1280x720）の定義
 * @details UI・HUD の配置、テキスト描画（TextRenderer）、マウス座標の変換（Input）、
 *          ワールド座標の投影（CameraProjection）が、この値を共通で参照する。
*/

namespace core {

/** @brief UI の仮想解像度の幅*/
inline constexpr float kVirtualScreenWidth = 1280.0f;
/** @brief UI の仮想解像度の高さ*/
inline constexpr float kVirtualScreenHeight = 720.0f;

} // namespace core
