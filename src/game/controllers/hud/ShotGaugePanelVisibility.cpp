/**
 * @file ShotGaugePanelVisibility.cpp
 * @brief ショットゲージパネルの表示切り替えと後始末
*/

#include "ShotGaugePanel.h"


namespace game::controllers::hud {

void ShotGaugePanel::ResetTimers() {
  m_entranceElapsed = 99.0f;
  m_zoneElapsed = 99.0f;
  m_confirmElapsed = 99.0f;
  m_resultActive = false;
  m_wasCommitted = false;
  m_resultElapsed = 0.0f;
}

void ShotGaugePanel::Reset() {
  UpdateJudge(L"", {1.0f, 1.0f, 1.0f, 1.0f});
  m_gauge.Edit([](game::components::UIBarGauge &gauge) {
    gauge.value = 0.0f;
    gauge.markerValue = 0.0f;
    gauge.isVisible = false;
    gauge.mode = game::components::UIBarGaugeMode::Power;
    gauge.showImpactZones = false;
    gauge.showAimPinMarker = false;
    gauge.aimPinValue = 0.0f;
    gauge.resultActive = false;
    gauge.confirmElapsed = 99.0f;
    gauge.opacity = 1.0f;
  });
  ResetTimers();
  m_previousPhase = game::components::ShotState::Phase::Idle;
}

void ShotGaugePanel::SetGaugeVisible(bool visible) {
  m_gauge.SetVisible(visible);
}

void ShotGaugePanel::SetImpactZonesVisible(bool visible) {
  m_gauge.Edit([&](game::components::UIBarGauge &gauge) {
    gauge.showImpactZones = visible;
  });
}

void ShotGaugePanel::SetVisible(bool visible) {
  if (visible) {
    return;
  }
  // 残っている結果表示を止めないと、次の更新でゲージが再表示されてしまう。
  m_resultActive = false;
  SetGaugeVisible(false);
  m_judge.SetVisible(false);
}

void ShotGaugePanel::Shutdown() {
  m_parts.DestroyAll();
  m_gauge = {};
  m_judge = {};
  ResetTimers();
  m_previousPhase = game::components::ShotState::Phase::Idle;
}

} // namespace game::controllers::hud
