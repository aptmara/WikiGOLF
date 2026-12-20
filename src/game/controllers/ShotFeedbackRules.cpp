/**
 * @file ShotFeedbackRules.cpp
 * @brief ShotFeedbackRules の実装
*/

#include "ShotFeedbackRules.h"
#include "../utils/SoundCues.h"
#include "../utils/UIConstants.h"

namespace game::controllers {

DirectX::XMFLOAT4 JudgeColor(game::components::ShotJudgement judgement) {
    using game::components::ShotJudgement;
    switch (judgement) {
    case ShotJudgement::Special: return game::ui::kColorSpecial;
    case ShotJudgement::Great:   return game::ui::kColorJudgeGreat;
    case ShotJudgement::Nice:    return game::ui::kColorAccent;
    default:                     return game::ui::kColorError;
    }
}

StrikeSound DecideStrikeSound(float speed) {
    if (speed > 40.0f) {
        return {"se_shot_hard.mp3", game::sound_volume::kShotHardHit};
    }
    if (speed < 15.0f) {
        return {"se_shot_soft.mp3", game::sound_volume::kShotSoftHit};
    }
    return {"se_shot.mp3", game::sound_volume::kShotNormalHit};
}

} // namespace game::controllers
