#pragma once
/**
 * @file MinimapDecorationPanel.h
 * @brief ミニマップの枠、方位、縮尺、凡例を管理するHUDパネル
*/

#include "../../ui/UiParts.h"

namespace game::controllers::hud {

/** @brief MinimapControllerが描画する地図の周辺装飾を管理します。*/
class MinimapDecorationPanel {
public:
  /** @brief 受け取った入れ物にミニマップ周辺の固定表示を作ります。*/
  void Initialize(game::ui::UiParts parts);

  /** @brief 装飾全体の表示状態を変更します。*/
  void SetVisible(bool visible);

  /** @brief 装飾全体へフェード透明度を適用します。*/
  void SetOpacity(float opacity);

  /** @brief 生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  game::ui::UiParts m_parts;
};

} // namespace game::controllers::hud
