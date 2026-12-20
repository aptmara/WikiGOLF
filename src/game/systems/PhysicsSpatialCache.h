#pragma once
/**
 * @file PhysicsSpatialCache.h
 * @brief 物理の近傍検索用データ（ホール・静的ボックスの格子）と再構築条件
 * @details MoveBalls が world の共有データとして持つため、呼ぶ側から完全な型が見える場所に置く。
*/

#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "../utils/GolfCupPhysics.h"
#include "../../ecs/EntitiesWith.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace game::systems {

struct TerrainData;

/** @brief 動的・静的の剛体を引く窓口（Collider は読むだけ）*/
using PhysicsBodies =
    ecs::EntitiesWith<game::components::Transform, game::components::RigidBody,
                      const game::components::Collider>;

/**
 * @brief ホールの吸引判定に必要な情報です。
*/
struct HoleInfo {
  ecs::Entity entity = ecs::NULL_ENTITY;
  DirectX::XMVECTOR position = DirectX::XMVectorZero();
  DirectX::XMFLOAT3 positionFloat = {0.0f, 0.0f, 0.0f};
  float radius = 0.0f;
  float gravity = 0.0f;
  float suctionRange = 0.0f;
  game::physics::GolfCupShape cup; ///< カップ形状（position.y が縁の高さ）
};

/**
 * @brief 格子座標からハッシュキーを生成します。
 */
int64_t MakeGridKey(int x, int z);

/**
 * @brief ワールド座標から格子インデックスを算出します。
 */
int GridCoord(float value, float cellSize);

/**
 * @brief ホールを格子状に分類して近傍検索を高速化します。
*/
struct HoleSpatialGrid {
  float cellSize = 5.0f;
  std::vector<HoleInfo> holes;
  std::unordered_map<int64_t, std::vector<uint32_t>> cells;

  void Build(const std::vector<HoleInfo> &source);

  template <typename Func>
  void Query(float x, float z, float radius, Func &&func) const {
    int minX = GridCoord(x - radius, cellSize);
    int maxX = GridCoord(x + radius, cellSize);
    int minZ = GridCoord(z - radius, cellSize);
    int maxZ = GridCoord(z + radius, cellSize);
    for (int cellZ = minZ; cellZ <= maxZ; ++cellZ) {
      for (int cellX = minX; cellX <= maxX; ++cellX) {
        auto it = cells.find(MakeGridKey(cellX, cellZ));
        if (it == cells.end()) {
          continue;
        }
        for (uint32_t index : it->second) {
          func(holes[index]);
        }
      }
    }
  }
};

/**
 * @brief 静的ボックスを格子状に分類して近傍検索を高速化します。
*/
struct StaticBodySpatialGrid {
  float cellSize = 8.0f;
  std::vector<ecs::Entity> bodies;
  std::unordered_map<int64_t, std::vector<uint32_t>> cells;

  void Build(const PhysicsBodies &bodyAccess,
             const std::vector<ecs::Entity> &source);

  template <typename Func>
  void Query(float x, float z, float radius, Func &&func) const {
    std::vector<uint32_t> emitted;
    int minX = GridCoord(x - radius, cellSize);
    int maxX = GridCoord(x + radius, cellSize);
    int minZ = GridCoord(z - radius, cellSize);
    int maxZ = GridCoord(z + radius, cellSize);
    for (int cellZ = minZ; cellZ <= maxZ; ++cellZ) {
      for (int cellX = minX; cellX <= maxX; ++cellX) {
        auto it = cells.find(MakeGridKey(cellX, cellZ));
        if (it == cells.end()) {
          continue;
        }
        for (uint32_t index : it->second) {
          if (std::find(emitted.begin(), emitted.end(), index) !=
              emitted.end()) {
            continue;
          }
          emitted.push_back(index);
          func(bodies[index]);
        }
      }
    }
  }
};

/**
 * @brief 物理空間の再構築条件と検索データを保持します。
*/
struct PhysicsSpatialCache {
  const TerrainData *terrainIdentity = nullptr;
  std::string pageIdentity;
  size_t holeCount = (std::numeric_limits<size_t>::max)();
  ecs::Entity firstHole = ecs::NULL_ENTITY;
  ecs::Entity lastHole = ecs::NULL_ENTITY;
  HoleSpatialGrid holeGrid;
  StaticBodySpatialGrid staticBodyGrid;
  float maxHoleQueryRange = 0.5f;
};

} // namespace game::systems
