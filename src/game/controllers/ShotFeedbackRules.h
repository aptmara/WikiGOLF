#pragma once
/**
 * @file ShotFeedbackRules.h
 * @brief ショットの結果から、HUD の色と打撃音を決める規則（副作用なし）
*/

#include "../components/WikiComponents.h"
#include <DirectXMath.h>
#include <string>

namespace game::controllers {

/** @brief 打撃音の選択結果*/
struct StrikeSound {
    std::string name;
    float volume = 1.0f;
};

/** @brief 判定ごとの HUD の色（判定なしや失敗は誤りの色）*/
DirectX::XMFLOAT4 JudgeColor(game::components::ShotJudgement judgement);

/** @brief 初速から打撃音を決める（40 超は強打、15 未満は弱打、それ以外は通常）*/
StrikeSound DecideStrikeSound(float speed);

} // namespace game::controllers
