#pragma once
/**
 * @file BallReactions.h
 * @brief 物理が送った出来事を、音・演出・実績へつなぐ
 * @details 地面の種類から効果音や演出を決める規則は BallReactionRules にある。物理側は何が起きたかだけを書く。
 *          PlayBallSounds と ShowBallEffects が GameContext& を受け取るのは、
 *          AudioSystem::PlaySE と GameJuiceSystem::TriggerMaterialEffect が要求するため。
 *          この 2 つの API を GameContext に依存しない形へ狭めるまでの暫定。
*/

#include "PhysicsEvents.h"
#include "../../ecs/Events.h"

namespace core {
struct GameContext;
}

namespace game::systems {

class AchievementEventBus;
class GameJuiceSystem;

/**
 * @brief 着地音と転がり音を鳴らす
 * @details ctx.audio がなければ何もしない。
*/
void PlayBallSounds(core::GameContext &ctx,
                    const ecs::Events<BallLanded> &landings,
                    const ecs::Events<BallRolled> &rolls);

/**
 * @brief 着地の粒子・波紋とカップ接近のスローモーションを出す
*/
void ShowBallEffects(core::GameContext &ctx, GameJuiceSystem &juice,
                     const ecs::Events<BallLanded> &landings,
                     const ecs::Events<BallNearedCup> &cupApproaches);

/** @brief OB地形で止まったことを実績へ送る*/
void ReportBallAchievements(AchievementEventBus &bus,
                            const ecs::Events<BallStoppedInHazard> &hazards);

} // namespace game::systems
