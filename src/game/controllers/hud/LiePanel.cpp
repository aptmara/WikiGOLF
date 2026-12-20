/**
 * @file LiePanel.cpp
 * @brief ライ表示パネルの実装
*/

#include "LiePanel.h"
#include "HudStyles.h"
#include "../../components/UIText.h"
#include "../../utils/UIConstants.h"
#include "../../../core/ScreenConstants.h"
#include <string>

namespace game::controllers::hud {

void LiePanel::SetParts(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);
  m_created = false;
}

void LiePanel::Update(game::components::TerrainMaterial material) {
  if (!m_created) {
    Initialize();
  }

  std::wstring value = L"フェアウェイ";
  std::wstring condition = L"コンディション良好";
  DirectX::XMFLOAT4 color = game::ui::kColorSuccess;

  switch (material) {
  case game::components::TerrainMaterial::Rough:
    value = L"ラフ";
    condition = L"抵抗 やや大";
    color = game::ui::kColorWarning;
    break;
  case game::components::TerrainMaterial::Bunker:
    value = L"バンカー";
    condition = L"抵抗 大";
    color = game::ui::kColorWarning;
    break;
  case game::components::TerrainMaterial::Green:
    value = L"グリーン";
    condition = L"高速な転がり";
    color = game::ui::kColorSuccess;
    break;
  case game::components::TerrainMaterial::Ice:
    value = L"アイス";
    condition = L"非常に滑る";
    color = game::ui::kColorAccent;
    break;
  case game::components::TerrainMaterial::Water:
    value = L"ウォーター";
    condition = L"OBになる";
    color = game::ui::kColorError;
    break;
  case game::components::TerrainMaterial::Lava:
    value = L"溶岩";
    condition = L"OBになる";
    color = game::ui::kColorError;
    break;
  case game::components::TerrainMaterial::Stone:
    value = L"ストーン";
    condition = L"強くバウンド";
    color = game::ui::kColorTextSub;
    break;
  default:
    break;
  }

  m_value.SetText(value);
  m_value.SetColor(color);
  m_condition.SetText(condition);
}

void LiePanel::SetShotPhaseVisible(bool shotPhase) {
  m_parts.SetVisible(!shotPhase);
}

void LiePanel::SetVisible(bool visible) { m_parts.SetVisible(visible); }

void LiePanel::Shutdown() {
  m_parts.DestroyAll();
  m_background = {};
  m_label = {};
  m_value = {};
  m_condition = {};
  m_created = false;
}

void LiePanel::Initialize() {
  constexpr float kPanelWidth = 240.0f;
  constexpr float kPanelHeight = 84.0f;
  constexpr float kPanelX = (core::kVirtualScreenWidth - kPanelWidth) * 0.5f;
  constexpr float kPanelY = 580.0f;
  constexpr int kLayer = game::ui::kLayerShotPanel;

  game::components::UIText background;
  background.x = kPanelX;
  background.y = kPanelY;
  background.width = kPanelWidth;
  background.height = kPanelHeight;
  ApplySurfaceStyle(background.style);
  background.layer = kLayer;
  background.visible = true;
  m_background = m_parts.AddText(background);

  const auto createText = [&](float x, float y, float height, float fontSize,
                              const DirectX::XMFLOAT4 &color,
                              const std::wstring &initialText) {
    game::components::UIText text;
    text.x = x;
    text.y = y;
    text.width = kPanelWidth - 36.0f;
    text.height = height;
    text.style = graphics::TextStyle::BrowserSub();
    text.style.fontSize = fontSize;
    text.style.color = color;
    text.style.align = graphics::TextAlign::Left;
    text.style.fontFamily = "Kiwi Maru Medium";
    text.layer = kLayer + 1;
    text.visible = true;
    text.text = initialText;
    return m_parts.AddText(text);
  };

  m_label = createText(kPanelX + 18.0f, kPanelY + 12.0f, 18.0f, 11.0f,
                       game::ui::kColorTextSub, L"ライ");
  m_value = createText(kPanelX + 18.0f, kPanelY + 32.0f, 25.0f, 20.0f,
                       game::ui::kColorSuccess, L"");
  m_condition = createText(kPanelX + 18.0f, kPanelY + 60.0f, 16.0f, 11.0f,
                           game::ui::kColorTextSub, L"");
  m_created = true;
}

} // namespace game::controllers::hud
