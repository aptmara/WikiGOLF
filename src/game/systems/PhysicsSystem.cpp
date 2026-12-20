#include "PhysicsSystemInternals.h"
/**
 * @file PhysicsSystem.cpp
 * @brief 物理計算システム（安定版）
 *
 * ゴルフゲーム向けの安定した物理シミュレーションを提供します。
 * NaN防止、地形衝突、ホール吸引を実装しています。
*/

#include "PhysicsSystem.h"
#include "../../core/Logger.h"
#include "../../core/Profiler.h"
#include "../../ecs/World.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "PhysicsFriction.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "TerrainGenerator.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

namespace game::systems {

using namespace DirectX;
using namespace game::components;

namespace {

// 球の速さ（m/s）に応じたサブステップ数
constexpr float kSlowSpeed = 0.75f;
constexpr float kFastSpeed = 8.0f;
constexpr int kSlowSubSteps = 1;
constexpr int kMidSubSteps = 2;
constexpr int kFastSubSteps = 4;

} // namespace

void MoveBalls(float dt, PhysicsBodies bodies,
               ecs::EntitiesWith<const TerrainCollider> terrains,
               ecs::EntitiesWith<const Transform, const GolfHole> holes,
               GolfGameState *golfState, PhysicsSpatialCache &spatialCache,
               CollisionEvents &collisions, ecs::Events<BallLanded> &landings,
               ecs::Events<BallRolled> &rolls,
               ecs::Events<BallNearedCup> &cupApproaches,
               ecs::Events<BallStoppedInHazard> &hazards) {
  PROFILE_SCOPE("Physics.Update");
  // DTキャップ（ラグスパイク対策）
  float clampedDt =
      std::min(dt, game::physics::kMaxSimulationDeltaTime); // 最大30FPS分

  // 重力
  const XMVECTOR gravity = XMVectorSet(0.0f, -game::physics::kGravity, 0.0f, 0.0f);

  // 出来事は書く側（この関数）が毎回はじめに空にする
  collisions.events.clear();
  if (collisions.events.capacity() < 64) {
    collisions.events.reserve(64);
  }
  landings.Clear();
  rolls.Clear();
  cupApproaches.Clear();
  hazards.Clear();

  // 地形データ取得
  TerrainData *terrainData = nullptr;
  ecs::Entity terrainEntity = ecs::NULL_ENTITY;
  terrains.Each(
      [&](ecs::Entity entity, const TerrainCollider &tc) {
        if (tc.data) {
          terrainData = tc.data.get();
          terrainEntity = entity;
        }
      });

  // ゲーム状態
  ecs::Entity ballEntity = ecs::NULL_ENTITY;
  if (golfState) {
    ballEntity = static_cast<ecs::Entity>(golfState->ballEntity);
  }

  float ballSpeedForSubsteps = 0.0f;
  if (golfState && ballEntity != ecs::NULL_ENTITY) {
    golfState->isBallGrounded = false;
    if (auto *ballRb = bodies.Get<RigidBody>(ballEntity)) {
      ballSpeedForSubsteps = SafeLength(XMLoadFloat3(&ballRb->velocity));
    }
    golfState->currentBallSpeed = ballSpeedForSubsteps;
  }

  // サブステップ（速度に応じて可変化）
  int subSteps = kFastSubSteps;
  if (ballSpeedForSubsteps < kSlowSpeed) {
    subSteps = kSlowSubSteps;
  } else if (ballSpeedForSubsteps < kFastSpeed) {
    subSteps = kMidSubSteps;
  }
  float subDt = 0.0f;
  if (subSteps > 0) {
    subDt = clampedDt / static_cast<float>(subSteps);
  }
  PhysicsPerfStats perfStats;
  bool spatialCacheRebuilt = false;

  if (subSteps > 0) {
    size_t holeCount = 0;
    if (golfState) {
      holeCount = golfState->holes.size();
    }
    ecs::Entity firstHole = ecs::NULL_ENTITY;
    ecs::Entity lastHole = ecs::NULL_ENTITY;
    if (holeCount > 0) {
      firstHole = static_cast<ecs::Entity>(golfState->holes.front());
      lastHole = static_cast<ecs::Entity>(golfState->holes.back());
    }
    std::string pageIdentity;
    if (golfState) {
      pageIdentity = golfState->currentPage;
    }
    const bool needsRebuild =
        !golfState || spatialCache.terrainIdentity != terrainData ||
        spatialCache.pageIdentity != pageIdentity ||
        spatialCache.holeCount != holeCount ||
        spatialCache.firstHole != firstHole || spatialCache.lastHole != lastHole;

    if (needsRebuild) {
      std::vector<HoleInfo> holeInfos;
      size_t holeCapacity = holeCount;
      if (holeCapacity == 0) {
        holeCapacity = 64;
      }
      holeInfos.reserve(holeCapacity);
      float maxHoleQueryRange = 0.5f;
      auto appendHole = [&](ecs::Entity e, const Transform &t, const GolfHole &h) {
        HoleInfo info;
        info.entity = e;
        info.position = XMLoadFloat3(&t.position);
        info.positionFloat = t.position;
        info.radius = h.radius;
        info.gravity = h.gravity;
        info.suctionRange =
            h.radius * game::components::kGolfHoleSuctionRangeMultiplier;
        info.cup.centerX = t.position.x;
        info.cup.centerZ = t.position.z;
        info.cup.rimY = t.position.y;
        info.cup.radius = h.radius;
        info.cup.pinRadius = h.pinRadius;
        info.cup.pinHeight = h.pinHeight;
        maxHoleQueryRange = std::max(maxHoleQueryRange, info.suctionRange);
        holeInfos.push_back(info);
      };
      if (golfState) {
        for (uint32_t id : golfState->holes) {
          const ecs::Entity e = static_cast<ecs::Entity>(id);
          auto *t = holes.Get<Transform>(e);
          auto *h = holes.Get<GolfHole>(e);
          if (t && h) {
            appendHole(e, *t, *h);
          }
        }
      } else {
        holes.Each(appendHole);
      }

      std::vector<ecs::Entity> staticEntities;
      staticEntities.reserve(128);
      bodies.Each(
          [&](ecs::Entity e, Transform &, RigidBody &rb, const Collider &) {
            if (rb.isStatic) {
              staticEntities.push_back(e);
            }
          });

      spatialCache.holeGrid.Build(holeInfos);
      spatialCache.staticBodyGrid.Build(bodies, staticEntities);
      spatialCache.maxHoleQueryRange = maxHoleQueryRange;
      spatialCache.terrainIdentity = terrainData;
      spatialCache.pageIdentity = pageIdentity;
      spatialCache.holeCount = holeCount;
      spatialCache.firstHole = firstHole;
      spatialCache.lastHole = lastHole;
      spatialCacheRebuilt = true;
    }
  }

  const HoleSpatialGrid &holeGrid = spatialCache.holeGrid;
  const StaticBodySpatialGrid &staticBodyGrid = spatialCache.staticBodyGrid;
  const float maxHoleQueryRange = spatialCache.maxHoleQueryRange;

  // 動的ボディだけをサブステップ開始前に一度収集します。
  std::vector<BodyInfo> dynamicBodies;
  dynamicBodies.reserve(8);
  if (subSteps > 0) {
    bodies.Each(
        [&](ecs::Entity e, Transform &t, RigidBody &rb, const Collider &c) {
          if (!rb.isStatic) {
            dynamicBodies.push_back({e, &t, &rb, &c});
          }
        });
  }
  static uint32_t jitterCursor = 0;
  static float rollingAudioTimer = 0.0f;
  static float holeSlowMotionCooldown = 0.0f;
  rollingAudioTimer += clampedDt;
  holeSlowMotionCooldown = std::max(0.0f, holeSlowMotionCooldown - clampedDt);

  // デバッグログ用
#ifndef NDEBUG
  static float debugTimer = 0.0f;
  debugTimer += clampedDt;
#endif

  PhysicsUpdateContext frame{subDt,
                             subSteps,
                             gravity,
                             terrainData,
                             terrainEntity,
                             golfState,
                             ballEntity,
                             holeGrid,
                             staticBodyGrid,
                             maxHoleQueryRange,
                             dynamicBodies,
                             bodies,
                             holes,
                             collisions,
                             landings,
                             rolls,
                             cupApproaches,
                             hazards,
                             perfStats,
                             jitterCursor,
                             rollingAudioTimer,
                             holeSlowMotionCooldown};
  SimulatePhysicsSubsteps(frame);

  auto &profiler = core::Profiler::Instance();
  profiler.SetCounter("Physics.SubSteps", static_cast<double>(subSteps));
  profiler.SetCounter("Physics.TerrainSamples",
                      static_cast<double>(perfStats.terrainSamples));
  profiler.SetCounter("Physics.HoleCandidates",
                      static_cast<double>(perfStats.holeCandidates));
  profiler.SetCounter("Physics.StaticCandidates",
                      static_cast<double>(perfStats.staticCandidates));
  profiler.SetCounter("Physics.StaticChecks",
                      static_cast<double>(perfStats.staticChecks));
  double cacheRebuiltValue = 0.0;
  if (spatialCacheRebuilt) {
    cacheRebuiltValue = 1.0;
  }
  profiler.SetCounter("Physics.SpatialCacheRebuilt", cacheRebuiltValue);

  // デバッグログ出力
#ifndef NDEBUG
  if (debugTimer > 0.25f) {
    debugTimer = 0.0f;

    bodies.Each(
        [&](ecs::Entity e, Transform &t, RigidBody &rb, const Collider &) {
          if (golfState && e == golfState->ballEntity) {
            XMVECTOR vel = XMLoadFloat3(&rb.velocity);
            float speed = SafeLength(vel);
            bool grounded = t.position.y < 1.0f; // 簡易判定
            std::string groundedStr = "N";
            if (grounded) groundedStr = "Y";
            LOG_DEBUG("Physics",
                      "ball speed={:.3f} grounded={} pos=({:.3f},{:.3f},{:.3f}) "
                      "subSteps={} terrainSamples={} holeCandidates={} staticCandidates={} staticChecks={}",
                      speed, groundedStr, t.position.x, t.position.y,
                      t.position.z, subSteps, perfStats.terrainSamples,
                      perfStats.holeCandidates, perfStats.staticCandidates,
                      perfStats.staticChecks);
          }
        });
  }
#endif
}

void PreparePhysics(ecs::World &world) {
  if (!world.GetGlobal<PhysicsSpatialCache>()) {
    world.SetGlobal(PhysicsSpatialCache{});
  }
  if (!world.GetGlobal<CollisionEvents>()) {
    world.SetGlobal(CollisionEvents{});
  }
}

} // namespace game::systems
