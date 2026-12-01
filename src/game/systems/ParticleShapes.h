#pragma once
/**
 * @file ParticleShapes.h
 * @brief パーティクルの形の番号（C++ 側の定義）
 * @details MeshRenderer::customFlags.x に形の番号、.y に形ごとの値を入れて渡す。
 *          シェーダー側の定義は Assets/shaders/ParticleShapes.hlsli（kParticleShape*）。
 *          番号を足したり変えたりするときは両方を揃える。
 */

namespace game::particle {

/** @brief 粒子の形の番号（customFlags.x。ParticleShapes.hlsli と揃える）*/
namespace shape {
constexpr float kNone = 0.0f;       ///< 柔らかい円（variant が立つと十字の星）
constexpr float kSoftCloud = 1.0f;  ///< 砂煙・冷気・岩粉・水煙・黒煙
constexpr float kIceShard = 2.0f;   ///< 氷片
constexpr float kWaterDrop = 3.0f;  ///< 水滴
constexpr float kEmber = 4.0f;      ///< 火の粉
constexpr float kGroundRing = 5.0f; ///< 接地リング（variant が輪の細さ 0〜1）
constexpr float kGrassBlade = 6.0f; ///< 芝の葉
constexpr float kImpactHalo = 7.0f; ///< 打撃の光輪
constexpr float kTrail = 8.0f;      ///< 軌跡
} // namespace shape

/** @brief 形ごとの値の番号（customFlags.y。立てると意味を持つもの）*/
namespace variant {
constexpr float kDefault = 0.0f;   ///< 何も立てない
constexpr float kCrossStar = 1.0f; ///< shape::kNone: 十字の星・グリント
constexpr float kDenseCore = 1.0f; ///< shape::kSoftCloud: 芯を濃くする
} // namespace variant

} // namespace game::particle
