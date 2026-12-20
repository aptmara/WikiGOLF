/**
 * @file CourseInfoPanel.cpp
 * @brief コース情報パネルの実装
*/

#include "CourseInfoPanel.h"
#include "HudStyles.h"
#include "../../../core/StringUtils.h"
#include "../../components/UIText.h"
#include "../../components/WikiComponents.h"
#include "../../utils/UIConstants.h"

namespace game::controllers::hud {
namespace {

void SetTextIfChanged(game::ui::TextPart &part, const std::wstring &value) {
  const auto *text = part.Read();
  if (!text || text->text == value) {
    return;
  }
  part.SetText(value);
}

/**
 * @brief 打数の行を「通算 5打 / パー9 ・ この記事 2打」の形にします。
 * @details パーが不明(0)のときはパーを出さない。
*/
std::wstring FormatScore(int totalShots, int roundPar, int pageShots) {
  std::wstring text = L"通算 " + std::to_wstring(totalShots) + L"打";
  if (roundPar > 0) {
    text += L" / パー" + std::to_wstring(roundPar);
  }
  text += L" ・ この記事 " + std::to_wstring(pageShots) + L"打";
  return text;
}

} // namespace

void CourseInfoPanel::Initialize(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);
  const float x = game::ui::kBrowserHudX;
  const float y = game::ui::kBrowserHudY;
  constexpr float kPanelWidth = game::ui::kBrowserHudWidth;
  constexpr float kLabelWidth = game::ui::kBrowserLabelWidth;
  constexpr float kRowHeight = game::ui::kBrowserRowHeight;

  game::components::UIText currentRule;
  currentRule.x = x;
  currentRule.y = y + kRowHeight;
  currentRule.width = kPanelWidth;
  currentRule.height = 2.0f;
  currentRule.style.bgColor = {1.0f, 1.0f, 1.0f, 0.9f};
  currentRule.visible = true;
  currentRule.layer = game::ui::kLayerBrowser;
  m_currentRule = m_parts.AddText(currentRule);

  game::components::UIText currentLabel;
  currentLabel.text = L"現在";
  currentLabel.x = x;
  currentLabel.y = y + 4.0f;
  currentLabel.width = kLabelWidth;
  currentLabel.height = 26.0f;
  ApplyCourseInfoLabelStyle(currentLabel.style);
  currentLabel.visible = true;
  currentLabel.layer = game::ui::kLayerBrowser + 1;
  m_currentLabel = m_parts.AddText(currentLabel);

  game::components::UIText currentPage;
  currentPage.text = L"読み込み中…";
  currentPage.x = x + kLabelWidth;
  currentPage.y = y;
  currentPage.width = kPanelWidth - kLabelWidth;
  currentPage.height = 30.0f;
  ApplyCourseInfoNameStyle(currentPage.style);
  currentPage.visible = true;
  currentPage.layer = game::ui::kLayerBrowser + 1;
  m_currentPage = m_parts.AddText(currentPage);

  game::components::UIText targetLabel;
  targetLabel.text = L"ゴール";
  targetLabel.x = x;
  targetLabel.y = y + kRowHeight + 8.0f;
  targetLabel.width = kLabelWidth;
  targetLabel.height = 26.0f;
  ApplyCourseInfoLabelStyle(targetLabel.style);
  targetLabel.visible = true;
  targetLabel.layer = game::ui::kLayerBrowser + 1;
  m_targetLabel = m_parts.AddText(targetLabel);

  game::components::UIText targetPage;
  targetPage.text = L"読み込み中…";
  targetPage.x = x + kLabelWidth;
  targetPage.y = y + kRowHeight + 4.0f;
  targetPage.width = kPanelWidth - kLabelWidth;
  targetPage.height = 30.0f;
  ApplyCourseInfoNameStyle(targetPage.style);
  targetPage.visible = true;
  targetPage.layer = game::ui::kLayerBrowser + 1;
  m_targetPage = m_parts.AddText(targetPage);

  game::components::UIText targetRule;
  targetRule.x = x;
  targetRule.y = y + kRowHeight * 2.0f + 4.0f;
  targetRule.width = kPanelWidth;
  targetRule.height = 2.0f;
  targetRule.style.bgColor = {1.0f, 1.0f, 1.0f, 0.9f};
  targetRule.visible = true;
  targetRule.layer = game::ui::kLayerBrowser;
  m_targetRule = m_parts.AddText(targetRule);

  game::components::UIText attribution;
  attribution.text = game::ui::kArticleAttribution;
  attribution.x = x;
  attribution.y = y + kRowHeight * 2.0f + 8.0f;
  attribution.width = kPanelWidth;
  attribution.height = 20.0f;
  ApplyCourseInfoAttributionStyle(attribution.style);
  attribution.visible = true;
  attribution.layer = game::ui::kLayerBrowser + 1;
  m_attribution = m_parts.AddText(attribution);

  const float scoreY = y + kRowHeight * 2.0f + 32.0f;
  game::components::UIText scoreLabel;
  scoreLabel.text = L"打数";
  scoreLabel.x = x;
  scoreLabel.y = scoreY + 4.0f;
  scoreLabel.width = kLabelWidth;
  scoreLabel.height = 26.0f;
  ApplyCourseInfoLabelStyle(scoreLabel.style);
  scoreLabel.visible = true;
  scoreLabel.layer = game::ui::kLayerBrowser + 1;
  m_scoreLabel = m_parts.AddText(scoreLabel);

  game::components::UIText scoreValue;
  scoreValue.text = FormatScore(0, 0, 0);
  scoreValue.x = x + kLabelWidth;
  scoreValue.y = scoreY;
  scoreValue.width = kPanelWidth - kLabelWidth;
  scoreValue.height = 30.0f;
  ApplyCourseInfoNameStyle(scoreValue.style);
  scoreValue.visible = true;
  scoreValue.layer = game::ui::kLayerBrowser + 1;
  m_scoreValue = m_parts.AddText(scoreValue);
}

void CourseInfoPanel::Update(const game::components::GolfGameState &state) {
  SetPages(core::ToWString(state.currentPage),
           core::ToWString(state.targetPage));
  SetTextIfChanged(m_scoreValue,
                   FormatScore(state.totalShotCount, state.roundPar,
                               state.shotCount));
}

void CourseInfoPanel::SetPages(const std::wstring &currentPage,
                               const std::wstring &targetPage) {
  SetTextIfChanged(m_currentPage, currentPage);
  SetTextIfChanged(m_targetPage, targetPage);
}

void CourseInfoPanel::SetVisible(bool visible) { m_parts.SetVisible(visible); }

void CourseInfoPanel::SetOpacity(float opacity) { m_parts.SetOpacity(opacity); }

void CourseInfoPanel::Shutdown() {
  m_parts.DestroyAll();
  m_currentRule = {};
  m_currentLabel = {};
  m_currentPage = {};
  m_targetLabel = {};
  m_targetPage = {};
  m_targetRule = {};
  m_attribution = {};
  m_scoreLabel = {};
  m_scoreValue = {};
}

} // namespace game::controllers::hud
