#pragma once
/**
 * @file BallReactionRules.h
 * @brief 物理の出来事から、鳴らす音と出す演出を決める規則（副作用なし）
 * @details 音や演出の再生は BallReactions が行う。ここは値を返すだけなので単体でテストできる。
*/

#include "PhysicsEvents.h"
#include <string>

namespace game::systems {

// ---- 着地の効果音・演出 ----
/// ラフに落ちたときの効果音の音量倍率
constexpr float kRoughImpactVolumeScale = 0.8f;
/// グリーンに落ちたときの効果音のピッチ（硬い地面らしく高めにする）
constexpr float kGreenImpactPitch = 1.1f;
/// 衝突速度 [m/s] がこれを超えたら波紋を出す（バンカーを除く）
constexpr float kRippleMinImpactSpeed = 3.0f;
/// 波紋の半径 = 球の半径 * この倍率
constexpr float kRippleRadiusScale = 8.0f;

// ---- 転がり音 ----
/// この速さ [m/s] 以下、または接地していなければ転がり音を止める
constexpr float kRollingSoundMinSpeed = 0.5f;
/// 転がり音の音量が最大になる速さ [m/s]
constexpr float kRollingSoundFullSpeed = 20.0f;
/// 転がり音の最大音量
constexpr float kRollingSoundMaxVolume = 0.4f;
/// 転がり音のピッチへ「速さ / この値」を足す
constexpr float kRollingSoundPitchSpeedDivisor = 40.0f;

// ---- カップ接近のスローモーション ----
/// スローモーションの速度倍率の基準値（カップの中心で最小）
constexpr float kHoleSlowScaleBase = 0.35f;
/// スローモーションの速度倍率が、カップの縁に向かって増える幅
constexpr float kHoleSlowScaleRange = 0.25f;
/// スローモーションの継続時間の基準値 [s]
constexpr float kHoleSlowDurationBase = 0.5f;
/// スローモーションの継続時間が、カップの中心に近いほど延びる幅 [s]
constexpr float kHoleSlowDurationRange = 0.4f;

struct LandingSound {
  std::string name;
  float volume = 0.0f;
  float pitch = 1.0f;
};

struct RollingSound {
  bool stop = true; ///< true なら転がり音を止める（以下の値は使わない）
  std::string name;
  float volume = 0.0f;
  float pitch = 0.0f;
};

struct SlowMotion {
  float duration = 0.0f; ///< [s]
  float scale = 1.0f;
};

LandingSound DecideLandingSound(const BallLanded &landed);
RollingSound DecideRollingSound(const BallRolled &rolled);
bool ShouldShowRipple(const BallLanded &landed);
float RippleRadius(const BallLanded &landed);
SlowMotion DecideCupSlowMotion(const BallNearedCup &neared);

} // namespace game::systems
