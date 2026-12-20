/**
 * @file AimDistancePanel.cpp
 * @brief AimDistancePanel の実装
*/

#include "AimDistancePanel.h"
#include "HudStyles.h"
#include "../../components/UIImage.h"
#include "../../components/UIText.h"
#include "../../utils/UIConstants.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace game::controllers::hud {

namespace {

constexpr float kPinLineHeight = 3.0f;

/** @brief バーの塗り色をパワー割合に応じて選びます。*/
DirectX::XMFLOAT4 FillColorForRatio(float ratio) {
  if (ratio >= 0.75f) {
    return game::ui::kColorWarning;
  }
  if (ratio >= 0.40f) {
    return game::ui::kColorSuccess;
  }
  return game::ui::kColorAccent;
}

} // namespace

void AimDistancePanel::Initialize(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);
  const float x = game::ui::kAimGraphX;
  const float y = game::ui::kAimGraphY;
  const float w = game::ui::kAimGraphWidth;
  const float h = game::ui::kAimGraphHeight;

  game::components::UIText track;
  track.x = x;
  track.y = y;
  track.width = w;
  track.height = h;
  ApplySurfaceStyle(track.style, game::ui::kRadiusBar);
  track.visible = false;
  track.layer = game::ui::kLayerShotPanel - 1;
  m_track = m_parts.AddText(track);

  game::components::UIText fill;
  fill.x = x + 2.0f;
  fill.y = y + h - 2.0f;
  fill.width = w - 4.0f;
  fill.height = 0.0f;
  fill.style.bgColor = game::ui::kColorAccent;
  fill.style.cornerRadius = game::ui::kRadiusBar * 0.7f;
  fill.visible = false;
  fill.layer = game::ui::kLayerShotPanel;
  m_fill = m_parts.AddText(fill);

  game::components::UIText maxLabel;
  maxLabel.x = x - 30.0f;
  maxLabel.y = y - 20.0f;
  maxLabel.width = w + 60.0f;
  maxLabel.height = 16.0f;
  maxLabel.style = graphics::TextStyle::CardLabel();
  maxLabel.style.align = graphics::TextAlign::Center;
  maxLabel.visible = false;
  maxLabel.layer = game::ui::kLayerShotPanel + 1;
  m_maxLabel = m_parts.AddText(maxLabel);

  game::components::UIText valueLabel;
  valueLabel.x = x - 30.0f;
  valueLabel.width = w + 60.0f;
  valueLabel.height = 16.0f;
  valueLabel.style = graphics::TextStyle::ShotPanelValue();
  valueLabel.style.align = graphics::TextAlign::Center;
  valueLabel.style.fontSize = game::ui::kAimGraphValueFont;
  valueLabel.style.hasShadow = true;
  valueLabel.style.shadowColor = {0.0f, 0.0f, 0.0f, 0.5f};
  valueLabel.visible = false;
  valueLabel.layer = game::ui::kLayerShotPanel + 2;
  m_valueLabel = m_parts.AddText(valueLabel);

  // ピン距離の高さを示す横線（バーいっぱいの幅、細い帯）
  game::components::UIText pinLine;
  pinLine.x = x - 4.0f;
  pinLine.width = w + 8.0f;
  pinLine.height = kPinLineHeight;
  pinLine.style.bgColor = game::ui::kColorSpecial;
  pinLine.visible = false;
  pinLine.layer = game::ui::kLayerShotPanel + 1;
  m_pinLine = m_parts.AddText(pinLine);

  // ピンマーカー: 既存の風向き矢印アイコンを横向きに倒して転用し、
  // バーの高さ位置を指す「刺さったピン」の代わりとする。
  game::components::UIImage pinMarker = game::components::UIImage::Create(
      "Assets/textures/ui_wind_arrow.png", 0, 0);
  pinMarker.width = game::ui::kAimGraphMarkerSize;
  pinMarker.height = game::ui::kAimGraphMarkerSize;
  pinMarker.rotation = -DirectX::XM_PIDIV2; // 左向き = バーを指す
  pinMarker.visible = false;
  pinMarker.layer = game::ui::kLayerShotPanel + 2;
  m_pinMarker = m_parts.AddImage(pinMarker);

  game::components::UIText pinLabel;
  pinLabel.width = 170.0f; // 距離に加えて高低差・射程外の注記まで入る幅
  pinLabel.height = 16.0f;
  pinLabel.style = graphics::TextStyle::CardLabel();
  pinLabel.style.color = game::ui::kColorSpecial;
  pinLabel.style.align = graphics::TextAlign::Left;
  pinLabel.visible = false;
  pinLabel.layer = game::ui::kLayerShotPanel + 2;
  m_pinLabel = m_parts.AddText(pinLabel);
}

void AimDistancePanel::Update(game::components::ShotState::Phase phase,
                              float currentPower, float confirmedPower,
                              const game::components::AimPinState *aimPin,
                              const ClubUIData &currentClub) {
  const bool powerPhase =
      phase == game::components::ShotState::Phase::PowerCharging;
  const bool impactPhase =
      phase == game::components::ShotState::Phase::ImpactTiming;
  const bool hasPin = aimPin && aimPin->active;
  const bool shouldShow = !m_manuallyHidden && hasPin &&
                          (powerPhase || impactPhase) &&
                          currentClub.baseCarryDistance > 0.0f;

  if (!shouldShow) {
    m_parts.SetVisible(false);
    return;
  }
  m_parts.SetVisible(true);

  // ImpactTiming中は「強さ決定時のバー」＝確定パワーの高さで静止表示する。
  float ratio = powerPhase ? currentPower : confirmedPower;
  ratio = std::clamp(ratio, 0.0f, 1.0f);

  const float x = game::ui::kAimGraphX;
  const float y = game::ui::kAimGraphY;
  const float w = game::ui::kAimGraphWidth;
  const float h = game::ui::kAimGraphHeight;
  const float innerH = h - 4.0f;

  const float fillHeight = innerH * ratio;
  const float fillY = y + h - 2.0f - fillHeight;
  m_fill.Edit([&](game::components::UIText &fill) {
    fill.height = fillHeight;
    fill.y = fillY;
  });
  m_fill.SetBackgroundColor(FillColorForRatio(ratio));

  const int maxYards =
      std::clamp(static_cast<int>(std::round(currentClub.baseCarryDistance)),
                0, 9999);
  m_maxLabel.SetText(std::format(L"最大 {}y", maxYards));

  const int currentYards = std::clamp(
      static_cast<int>(std::round(currentClub.baseCarryDistance * ratio)), 0,
      9999);
  m_valueLabel.SetText(std::format(L"{}y", currentYards));
  m_valueLabel.SetY(fillY - 20.0f);
  m_valueLabel.SetColor(FillColorForRatio(ratio));

  // ピン位置は「水平距離 ÷ 最大飛距離」ではなく、高低差と風を織り込んで
  // 求めた必要パワー比の高さに出す。打ち上げならバーの上、打ち下ろしなら
  // 下へずれ、その高さでゲージを止めればピンに届く。
  const float pinRatio = std::clamp(aimPin->requiredPowerRatio, 0.0f, 1.0f);
  const float pinY = y + h - 2.0f - innerH * pinRatio;
  const bool outOfRange = !aimPin->reachable;
  const DirectX::XMFLOAT4 pinColor =
      outOfRange ? game::ui::kColorError : game::ui::kColorSpecial;

  m_pinLine.SetY(pinY - kPinLineHeight * 0.5f);
  m_pinLine.SetBackgroundColor(pinColor);

  m_pinMarker.Edit([&](game::components::UIImage &marker) {
    marker.x = x + w + 6.0f;
    marker.y = pinY - game::ui::kAimGraphMarkerSize * 0.5f;
  });

  const int pinYards = std::clamp(
      static_cast<int>(std::round(aimPin->distanceFromBall)), 0, 9999);
  const int heightDiff =
      static_cast<int>(std::round(std::abs(aimPin->heightFromBall)));
  std::wstring pinText = std::format(L"ピン {}y", pinYards);
  if (heightDiff >= 1) {
    // 打ち上げ/打ち下ろしの量。必要パワーが動いた理由を読み取れるようにする。
    pinText += std::format(L" {}{}m", aimPin->heightFromBall > 0.0f ? L"↑" : L"↓",
                           heightDiff);
  }
  if (outOfRange) {
    pinText += L" 届かない";
  }
  m_pinLabel.SetText(pinText);
  m_pinLabel.SetColor(pinColor);
  m_pinLabel.Edit([&](game::components::UIText &label) {
    label.x = x + w + 6.0f + game::ui::kAimGraphMarkerSize + 4.0f;
    label.y = pinY - 8.0f;
  });
}

void AimDistancePanel::SetVisible(bool visible) {
  m_manuallyHidden = !visible;
  if (visible) {
    return; // 実際の表示可否は次回Updateの条件判定に委ねる
  }
  m_parts.SetVisible(false);
}

void AimDistancePanel::Shutdown() {
  m_parts.DestroyAll();
  m_track = {};
  m_fill = {};
  m_maxLabel = {};
  m_valueLabel = {};
  m_pinLine = {};
  m_pinMarker = {};
  m_pinLabel = {};
  m_manuallyHidden = false;
}

} // namespace game::controllers::hud
