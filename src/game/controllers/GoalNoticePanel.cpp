/**
 * @file GoalNoticePanel.cpp
 * @brief GoalNoticePanel の実装
*/

#include "GoalNoticePanel.h"
#include "../components/UIText.h"
#include "../utils/UIConstants.h"

namespace game::controllers {

namespace {

constexpr int kLayerVeil = 26;

} // namespace

void GoalNoticePanel::Initialize(game::ui::UiParts courseInfoParts,
                                 game::ui::UiParts veilParts,
                                 const Content &content) {
  Shutdown();

  // ゲーム中のHUDと同じ表示。帰属表示も含むので、記事が見えている間ずっと出す
  m_courseInfo.Initialize(std::move(courseInfoParts));
  m_courseInfo.SetPages(content.currentTitle, content.goalTitle);
  m_courseInfo.SetVisible(true);
  // 紙が明るくなるのに合わせて出す（Update）
  m_courseInfoOpacity = 0.0f;
  m_courseInfo.SetOpacity(m_courseInfoOpacity);

  m_veilParts = std::move(veilParts);
  if (content.useVeil) {
    components::UIText text;
    text.fullScreenCover = true;
    text.style.bgColor = game::ui::kColorBgDark;
    text.layer = kLayerVeil;
    m_veil = m_veilParts.AddText(text);
  }
}

void GoalNoticePanel::Update(float elapsed,
                             const utils::ArticleArrivalTiming &timing) {
  if (m_veil.IsValid()) {
    const float opacity = utils::CalculatePaperOpacity(elapsed, timing);
    m_veil.SetOpacity(opacity);
    m_veil.SetVisible(opacity > 0.001f);
  }
  const float courseInfoOpacity =
      utils::CalculatePaperBrightness(elapsed, timing);
  if (courseInfoOpacity != m_courseInfoOpacity) {
    m_courseInfoOpacity = courseInfoOpacity;
    m_courseInfo.SetOpacity(m_courseInfoOpacity);
  }
}

void GoalNoticePanel::Shutdown() {
  m_courseInfo.Shutdown();
  m_veilParts.DestroyAll();
  m_veil = {};
}

} // namespace game::controllers
