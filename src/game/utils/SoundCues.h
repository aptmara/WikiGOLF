#pragma once
/**
 * @file SoundCues.h
 * @brief 効果音（SE）ごとの再生音量の表
 * @details 同じ SE を画面ごとに別の音量で鳴らさないよう、PlaySE に渡す音量はここに集める。
 *          同じファイルでも役割が違うもの（打球音とUIのクリック音など）は別の名前にしている。
 *          ここにあるのは固定の音量だけ。打球の判定音は JudgeFeedback（utils/JudgeFeedback.cpp）、
 *          着地の衝撃音は物理側（PhysicsSystemSimulation.cpp）で計算した音量をそのまま渡している。
 */

namespace game::sound_volume {

// ---- se_cancel.mp3（戻る・閉じる）----
inline constexpr float kCancel = 0.5f;
/// ポーズ画面の「タイトルへ戻る」だけ、ほかの戻る操作より少し大きく鳴らす
inline constexpr float kCancelToTitle = 0.55f;

// ---- se_shot_soft.mp3 / se_shot_hard.mp3 をUIの操作音として使うとき ----
inline constexpr float kUiSoft = 0.5f;
inline constexpr float kUiHard = 0.5f;
/// 同じ画面のほかの操作音より控えめにする場面（ホバー、外部リンクを開くとき）
inline constexpr float kUiSoftQuiet = 0.3f;
/// チュートリアルの手順クリア。高い音程（pitch）で鳴らすので打球音と聞き分けられる
inline constexpr float kTutorialStepClear = 0.45f;

// ---- se_shot_charge.mp3（パワーゲージの開始）----
inline constexpr float kShotChargeStart = 0.7f;
/// インパクトゾーンの操作に入るときは、開始より小さく鳴らす
inline constexpr float kShotChargeImpactStage = 0.5f;

// ---- 打球音（パワーに応じて3段階。se_shot_soft / se_shot / se_shot_hard）----
inline constexpr float kShotSoftHit = 0.7f;
inline constexpr float kShotNormalHit = 0.8f;
inline constexpr float kShotHardHit = 0.9f;
/// ターゲット記事への到達音（se_shot_hard.mp3）
inline constexpr float kTargetReached = 0.8f;

// ---- 地形・カップなど ----
inline constexpr float kOutOfBounds = 0.8f;   ///< se_OB.wav
inline constexpr float kTerrainLanding = 0.8f; ///< se_Fairway / se_Rough / se_Bunker / se_Green（着地した地形の音）
inline constexpr float kWarp = 0.75f;          ///< se_warp.mp3
inline constexpr float kCupIn = 1.0f;          ///< se_cupin.mp3

} // namespace game::sound_volume
