#pragma once
/**
 * @file FrameTime.h
 * @brief 1フレームの時間（メインループが毎フレーム書き、それ以外は読むだけ）
*/

namespace core {

/** @brief 最初のフレームが始まる前に使う仮のデルタタイム (秒)。実フレームでは毎フレーム上書きされる。*/
inline constexpr float kInitialFrameDt = 0.016f;

/**
 * @brief 1フレームの時間の上限 (秒)。
 * @details ウィンドウのドラッグや読み込みで止まった直後に、dt が大きくなりすぎて
 *          ゲージやアニメーションが飛ぶのを防ぐ。
*/
inline constexpr float kMaxFrameDt = 0.1f;

/** @brief フレーム時間に kMaxFrameDt の上限をかける*/
constexpr float ClampFrameDt(float frameDt) {
  return frameDt < kMaxFrameDt ? frameDt : kMaxFrameDt;
}

/** @brief 1フレームの時間。実体はメインループが持ち、シーンは const 参照で読む。*/
struct FrameTime {
  float dt = kInitialFrameDt;          // デルタタイム (秒)。kMaxFrameDt で上限をかけた値
  float unclampedDt = kInitialFrameDt; // 上限をかける前のフレーム時間。実時間を数える用途だけが使う
  float time = 0.0f;                   // ゲーム開始からの経過時間 (秒)
};

} // namespace core
