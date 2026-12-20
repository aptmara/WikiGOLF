/**
 * @file ClubSelectionPanel.cpp
 * @brief 参考HUDに合わせた単一クラブ選択表示
 */

#include "ClubSelectionPanel.h"
#include "../../../core/StringUtils.h"
#include "../../components/UIImage.h"
#include "../../components/UIText.h"
#include "../../utils/UIConstants.h"
#include "../../../graphics/TextRenderer.h"
#include <algorithm>

namespace game::controllers::hud {
namespace {

/**
 * @brief 文字が指定幅で1行に収まる大きさまで、文字サイズを下げて返します。
 * @details 収まらない名前（例: ピッチングウェッジ）は2行目へ折り返し、枠の外へ
 *          押し出されて途中までしか見えなくなるため、表示前に小さくする。
 *          測れない場合（テストなど描画器が無いとき）は元の大きさを返す。
 */
float FitSingleLineFontSize(graphics::TextRenderer *textRenderer,
                            const std::wstring &text, graphics::TextStyle style,
                            float width, float minFontSize) {
  if (!textRenderer || text.empty()) return style.fontSize;
  constexpr float kUnboundedWidth = 10000.0f;
  for (; style.fontSize > minFontSize; style.fontSize -= 1.0f) {
    const float wrapped = textRenderer->MeasureTextHeight(text, style, width);
    const float single =
        textRenderer->MeasureTextHeight(text, style, kUnboundedWidth);
    if (wrapped < 0.0f || single < 0.0f) break;
    if (wrapped <= single + 0.5f) break;
  }
  return (std::max)(style.fontSize, minFontSize);
}

} // namespace

void ClubSelectionPanel::Initialize(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);
  m_selectedIndex = -1;
  const float x = game::ui::kClubPanelX;
  const float y = game::ui::kClubPanelY;

  game::components::UIImage pinIcon = game::components::UIImage::Create(
      "Assets/ui/mouse_scroll.png", x + 12.0f, y - 52.0f);
  pinIcon.width = 38.0f;
  pinIcon.height = 38.0f;
  pinIcon.layer = game::ui::kLayerClubSelect + 2;
  m_pinIcon = m_parts.AddImage(pinIcon);

  game::components::UIText pinHint;
  pinHint.text = L"中クリック  照準ピン設置";
  pinHint.x = x + 58.0f;
  pinHint.y = y - 47.0f;
  pinHint.width = 270.0f;
  pinHint.height = 30.0f;
  pinHint.style = graphics::TextStyle::Guide();
  pinHint.style.fontFamily = "Kiwi Maru Medium";
  pinHint.style.fontSize = 20.0f;
  pinHint.style.align = graphics::TextAlign::Left;
  pinHint.layer = game::ui::kLayerClubSelect + 2;
  m_pinHint = m_parts.AddText(pinHint);

  game::components::UIText background;
  background.x = 0.0f;
  background.y = y + 8.0f;
  background.width = game::ui::kClubItemW;
  background.height = 64.0f;
  background.style.bgColor = {0.03f, 0.67f, 0.78f, 0.72f};
  background.layer = game::ui::kLayerClubSelect;
  m_background = m_parts.AddText(background);

  const auto createKey = [&](const char *path, float keyX) {
    game::components::UIImage key =
        game::components::UIImage::Create(path, keyX, y + 20.0f);
    key.width = 42.0f;
    key.height = 42.0f;
    key.layer = game::ui::kLayerClubSelect + 2;
    return m_parts.AddImage(key);
  };
  m_qKey = createKey("Assets/ui/keyboard_q.png", x + 12.0f);
  m_eKey = createKey("Assets/ui/keyboard_e.png", x + 58.0f);
}

void ClubSelectionPanel::Update(graphics::TextRenderer *textRenderer, float,
                                const std::vector<ClubUIData> &clubs,
                                int currentClubIndex) {
  if (currentClubIndex < 0 ||
      currentClubIndex >= static_cast<int>(clubs.size())) {
    RemoveSelectedClub();
    m_selectedIndex = -1;
    return;
  }
  if (m_selectedIndex == currentClubIndex) return;

  m_selectedIndex = currentClubIndex;
  RebuildSelectedClub(textRenderer, clubs[currentClubIndex]);
}

void ClubSelectionPanel::RemoveSelectedClub() {
  m_parts.Remove(m_clubIcon);
  m_parts.Remove(m_clubName);
  m_parts.Remove(m_clubSubName);
}

void ClubSelectionPanel::RebuildSelectedClub(graphics::TextRenderer *textRenderer,
                                              const ClubUIData &club) {
  RemoveSelectedClub();
  const float x = game::ui::kClubPanelX;
  const float y = game::ui::kClubPanelY;

  game::components::UIImage icon = game::components::UIImage::Create(
      club.iconTexture, x + 106.0f, y - 4.0f);
  icon.width = 92.0f;
  icon.height = 92.0f;
  icon.layer = game::ui::kLayerClubSelect + 2;
  m_clubIcon = m_parts.AddImage(icon);

  game::components::UIText name;
  name.text = core::ToWString(club.name);
  name.x = x + 200.0f;
  name.y = y + 14.0f;
  name.width = 205.0f;
  name.height = 32.0f;
  name.style = graphics::TextStyle::Guide();
  name.style.fontFamily = "Kiwi Maru Medium";
  name.style.fontSize = 27.0f;
  name.style.align = graphics::TextAlign::Left;
  name.style.fontSize = FitSingleLineFontSize(textRenderer, name.text,
                                              name.style, name.width, 16.0f);
  name.layer = game::ui::kLayerClubSelect + 2;
  m_clubName = m_parts.AddText(name);

  game::components::UIText subName;
  subName.text = core::ToWString(club.shortName + "  " + club.categoryEN);
  subName.x = x + 202.0f;
  subName.y = y + 48.0f;
  subName.width = 200.0f;
  subName.height = 24.0f;
  subName.style = graphics::TextStyle::Guide();
  subName.style.fontFamily = "Barlow Condensed Black";
  subName.style.fontSize = 14.0f;
  subName.style.align = graphics::TextAlign::Left;
  subName.layer = game::ui::kLayerClubSelect + 2;
  m_clubSubName = m_parts.AddText(subName);
}

void ClubSelectionPanel::SetShotPhaseVisible(bool shotPhase) {
  SetVisible(!shotPhase);
}

void ClubSelectionPanel::SetVisible(bool visible) {
  m_parts.SetVisible(visible);
}

void ClubSelectionPanel::SetOpacity(float opacity) {
  m_parts.SetOpacity(opacity);
}

void ClubSelectionPanel::Shutdown() {
  m_parts.DestroyAll();
  m_background = {};
  m_qKey = {};
  m_eKey = {};
  m_pinIcon = {};
  m_pinHint = {};
  m_clubIcon = {};
  m_clubName = {};
  m_clubSubName = {};
  m_selectedIndex = -1;
}

} // namespace game::controllers::hud
