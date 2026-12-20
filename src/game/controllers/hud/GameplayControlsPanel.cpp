/**
 * @file GameplayControlsPanel.cpp
 * @brief 固定操作UIパネルの実装
*/

#include "GameplayControlsPanel.h"
#include "HudStyles.h"
#include "../../components/UIText.h"
#include "../../utils/UIConstants.h"

namespace game::controllers::hud {

void GameplayControlsPanel::Initialize(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);

  game::components::UIText background;
  background.x = game::ui::kShotBtnX;
  background.y = game::ui::kShotBtnY;
  background.width = game::ui::kShotBtnW;
  background.height = game::ui::kShotBtnH;
  background.style.bgColor = game::ui::kColorShotBtn;
  background.style.useGradient = false;
  background.style.cornerRadius = game::ui::kRadiusChip;
  background.style.borderWidth = game::ui::kBorderWidthThin;
  background.style.borderColor = game::ui::kColorShotBtnBorder;
  background.style.hasShadow = false;
  background.visible = true;
  background.layer = game::ui::kLayerShotButton;
  m_shotButtonBackground = m_parts.AddText(background);

  game::components::UIText buttonText;
  buttonText.text = L"クリックでショット";
  buttonText.x = game::ui::kShotBtnX;
  buttonText.y = game::ui::kShotBtnY + 22.0f;
  buttonText.width = game::ui::kShotBtnW;
  buttonText.height = 30.0f;
  buttonText.style.fontFamily = "Meiryo";
  buttonText.style.fontSize = game::ui::kShotBtnFontSize;
  buttonText.style.align = graphics::TextAlign::Center;
  buttonText.style.color = game::ui::kColorTextPrimary;
  buttonText.style.hasShadow = false;
  buttonText.style.hasOutline = false;
  buttonText.style.bgColor = {0.0f, 0.0f, 0.0f, 0.0f};
  buttonText.style.borderWidth = 0.0f;
  buttonText.visible = true;
  buttonText.layer = game::ui::kLayerShotButton + 1;
  m_shotButtonText = m_parts.AddText(buttonText);

  game::components::UIText hint;
  hint.text = L"Q/E クラブ切替   LMB/RMBドラッグ カメラ回転(Shiftで微調整)   ホイール ズーム   中クリック 照準ピン設置   M マップ表示   ESC ポーズ";
  hint.x = game::ui::kControlHintX;
  hint.y = game::ui::kControlHintY;
  hint.width = game::ui::kControlHintW;
  hint.height = game::ui::kControlHintH;
  hint.style = graphics::TextStyle::BrowserSub();
  hint.style.fontSize = game::ui::kControlHintFont;
  hint.style.color = game::ui::kColorTextSub;
  ApplySurfaceStyle(hint.style, game::ui::kRadiusChip);
  hint.style.bgColor.w = 0.72f;
  hint.visible = true;
  hint.layer = game::ui::kLayerControlHint;
  m_controlHint = m_parts.AddText(hint);
}

void GameplayControlsPanel::SetShotPhaseVisible(bool shotPhase) {
  const bool visible = !shotPhase;
  SetVisible(visible);
}

void GameplayControlsPanel::SetVisible(bool visible) {
  visible = visible && !m_tutorialMode;
  m_parts.SetVisible(visible);
}

void GameplayControlsPanel::SetTutorialMode(bool enabled) {
  m_tutorialMode = enabled;
  SetVisible(!enabled);
}

void GameplayControlsPanel::Shutdown() {
  m_parts.DestroyAll();
  m_shotButtonBackground = {};
  m_shotButtonText = {};
  m_controlHint = {};
}

} // namespace game::controllers::hud
