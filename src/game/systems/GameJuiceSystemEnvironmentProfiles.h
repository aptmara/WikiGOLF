#pragma once
/**
 * @file GameJuiceSystemEnvironmentProfiles.h
 * @brief 環境粒子（着地・転がりで舞う砂煙や欠片）の材質ごとの設定表
 * @details 粒 1 種類ぶんの設定を EnvParticleLook にまとめ、材質ごとに
 *          「霧・粉・煙（soft）」と「欠片・滴・火の粉（hard）」の 2 種類を並べる。
 *          処理は GameJuiceSystemEnvironment.cpp が表を引いて行う。
 *          数値の列は「基本値, 入力の係数, 乱数の幅」の順（EnvParticleRange）。
 *          入力は着地では衝撃の強さ（strength）、転がりではボール速度の割合（speed01）。
*/

#include "GameJuiceSystem.h"
#include "GameJuiceVisualRules.h"
#include "ParticleShapes.h"
#include "../components/MeshRenderer.h"
#include <DirectXMath.h>

namespace game::systems::env_particle {

/**
 * @brief 「基本値 + 入力 × 係数 + 乱数 × 幅」で決まる数値
 * @details 乱数の幅が 0 のときは乱数を引かない（引く回数まで元の式と揃えるため）。
*/
struct EnvParticleRange {
  float base = 0.0f;      ///< 基本値
  float perInput = 0.0f;  ///< 入力にかける係数
  float randWidth = 0.0f; ///< 0〜1 の乱数にかける幅

  /** @brief 入力から値を求める（式の順序は「基本値 + 入力×係数」のあとに乱数を足す）*/
  float Eval(float input) const {
    float value = base + input * perInput;
    if (randWidth > 0.0f) {
      value += juice_detail::Rand01() * randWidth;
    }
    return value;
  }
};

/** @brief 粒 1 種類ぶんの見た目と寿命の設定 */
struct EnvParticleLook {
  EnvironmentParticleKind kind;     ///< 更新処理が見る粒の種類
  const char *meshName;             ///< メッシュ名
  bool usesParticleShader;          ///< true: Particle シェーダー、false: Basic シェーダー
  game::components::BlendMode blendMode; ///< ブレンド（Opaque 以外は半透明として描く）
  float shapeId;                    ///< 粒の形の番号（ParticleShapes.h の shape）
  DirectX::XMFLOAT4 color;          ///< 基本色
  DirectX::XMFLOAT3 colorRandWeight; ///< 色の RGB に足す乱数の重み
  float colorRandWidth;             ///< 色に足す乱数の幅（0 なら乱数を引かない。重みが 0 でも幅があれば引く）
  EnvParticleRange scale;           ///< 粒の大きさ
  DirectX::XMFLOAT3 scaleRatio;     ///< 大きさに対する x, y, z の比
  EnvParticleRange lifetime;        ///< 寿命[秒]
  EnvParticleRange velocityY;       ///< 上向きの初速[m/s]
};

namespace shape = game::particle::shape;
using game::components::BlendMode;

// ---------------------------------------------------------------------------
// 着地（TriggerMaterialEffect）
// ---------------------------------------------------------------------------

/** @brief 着地の砂以外の材質の設定（粒の 1/softEvery が soft、残りが hard）*/
struct EnvBurstProfile {
  int softEvery;               ///< k % softEvery == 0 の粒を soft にする
  EnvParticleLook soft;        ///< 霧・粉・煙
  EnvParticleLook hard;        ///< 欠片・滴・火の粉
  EnvParticleRange radial;     ///< 水平方向の初速[m/s]
  DirectX::XMFLOAT3 spin;      ///< 回転速度の幅（0 なら回さず、乱数も引かない）
};

inline constexpr EnvBurstProfile kBurstIce = {
    4,
    {EnvironmentParticleKind::IceMist, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.66f, 0.93f, 1.14f, 0.42f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.12f, 0.14f, 0.0f}, {1.0f, 0.48f, 1.0f}, {0.72f, 0.0f, 0.38f},
     {0.18f, 0.0f, 0.35f}},
    {EnvironmentParticleKind::IceShard, "builtin/quad", true, BlendMode::Add,
     shape::kIceShard, {0.62f, 1.18f, 1.48f, 0.95f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.025f, 0.045f, 0.025f}, {0.35f, 2.8f, 0.75f}, {0.48f, 0.0f, 0.42f},
     {1.5f, 3.5f, 1.8f}},
    {1.2f, 5.0f, 2.0f},
    {32.0f, 38.0f, 32.0f}};

inline constexpr EnvBurstProfile kBurstStone = {
    5,
    {EnvironmentParticleKind::StoneDust, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.48f, 0.45f, 0.41f, 0.58f}, {1.0f, 1.0f, 1.0f}, 0.16f,
     {0.11f, 0.13f, 0.0f}, {1.0f, 0.42f, 1.0f}, {0.70f, 0.0f, 0.38f},
     {0.25f, 0.0f, 0.45f}},
    {EnvironmentParticleKind::StoneChip, "builtin/rock", false, BlendMode::Opaque,
     shape::kNone, {0.31f, 0.30f, 0.29f, 1.0f}, {1.0f, 1.0f, 1.0f}, 0.16f,
     {0.035f, 0.055f, 0.035f}, {1.35f, 0.8f, 1.0f}, {0.62f, 0.0f, 0.48f},
     {1.2f, 3.2f, 1.5f}},
    {1.0f, 4.2f, 1.6f},
    {24.0f, 30.0f, 24.0f}};

inline constexpr EnvBurstProfile kBurstWater = {
    4,
    {EnvironmentParticleKind::WaterMist, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.40f, 0.76f, 1.02f, 0.42f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.13f, 0.15f, 0.0f}, {1.0f, 0.38f, 1.0f}, {0.55f, 0.0f, 0.30f},
     {0.25f, 0.0f, 0.40f}},
    {EnvironmentParticleKind::WaterDrop, "builtin/quad", true, BlendMode::Add,
     shape::kWaterDrop, {0.24f, 0.82f, 1.46f, 0.90f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.025f, 0.035f, 0.022f}, {0.60f, 1.7f, 0.60f}, {0.58f, 0.0f, 0.42f},
     {2.0f, 4.0f, 2.2f}},
    {1.7f, 5.8f, 2.2f},
    {0.0f, 0.0f, 0.0f}};

// 溶岩は「煙」でも色の乱数（heat）を 1 回引く。元の乱数の並びを保つため幅 0.34 を置き、重みだけ 0 にしている
inline constexpr EnvBurstProfile kBurstLava = {
    4,
    {EnvironmentParticleKind::LavaSmoke, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.18f, 0.11f, 0.08f, 0.66f}, {0.0f, 0.0f, 0.0f}, 0.34f,
     {0.14f, 0.18f, 0.0f}, {1.0f, 0.68f, 1.0f}, {0.95f, 0.0f, 0.55f},
     {0.65f, 0.0f, 0.75f}},
    {EnvironmentParticleKind::Ember, "builtin/quad", true, BlendMode::Add,
     shape::kEmber, {1.65f, 0.30f, 0.025f, 1.0f}, {0.0f, 1.0f, 0.0f}, 0.34f,
     {0.022f, 0.040f, 0.025f}, {0.5f, 2.2f, 0.5f}, {0.64f, 0.0f, 0.55f},
     {1.9f, 4.4f, 2.0f}},
    {1.0f, 4.4f, 1.8f},
    {28.0f, 36.0f, 28.0f}};

/** @brief バンカーの砂 1 種類ぶんの設定（粒の動きが他の材質と違うので別の表にしてある）*/
struct EnvSandBurstVariant {
  EnvParticleLook look;          ///< 見た目と寿命
  float horizontalSpeedRatio;    ///< 水平初速（radialSpeed）にかける比
  DirectX::XMFLOAT3 spin;        ///< 回転速度の幅（0 なら回さず、乱数も引かない）
};

inline constexpr EnvSandBurstVariant kBurstSandDust = {
    {EnvironmentParticleKind::SandDust, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {1.05f, 0.82f, 0.45f, 0.93f}, {1.0f, 0.7f, 0.35f}, 0.10f,
     {0.18f, 0.22f, 0.13f}, {1.0f, 0.72f, 1.0f}, {1.0f, 0.55f, 0.55f},
     {0.45f, 1.05f, 0.65f}},
    0.28f,
    {0.0f, 0.0f, 0.0f}};

inline constexpr EnvSandBurstVariant kBurstSandClump = {
    {EnvironmentParticleKind::SandClump, "builtin/rock", false, BlendMode::Opaque,
     shape::kNone, {0.84f, 0.63f, 0.34f, 1.0f}, {1.0f, 0.75f, 0.35f}, 0.16f,
     {0.040f, 0.050f, 0.035f}, {1.35f, 0.75f, 1.0f}, {0.72f, 0.0f, 0.48f},
     {1.4f, 3.0f, 1.2f}},
    0.72f,
    {24.0f, 30.0f, 24.0f}};

// 砂粒の大きさの比は粒ごとに乱数で決める（scaleRatio は使わない）
inline constexpr EnvSandBurstVariant kBurstSandGrain = {
    {EnvironmentParticleKind::SandGrain, "builtin/cube", false, BlendMode::Opaque,
     shape::kNone, {0.94f, 0.72f, 0.39f, 1.0f}, {1.0f, 0.72f, 0.35f}, 0.18f,
     {0.014f, 0.018f, 0.018f}, {1.0f, 1.0f, 1.0f}, {0.58f, 0.0f, 0.44f},
     {1.0f, 3.8f, 1.8f}},
    1.0f,
    {40.0f, 48.0f, 40.0f}};

// ---------------------------------------------------------------------------
// 転がり（EmitEnvironmentParticles）
// ---------------------------------------------------------------------------

/** @brief 転がりの砂以外の材質の設定（入力は speed01）*/
struct EnvEmitProfile {
  EnvParticleLook soft;        ///< 霧・粉・煙
  EnvParticleLook hard;        ///< 欠片・滴・火の粉
  float bodyDrag;              ///< ボールの進行方向の後ろへ引きずる速度の比
  EnvParticleRange side;       ///< 横へのばらつきの大きさ（これに -0.5〜0.5 の乱数をかける）
  float sideZSign;             ///< z 方向へ足す横ばらつきの向き（+1 か -1）
  DirectX::XMFLOAT3 spin;      ///< 回転速度の幅（0 なら回さず、乱数も引かない）
};

inline constexpr EnvEmitProfile kEmitIce = {
    {EnvironmentParticleKind::IceMist, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.66f, 0.92f, 1.10f, 0.30f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.075f, 0.055f, 0.0f}, {1.8f, 0.25f, 1.0f}, {0.42f, 0.0f, 0.25f},
     {0.08f, 0.0f, 0.0f}},
    {EnvironmentParticleKind::IceShard, "builtin/quad", true, BlendMode::Add,
     shape::kIceShard, {0.58f, 1.06f, 1.42f, 0.82f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.015f, 0.018f, 0.0f}, {0.30f, 2.4f, 0.55f}, {0.38f, 0.0f, 0.30f},
     {0.38f, 0.0f, 0.65f}},
    0.075f,
    {0.8f, 1.3f, 0.0f},
    1.0f,
    {30.0f, 38.0f, 30.0f}};

inline constexpr EnvEmitProfile kEmitStone = {
    {EnvironmentParticleKind::StoneDust, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.48f, 0.45f, 0.41f, 0.34f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.065f, 0.055f, 0.0f}, {1.0f, 0.30f, 1.0f}, {0.42f, 0.0f, 0.28f},
     {0.10f, 0.0f, 0.0f}},
    {EnvironmentParticleKind::StoneChip, "builtin/rock", false, BlendMode::Opaque,
     shape::kNone, {0.34f, 0.33f, 0.31f, 1.0f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.020f, 0.022f, 0.0f}, {1.3f, 0.7f, 1.0f}, {0.34f, 0.0f, 0.28f},
     {0.42f, 0.0f, 0.55f}},
    0.045f,
    {0.7f, 1.6f, 0.0f},
    -1.0f,
    {22.0f, 28.0f, 22.0f}};

inline constexpr EnvEmitProfile kEmitWater = {
    {EnvironmentParticleKind::WaterMist, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.36f, 0.70f, 0.96f, 0.30f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.075f, 0.070f, 0.0f}, {1.7f, 0.28f, 1.0f}, {0.38f, 0.0f, 0.26f},
     {0.16f, 0.0f, 0.0f}},
    {EnvironmentParticleKind::WaterDrop, "builtin/quad", true, BlendMode::Add,
     shape::kWaterDrop, {0.22f, 0.76f, 1.38f, 0.84f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.018f, 0.024f, 0.0f}, {0.55f, 1.7f, 0.55f}, {0.44f, 0.0f, 0.32f},
     {0.70f, 0.0f, 1.2f}},
    0.085f,
    {1.0f, 2.0f, 0.0f},
    -1.0f,
    {0.0f, 0.0f, 0.0f}};

// 溶岩の火の粉は緑成分だけに乱数（0〜0.25）を足す
inline constexpr EnvEmitProfile kEmitLava = {
    {EnvironmentParticleKind::LavaSmoke, "builtin/quad", true, BlendMode::Alpha,
     shape::kSoftCloud, {0.15f, 0.09f, 0.065f, 0.48f}, {0.0f, 0.0f, 0.0f}, 0.0f,
     {0.085f, 0.080f, 0.0f}, {1.0f, 0.65f, 1.0f}, {0.72f, 0.0f, 0.45f},
     {0.48f, 0.0f, 0.45f}},
    {EnvironmentParticleKind::Ember, "builtin/quad", true, BlendMode::Add,
     shape::kEmber, {1.58f, 0.42f, 0.025f, 1.0f}, {0.0f, 1.0f, 0.0f}, 0.25f,
     {0.016f, 0.022f, 0.0f}, {0.45f, 2.0f, 0.45f}, {0.52f, 0.0f, 0.42f},
     {0.95f, 0.0f, 1.25f}},
    0.055f,
    {0.8f, 1.6f, 0.0f},
    -1.0f,
    {20.0f, 28.0f, 20.0f}};

} // namespace game::systems::env_particle
