#pragma once
/**
 * @file GameplayPhysicsConstants.h
 * @brief GameplayPhysicsConstants クラスおよび関連定義
*/

namespace game::physics {

// Physics/hit-detection radius. Kept independent of kBallVisualScale below so
// the ball can be made to look bigger or smaller without changing collision,
// placement, or prediction behavior (all of which use this constant).
constexpr float kBallRadius = 0.04f;

// builtin/sphere has a radius of 0.5, so a uniform scale of 0.08 would make
// the ball's visible size match kBallRadius exactly. Deliberately larger than
// that here so the ball reads clearly on screen while the actual hit
// detection stays at kBallRadius above.
constexpr float kBallVisualScale = 0.128f;

// The article texture overlay is the surface the player actually sees.
// Physics, placement, prediction, and contact effects use the same height.
constexpr float kTerrainVisualSurfaceOffset = 0.02f;

constexpr float kMaxSimulationDeltaTime = 0.033f;

// 以下は本番の物理（PhysicsSystemSimulation.cpp）と打球予測
// （TrajectorySimulation.h）で共有する定数。値がずれると予測線と実際の
// 打球が食い違うため、必ずここを参照すること。

/// 重力加速度の大きさ [m/s^2]（下向きに作用する）
constexpr float kGravity = 9.8f;

/// 空気抵抗の係数 K。抵抗力 = K * drag * speed^2 [N 相当]
constexpr float kAirDragCoefficient = 0.000876f;

/// 風速 [m/s] から風による加速度 [m/s^2] への倍率
constexpr float kWindForceScale = 0.1f;

/// 質量で割るときの下限 [kg]（0 除算の防止）
constexpr float kMinBodyMass = 0.001f;

/// 接地中にこの速さ [m/s] 未満かつ kSettleFlatness より平坦なら静止させる
constexpr float kSettleSpeed = 0.03f;

/// 低速停止の判定に使う地面の平坦度（法線の Y 成分、0..1）
constexpr float kSettleFlatness = 0.90f;

/// 摩擦減速後にこの速さ [m/s] 未満なら極低速として停止させる
constexpr float kCreepStopSpeed = 0.02f;

/// 積分後にこの速さ [m/s] 未満で接地かつ kRestFlatness より平坦なら停止とみなす
constexpr float kRestSpeed = 0.008f;

/// 停止判定に使う地面の平坦度（法線の Y 成分、0..1）
constexpr float kRestFlatness = 0.98f;

/// 空気抵抗を計算する最低速度 [m/s]（これ以下では抵抗を加えない）
constexpr float kDragMinSpeed = 0.001f;

/// 接地中の静止摩擦チェックで「ほぼ停止」とみなす速さ [m/s]
constexpr float kStaticHoldSpeed = 0.05f;

/// 静止摩擦の限界加速度 = 転がり摩擦加速度 * この倍率
constexpr float kStaticFrictionMargin = 1.2f;

/// 0 除算を避けるためのベクトル長のしきい値 [m または m/s]
constexpr float kLengthEpsilon = 0.0001f;

/// 地面法線の Y 成分の下限（めり込み解消で法線 Y による割り算の暴走を防ぐ）
constexpr float kMinGroundNormalY = 0.1f;

/// 着地時の反発の倍率。反発量 = 反発係数 * この値
constexpr float kBounceRestitutionScale = 0.5f;

/// 接地とみなす余裕 [m] の下限（めり込み量がこの範囲の負側でも接地扱い）
constexpr float kGroundContactMarginMin = 0.002f;

/// 接地とみなす余裕の、球の半径に対する割合（kGroundContactMarginMin との大きい方を使う）
constexpr float kGroundContactMarginRadiusRatio = 0.15f;

/// 転がり摩擦スケールの下限。これ未満または非有限なら 1.0 として扱う
constexpr float kMinRollingFrictionScale = 0.05f;

/// 転がり摩擦で指数減衰へ切り替え始める速さ [m/s]（これ以下は線形減衰）
constexpr float kFrictionBlendStartSpeed = 1.0f;

/// 線形減衰から指数減衰へブレンドする速さの幅 [m/s]
constexpr float kFrictionBlendSpeedRange = 4.0f;

inline float ToVisualSurfaceHeight(float terrainHeight) {
  return terrainHeight + kTerrainVisualSurfaceOffset;
}

} // namespace game::physics
