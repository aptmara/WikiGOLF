#pragma once
/**
 * @file PhysicsSystemInternals.h
 * @brief 物理システムの分割実装で共有する内部型と関数
*/

#include "PhysicsSystem.h"
#include "PhysicsSpatialCache.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "TerrainGenerator.h"
#include "../../ecs/World.h"
#include <algorithm>
#include <cstdint>
#include <DirectXMath.h>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace game::systems {


/**
 * @brief 地形から取得した物理情報です。
*/
struct TerrainSample {
  bool valid = false;
  float height = 0.0f;
  DirectX::XMVECTOR normal = DirectX::XMVectorSet(0, 1, 0, 0);
  uint8_t material = 0;
};

/**
 * @brief 更新対象の動的剛体をまとめた参照情報です。
*/
struct BodyInfo {
  ecs::Entity entity = ecs::NULL_ENTITY;
  game::components::Transform *t = nullptr;
  game::components::RigidBody *rb = nullptr;
  const game::components::Collider *c = nullptr;
};

/**
 * @brief 物理更新中に収集する計測値です。
*/
struct PhysicsPerfStats {
  uint32_t terrainSamples = 0;
  uint32_t holeCandidates = 0;
  uint32_t staticCandidates = 0;
  uint32_t staticChecks = 0;
};

/** @brief 浮動小数点数が非数（NaN）か判定します。 */
bool IsNaN(float value);

/** @brief ベクトル要素に非数（NaN）が含まれるか判定します。 */
bool IsVectorNaN(DirectX::XMVECTOR value);

/** @brief ゼロ除算を回避して正規化ベクトルを取得します。 */
DirectX::XMVECTOR SafeNormalize(DirectX::XMVECTOR value,
                       DirectX::XMVECTOR fallback = DirectX::XMVectorSet(0, 1, 0, 0));

/** @brief ベクトルの長さを安全に取得します。 */
float SafeLength(DirectX::XMVECTOR value);

/**
 * @brief 球とOBB（有向境界ボックス）の衝突を判定します。
 */
bool CheckSphereOBB(const DirectX::XMFLOAT3 &spherePosition, float radius,
                    const DirectX::XMFLOAT3 &boxPosition, const DirectX::XMFLOAT3 &boxSize,
                    const DirectX::XMFLOAT4 &boxRotation, DirectX::XMVECTOR &outNormal,
                    float &outDepth);

/** @brief 地形データの指定座標における高低差と法線をサンプリングします。 */
TerrainSample SampleTerrainAt(const TerrainData &terrain, float x, float z);

/** @brief ジッターテーブルから微小乱数値を取得します。 */
float GetJitterFromTable(uint32_t &cursor, float amplitude);

/**
 * @brief 1フレーム分の物理サブステップへ渡す共有状態です。
*/
struct PhysicsUpdateContext {
  float subDt = 0.0f;
  int subSteps = 0;
  DirectX::XMVECTOR gravity = DirectX::XMVectorZero();
  TerrainData *terrainData = nullptr;
  ecs::Entity terrainEntity = ecs::NULL_ENTITY;
  game::components::GolfGameState *golfState = nullptr;
  ecs::Entity ballEntity = ecs::NULL_ENTITY;
  const HoleSpatialGrid &holeGrid;
  const StaticBodySpatialGrid &staticBodyGrid;
  float maxHoleQueryRange = 0.5f;
  std::vector<BodyInfo> &dynamicBodies;
  PhysicsBodies bodies;
  ecs::EntitiesWith<const game::components::Transform,
                    const game::components::GolfHole>
      holes;
  game::components::CollisionEvents &events;
  ecs::Events<BallLanded> &landings;
  ecs::Events<BallRolled> &rolls;
  ecs::Events<BallNearedCup> &cupApproaches;
  ecs::Events<BallStoppedInHazard> &hazards;
  PhysicsPerfStats &perfStats;
  uint32_t &jitterCursor;
  float &rollingAudioTimer;
  float &holeSlowMotionCooldown;
};

/** @brief 静的コライダーとの衝突応答を解決します。 */
void ResolveStaticCollisions(PhysicsUpdateContext &frame);

/** @brief 物理サブステップの積分シミュレーションを実行します。 */
void SimulatePhysicsSubsteps(PhysicsUpdateContext &frame);

} // namespace game::systems
