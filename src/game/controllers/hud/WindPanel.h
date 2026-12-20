#pragma once
/**
 * @file WindPanel.h
 * @brief 風速とカメラ相対の風向きを表示するHUDパネル
*/

#include "../../components/WikiComponents.h"
#include "../../ui/UiParts.h"
#include <DirectXMath.h>

namespace game::controllers::hud {

/**
 * @brief 風情報パネルのEntity生成と表示更新を管理します。
*/
class WindPanel {
public:
  /** @brief 受け取った入れ物に風情報を構成する部品を作ります。*/
  void Initialize(game::ui::UiParts parts);

  /**
   * @brief 風速とカメラ相対方向を表示へ反映します。
   * @param elapsedTime HUD開始からの経過時間です。
   * @param windSpeed 風速です。
   * @param windDirection ワールド座標上の風向きです。
   * @param cameraYaw カメラのヨー角です。
   * @param terrain ボールが乗っている地形です。
*/
  void Update(float elapsedTime, float windSpeed,
              const DirectX::XMFLOAT2 &windDirection, float cameraYaw,
              game::components::TerrainMaterial terrain);

  /** @brief パネル全体の表示状態を変更します。*/
  void SetVisible(bool visible);

  /** @brief パネル全体へフェード透明度を適用します。*/
  void SetOpacity(float opacity);

  /** @brief パネルが生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  game::ui::UiParts m_parts;
  game::ui::TextPart m_background;
  game::ui::ImagePart m_surfaceTexture;
  game::ui::TextPart m_label;
  game::ui::TextPart m_value;
  game::ui::TextPart m_directionAndUnit;
  game::ui::TextPart m_rule;
};

} // namespace game::controllers::hud
