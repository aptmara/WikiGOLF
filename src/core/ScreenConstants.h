#pragma once
/**
 * @file ScreenConstants.h
 * @brief UI の仮想解像度（1280x720）の定義
 * @details マウス座標の変換（Input）、HUD の配置、ワールド座標の投影が同じ値を参照する。
*/

namespace core {

/** @brief UI の仮想解像度の幅（TextRenderer / Input / CameraProjection 共通）*/
inline constexpr float kVirtualScreenWidth = 1280.0f;
/** @brief UI の仮想解像度の高さ*/
inline constexpr float kVirtualScreenHeight = 720.0f;

} // namespace core
