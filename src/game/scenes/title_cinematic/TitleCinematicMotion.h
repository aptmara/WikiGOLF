#pragma once
/** @file TitleCinematicMotion.h
 * @brief タイトルのカメラと打球の軌道。
 */
#include "TitleCinematicMath.h"
#include "TitleCinematicTerrain.h"
namespace core {
struct GameContext;
}

#ifdef WIKIGOLF_DEBUG_TOOLS
namespace game::debug {
class DebugTitleInspector;
}
#endif

namespace game::scenes::title_cinematic {
/** @brief カメラと先導光を同じ時刻で評価する。時刻は低空飛行の基準を0秒とする。 */
class TitleCinematicMotion {
public:
  static constexpr float kLeadIn = 5.0f;
  static constexpr float kTimelineEnd = 19.00f;

  /** @brief 視点と先導光のワールド座標、および視線方向。 */
  struct CameraPose {
    DirectX::XMFLOAT3 eye;
    DirectX::XMFLOAT3 forward;
    DirectX::XMFLOAT3 guide;
  };

  /** @brief ティーの地表高と池の水位から、打球、視点、注視点の制御点を設定する。 */
  void Build(core::GameContext &ctx, const TitleTerrainLayout &terrain);
  /** @brief 0.16秒間隔の13点を加重平均し、終盤は視点と視線方向をメニューの値に補間する。 */
  CameraPose EvaluateCamera(core::GameContext &ctx, float time) const;
  /** @brief 水切りと周回を反映した位置と接線速度を返す。 */
  SplineSample EvaluateShot(float time) const;
  /** @brief 水切りと周回を適用する前の弾道を返す。 */
  SplineSample BaseShot(float time) const {
    return m_ballSpline.EvaluateSmooth(time);
  }
  /** @brief 平滑化前のカメラ位置、速度、加速度を返す。 */
  SplineSample CameraPath(float time) const {
    return m_camPosSpline.EvaluateCamera(time);
  }
  DirectX::XMFLOAT3 LookTarget(float time) const {
    return m_camLookSpline.EvaluateCamera(time).position;
  }

private:
#ifdef WIKIGOLF_DEBUG_TOOLS
  friend class game::debug::DebugTitleInspector;
#endif
  /** @brief 地面からの高さと先導光への追従率を反映した、平滑化前のカメラ姿勢を返す。 */
  CameraPose SampleCamera(core::GameContext &ctx, float time,
                          const DirectX::XMFLOAT3 &teeBall) const;
  /** @brief 着水前後の高さと鉛直速度を補間し、着水間は放物線を適用する。 */
  void ApplyWaterSkip(float time, SplineSample &result) const;
  /** @brief 進入速度を半径方向と周方向に分解し、3周分の位置と接線速度を計算する。 */
  void ApplyOrbit(float time, SplineSample &result) const;
  float m_waterLevel = 0.0f;
#ifdef WIKIGOLF_DEBUG_TOOLS
  TimedSpline3D m_originalEyePath;
#endif
  TimedSpline3D m_camPosSpline;
  TimedSpline3D m_camLookSpline;
  TimedSpline3D m_ballSpline;
};
} // namespace game::scenes::title_cinematic
