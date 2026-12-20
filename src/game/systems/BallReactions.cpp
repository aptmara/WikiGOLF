/**
 * @file BallReactions.cpp
 * @brief 物理の出来事に対する音・演出・実績の反応
*/

#include "BallReactions.h"
#include "BallReactionRules.h"
#include "AchievementEvent.h"
#include "AchievementEventBus.h"
#include "GameJuiceSystem.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"

namespace game::systems {

void PlayBallSounds(core::GameContext &ctx,
                    const ecs::Events<BallLanded> &landings,
                    const ecs::Events<BallRolled> &rolls) {
  if (!ctx.audio) {
    return;
  }

  for (const BallLanded &landed : landings) {
    const LandingSound sound = DecideLandingSound(landed);
    ctx.audio->PlaySE(ctx, sound.name, sound.volume, sound.pitch);
  }

  for (const BallRolled &rolled : rolls) {
    const RollingSound sound = DecideRollingSound(rolled);
    if (sound.stop) {
      ctx.audio->SetLoopingSE(ctx, "BallRoll", "", 0.0f);
    } else {
      ctx.audio->SetLoopingSE(ctx, "BallRoll", sound.name, sound.volume,
                              sound.pitch);
    }
  }
}

void ShowBallEffects(core::GameContext &ctx, GameJuiceSystem &juice,
                     const ecs::Events<BallLanded> &landings,
                     const ecs::Events<BallNearedCup> &cupApproaches) {
  for (const BallLanded &landed : landings) {
    juice.TriggerMaterialEffect(ctx, landed.position, landed.material,
                                landed.strength);
    if (ShouldShowRipple(landed)) {
      juice.TriggerRippleEffect(ctx, landed.position, RippleRadius(landed),
                                landed.strength, landed.material);
    }
  }

  for (const BallNearedCup &neared : cupApproaches) {
    const SlowMotion slow = DecideCupSlowMotion(neared);
    juice.TriggerSlowMotion(slow.duration, slow.scale);
  }
}

void ReportBallAchievements(AchievementEventBus &bus,
                            const ecs::Events<BallStoppedInHazard> &hazards) {
  for (const BallStoppedInHazard &stopped : hazards) {
    AchievementEvent hazardEntered;
    hazardEntered.type = AchievementEventType::HazardEntered;
    hazardEntered.material = stopped.material;
    bus.Publish(hazardEntered);
  }
}

} // namespace game::systems
