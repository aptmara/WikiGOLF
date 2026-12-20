#pragma once
/**
 * @file GameplayControlsPanel.h
 * @brief ショット開始ボタンと通常操作ヒントを管理するHUDパネル
*/

#include "../../ui/UiParts.h"

namespace game::controllers::hud {

/** @brief 通常操作中だけ表示する固定操作UIを管理します。*/
class GameplayControlsPanel {
public:
  /** @brief 受け取った入れ物に固定操作UIを作ります。*/
  void Initialize(game::ui::UiParts parts);

  /** @brief ショット入力中の表示状態を切り替えます。*/
  void SetShotPhaseVisible(bool shotPhase);

  /** @brief パネル全体の表示状態を変更します。*/
  void SetVisible(bool visible);

  /** @brief チュートリアル専用ガイドと競合する通常操作表示を抑止します。*/
  void SetTutorialMode(bool enabled);

  /** @brief 生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  game::ui::UiParts m_parts;
  game::ui::TextPart m_shotButtonBackground;
  game::ui::TextPart m_shotButtonText;
  game::ui::TextPart m_controlHint;
  bool m_tutorialMode = false;
};

} // namespace game::controllers::hud
