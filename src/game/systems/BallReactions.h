#pragma once
/**
 * @file BallReactions.h
 * @brief 物理が送った出来事を、音・演出・実績へつなぐ
 * @details 地面の種類から効果音や演出を決める規則は BallReactionRules にある。物理側は何が起きたかだけを書く。
 *          各関数は触るもの（音、演出、実績の送り口、読む出来事）だけを引数に取る。
*/

#include "PhysicsEvents.h"
#include "../../ecs/Events.h"

namespace game::systems {

class AchievementEventBus;
class AudioSystem;
class GameJuiceSystem;

/**
 * @brief 着地音と転がり音を鳴らす
*/
void PlayBallSounds(AudioSystem &audio,
                    const ecs::Events<BallLanded> &landings,
                    const ecs::Events<BallRolled> &rolls);

/**
 * @brief 着地の粒子・波紋とカップ接近のスローモーションを出す
 * @details 粒子と波紋が出るのは juice の次の Update の頭。
*/
void ShowBallEffects(GameJuiceSystem &juice,
                     const ecs::Events<BallLanded> &landings,
                     const ecs::Events<BallNearedCup> &cupApproaches);

/** @brief OB地形で止まったことを実績へ送る*/
void ReportBallAchievements(AchievementEventBus &bus,
                            const ecs::Events<BallStoppedInHazard> &hazards);

} // namespace game::systems
