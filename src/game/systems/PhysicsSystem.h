#pragma once
/**
 * @file PhysicsSystem.h
 * @brief 物理演算システム
 * @details World や GameContext を受け取らず、触るものだけを引数に書く。
 *          音・演出・実績は出来事（PhysicsEvents.h）として書き出すだけで、物理の外で扱う。
*/

#include "PhysicsEvents.h"
#include "PhysicsSpatialCache.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "../../ecs/EntitiesWith.h"
#include "../../ecs/Events.h"

namespace ecs {
class World;
}

namespace game::systems {

/**
 * @brief 動的剛体を1フレーム分進め、地形・静的ボックス・カップとの衝突を解決します。
 *
 * オイラー法による移動積分と、簡易的な球体・矩形の衝突解決を行います。
 * 出来事の書き込み先は呼び出しのたびに先頭で空にします。
 *
 * @param dt デルタタイム (秒)
 * @param golfState なくても動く（ゲーム状態に依存する処理を省く）
*/
void MoveBalls(float dt,
               ecs::EntitiesWith<game::components::Transform,
                                 game::components::RigidBody,
                                 const game::components::Collider>
                   bodies,
               ecs::EntitiesWith<const game::components::TerrainCollider>
                   terrains,
               ecs::EntitiesWith<const game::components::Transform,
                                 const game::components::GolfHole>
                   holes,
               game::components::GolfGameState *golfState,
               PhysicsSpatialCache &spatialCache,
               game::components::CollisionEvents &collisions,
               ecs::Events<BallLanded> &landings,
               ecs::Events<BallRolled> &rolls,
               ecs::Events<BallNearedCup> &cupApproaches,
               ecs::Events<BallStoppedInHazard> &hazards);

/** @brief MoveBalls が必要とする共有データ（PhysicsSpatialCache と CollisionEvents）をなければ world に置く*/
void PreparePhysics(ecs::World &world);

} // namespace game::systems
