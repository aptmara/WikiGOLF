/**
 * @file ShotFeedback.cpp
 * @brief ShotFeedback の実装
*/

#include "ShotFeedback.h"
#include "ShotFeedbackRules.h"
#include "WikiGolfHUD.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../components/GrassField.h"
#include "../components/WikiComponents.h"
#include "../systems/AchievementEvent.h"
#include "../systems/AchievementEventBus.h"
#include "../systems/GrassFieldRenderer.h"
#include "../systems/GrassImpulseRules.h"
#include "../systems/TimeOfDaySystem.h"
#include "../utils/JudgeFeedback.h"
#include "../utils/SoundCues.h"
#include <cmath>

namespace game::controllers {

void ApplyShotInputFeedback(core::GameContext& ctx, WikiGolfHUD* hud,
                            const ShotInputResult& result,
                            const game::components::ShotState& shot) {
    if (result.chargeStarted && ctx.audio) {
        ctx.audio->PlaySE("se_shot_charge.mp3", game::sound_volume::kShotChargeStart);
    }

    if (result.powerDecided) {
        if (hud) {
            hud->SetImpactZonesVisible(true);
        }
        if (ctx.audio) {
            ctx.audio->PlaySE("se_shot_charge.mp3", game::sound_volume::kShotChargeImpactStage);
        }
    }

    if (result.cancelled) {
        if (hud) hud->ResetShotUI();
        if (ctx.audio) ctx.audio->PlaySE("se_cancel.mp3", game::sound_volume::kCancel);
    }

    if (result.shotFired) {
        if (ctx.achievementEvents) {
            game::systems::AchievementEvent shotJudged;
            shotJudged.type = game::systems::AchievementEventType::ShotJudged;
            shotJudged.judgement = shot.judgement;
            ctx.achievementEvents->Publish(shotJudged);
        }

        if (hud) hud->UpdateJudge(L"", JudgeColor(shot.judgement));

        const auto feedback = game::utils::BuildJudgeFeedback(shot.judgement);
        if (ctx.audio && !feedback.soundPath.empty()) {
            ctx.audio->PlaySE(feedback.soundPath, feedback.soundVolume);
        }
    }
}

void ApplyStruckBallFeedback(core::GameContext& ctx,
                             game::systems::TimeOfDaySystem* timeOfDay,
                             const StruckBall& struck) {
    if (struck.hasPosition) {
        const float length = std::sqrt(struck.direction.x * struck.direction.x +
                                       struck.direction.z * struck.direction.z);
        game::components::GrassImpulse impulse;
        impulse.kind = game::components::GrassImpulseKind::Swing;
        impulse.position = struck.position;
        if (length > 1.0e-4f) {
            impulse.direction = {struck.direction.x / length, struck.direction.z / length};
        }
        impulse.strength = game::systems::GrassSwingStrength(struck.speed);
        game::systems::AddGrassImpulse(game::systems::GetOrCreateGrassImpulseEvents(ctx.world), ctx.time, impulse);
    }

    if (ctx.audio) {
        const StrikeSound sound = DecideStrikeSound(struck.speed);
        ctx.audio->PlaySE(sound.name, sound.volume);
    }

    if (timeOfDay) {
        timeOfDay->OnShot(0.5f);
    }
}

} // namespace game::controllers
