#pragma once
/** @file DebugTitleInspector.h
 * @brief タイトルのカメラキーとメニュー座標を実行中に編集する。
 */
#include <DirectXMath.h>
#include <vector>

namespace core {
struct GameContext;
class Scene;
}
namespace game::scenes {
class TitleScene;
namespace title_cinematic {
class TitleCinematicDirector;
}
} // namespace game::scenes

namespace game::debug {
class DebugTitleInspector {
public:
  /** @param current 今のシーン（メインループが渡す。タイトルでなければタブを出さない） */
  static void DrawTab(core::GameContext &ctx, core::Scene *current);
  /** @brief プレビュー中は指定時刻のフレームを評価し、通常のシーン更新を止める。 */
  bool UpdatePreview(core::GameContext &ctx, scenes::TitleScene &scene);

private:
  struct CameraKey {
    float time; ///< 低空飛行の基準時刻からの秒数。
    DirectX::XMFLOAT3 eye;
    DirectX::XMFLOAT3 target;
  };
  using Director = scenes::title_cinematic::TitleCinematicDirector;
  void DrawCamera(Director &director);
  void DrawLayout(core::GameContext &ctx, Director &director);
  /** @brief 視点と注視点のスプラインに同じ時刻の制御点を登録する。 */
  void ApplyKeys(Director &director);
  void SelectKey(int index);
  void DrawTimeline();

  std::vector<CameraKey> m_keys;
  std::vector<CameraKey> m_defaults;
  int m_selected = 0;
  bool m_preview = false;
  bool m_playing = false;
  bool m_requested = false;
  bool m_active = false;
  float m_cursor = 0.0f; ///< 導入開始からの経過秒数。
  float m_savedTime = 0.0f;
  float m_savedClock = 0.0f;
  float m_savedFov = 0.0f;
  DirectX::XMFLOAT4 m_savedGlobeRotation{};
};
} // namespace game::debug
