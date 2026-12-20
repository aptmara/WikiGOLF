#pragma once
/**
 * @file ShotFeedback.h
 * @brief ショットの入力と打撃の結果を、効果音・HUD・実績・草・時刻へつなぐ
 * @details 色や打撃音を決める規則は ShotFeedbackRules にある。ShotController は何が起きたかだけを返す。
 *          ApplyShotInputFeedback と ApplyStruckBallFeedback が GameContext& を受け取るのは、
 *          AudioSystem::PlaySE と AddGrassImpulse が要求するため。
 *          この 2 つの API を GameContext に依存しない形へ狭めるまでの暫定。
*/

#include "ShotController.h"

namespace core {
struct GameContext;
}

namespace game::systems {
class TimeOfDaySystem;
}

namespace game::controllers {

class WikiGolfHUD;

/**
 * @brief ProcessShot の結果に応じて、効果音・HUD の表示・実績をつなぐ
 * @details ctx.audio、ctx.achievementEvents、hud がなければ、その部分だけ何もしない。
*/
void ApplyShotInputFeedback(core::GameContext& ctx, WikiGolfHUD* hud,
                            const ShotInputResult& result,
                            const game::components::ShotState& shot);

/**
 * @brief ExecuteShot の結果に応じて、打撃音・草への力・時刻の進行をつなぐ
 * @details ctx.audio、timeOfDay がなければ、その部分だけ何もしない。
*/
void ApplyStruckBallFeedback(core::GameContext& ctx,
                             game::systems::TimeOfDaySystem* timeOfDay,
                             const StruckBall& struck);

} // namespace game::controllers
