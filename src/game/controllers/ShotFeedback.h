#pragma once
/**
 * @file ShotFeedback.h
 * @brief ショットの入力と打撃の結果を、効果音・HUD・実績・草・時刻へつなぐ
 * @details 色や打撃音を決める規則は ShotFeedbackRules にある。ShotController は何が起きたかだけを返す。
 *          各関数は触るもの（音、HUD、実績の送り口、草の出来事置き場など）だけを引数に取る。
*/

#include "ShotController.h"
#include "../components/GrassField.h"

namespace game::systems {
class AchievementEventBus;
class AudioSystem;
class TimeOfDaySystem;
}

namespace game::controllers {

class WikiGolfHUD;

/**
 * @brief ProcessShot の結果に応じて、効果音・HUD の表示・実績をつなぐ
 * @details audio、achievementEvents、hud が null なら、その部分だけ何もしない。
*/
void ApplyShotInputFeedback(game::systems::AudioSystem* audio,
                            game::systems::AchievementEventBus* achievementEvents,
                            WikiGolfHUD* hud,
                            const ShotInputResult& result,
                            const game::components::ShotState& shot);

/**
 * @brief ExecuteShot の結果に応じて、打撃音・草への力・時刻の進行をつなぐ
 * @details audio、timeOfDay が null なら、その部分だけ何もしない。time は草の出来事に刻むゲーム内時刻。
*/
void ApplyStruckBallFeedback(game::systems::AudioSystem* audio,
                             game::components::GrassImpulseEvents& grassImpulses,
                             game::systems::TimeOfDaySystem* timeOfDay,
                             float time,
                             const StruckBall& struck);

} // namespace game::controllers
