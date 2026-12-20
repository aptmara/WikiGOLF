#pragma once
/**
 * @file LiePanel.h
 * @brief ボールが停止している地形状態を表示するHUDパネル
*/

#include "../../components/WikiComponents.h"
#include "../../ui/UiParts.h"

namespace game::controllers::hud {

/** @brief 地形種別からライ名、状態説明、意味色を決定します。*/
class LiePanel {
public:
  /** @brief 部品を作る入れ物を先に受け取ります。部品は最初のUpdateで作ります。*/
  void SetParts(game::ui::UiParts parts);

  /** @brief 必要なら部品を生成し、現在のライを表示へ反映します。*/
  void Update(game::components::TerrainMaterial material);

  /** @brief ショット中の表示状態を切り替えます。*/
  void SetShotPhaseVisible(bool shotPhase);

  /** @brief パネル全体の表示状態を変更します。*/
  void SetVisible(bool visible);

  /** @brief 生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  void Initialize();

  game::ui::UiParts m_parts;
  game::ui::TextPart m_background;
  game::ui::TextPart m_label;
  game::ui::TextPart m_value;
  game::ui::TextPart m_condition;
  bool m_created = false; ///< 部品を作り済みか。Shutdownまで作り直さない
};

} // namespace game::controllers::hud
