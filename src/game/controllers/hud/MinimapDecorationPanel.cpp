/**
 * @file MinimapDecorationPanel.cpp
 * @brief 参考HUDに合わせた大型ミニマップ枠
 */

#include "MinimapDecorationPanel.h"
#include "../../components/UIText.h"
#include "../../utils/UIConstants.h"

namespace game::controllers::hud {

void MinimapDecorationPanel::Initialize(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);
  const float x = game::ui::kMinimapX;
  const float y = game::ui::kMinimapY;
  const float width = game::ui::kMinimapWidth;
  const float height = game::ui::kMinimapHeight;

  game::components::UIText panel;
  panel.x = x - game::ui::kMinimapFrameInset;
  panel.y = y - game::ui::kMinimapFrameInset;
  panel.width = width + game::ui::kMinimapFrameInset * 2.0f;
  panel.height = height + game::ui::kMinimapFrameInset * 2.0f;
  panel.style.bgColor = {0.84f, 0.91f, 0.82f, 0.30f};
  panel.style.borderWidth = 5.0f;
  panel.style.borderColor = {1.0f, 1.0f, 1.0f, 0.95f};
  panel.style.cornerRadius = 20.0f;
  panel.style.hasShadow = true;
  panel.style.shadowColor = {0.0f, 0.0f, 0.0f, 0.45f};
  panel.style.shadowOffsetY = 3.0f;
  panel.layer = game::ui::kLayerMinimap - 1;
  m_parts.AddText(panel);

  game::components::UIText north;
  north.text = L"N\n▲";
  north.x = x + 10.0f;
  north.y = y + 10.0f;
  north.width = 24.0f;
  north.height = 34.0f;
  north.style = graphics::TextStyle::Guide();
  north.style.fontFamily = "Barlow Condensed Black";
  north.style.fontSize = 13.0f;
  north.layer = game::ui::kLayerMinimap + 4;
  m_parts.AddText(north);
}

void MinimapDecorationPanel::SetVisible(bool visible) {
  m_parts.SetVisible(visible);
}

void MinimapDecorationPanel::SetOpacity(float opacity) {
  m_parts.SetOpacity(opacity);
}

void MinimapDecorationPanel::Shutdown() { m_parts.DestroyAll(); }

} // namespace game::controllers::hud
