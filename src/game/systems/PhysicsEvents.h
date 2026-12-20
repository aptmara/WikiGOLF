#pragma once
/**
 * @file PhysicsEvents.h
 * @brief 物理が「何が起きたか」だけを伝える出来事
 * @details 音・演出・実績へのつなぎは物理の外（BallReactions）で決める。
*/

#include "../components/WikiComponents.h"
#include <DirectXMath.h>

namespace game::systems {

/** @brief 球が地面へ一定以上の速さで落ちた*/
struct BallLanded {
  DirectX::XMFLOAT3 position = {0.0f, 0.0f, 0.0f}; ///< 着地点（高さは見た目の地表）
  game::components::TerrainMaterial material =
      game::components::TerrainMaterial::Fairway;
  float strength = 0.0f;    ///< 着地の強さ（0..1）
  float impactSpeed = 0.0f; ///< 地面の法線方向の衝突速度 [m/s]
  float ballRadius = 0.0f;  ///< 当たり判定の球の半径 [m]
};

/** @brief ボールの転がり状態（最後のサブステップごと、30Hzまで）*/
struct BallRolled {
  bool isGrounded = false;
  float speed = 0.0f; ///< [m/s]
  game::components::TerrainMaterial material =
      game::components::TerrainMaterial::Fairway;
};

/** @brief ボールがカップの吸引範囲に入った（前回から一定時間あいている場合のみ）*/
struct BallNearedCup {
  float normalized = 0.0f; ///< カップまでの距離の割合（0=中心、1=吸引範囲の縁）
};

/** @brief ボールがOB地形（水・溶岩など）で止まった*/
struct BallStoppedInHazard {
  game::components::TerrainMaterial material =
      game::components::TerrainMaterial::Fairway;
};

} // namespace game::systems
