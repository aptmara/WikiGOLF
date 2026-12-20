/**
 * @file WindPanel.cpp
 * @brief 参考HUDに合わせた風・地形情報表示
 */

#include "WindPanel.h"
#include "../../components/UIImage.h"
#include "../../components/UIText.h"
#include "../../components/WikiComponents.h"
#include "../../utils/UIConstants.h"
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace game::controllers::hud {
namespace {

const char *SurfaceTexture(game::components::TerrainMaterial terrain) {
  using game::components::TerrainMaterial;
  switch (terrain) {
  case TerrainMaterial::Fairway:
    return "Assets/all_terrain_ui_assets/fairway.png";
  case TerrainMaterial::Rough:
    return "Assets/all_terrain_ui_assets/rough.png";
  case TerrainMaterial::Bunker:
    return "Assets/all_terrain_ui_assets/bunker.png";
  case TerrainMaterial::Green:
    return "Assets/all_terrain_ui_assets/green.png";
  case TerrainMaterial::Ice:
    return "Assets/all_terrain_ui_assets/ice.png";
  case TerrainMaterial::Water:
    return "Assets/all_terrain_ui_assets/water.png";
  case TerrainMaterial::Lava:
    return "Assets/all_terrain_ui_assets/lava.png";
  case TerrainMaterial::Stone:
    return "Assets/all_terrain_ui_assets/rock.png";
  default:
    return "Assets/all_terrain_ui_assets/rough.png";
  }
}

const wchar_t *SurfaceLabel(game::components::TerrainMaterial terrain) {
  using game::components::TerrainMaterial;
  switch (terrain) {
  case TerrainMaterial::Fairway:
    return L"フェアウェイ";
  case TerrainMaterial::Rough:
    return L"ラフ";
  case TerrainMaterial::Bunker:
    return L"バンカー";
  case TerrainMaterial::Green:
    return L"グリーン";
  case TerrainMaterial::Ice:
    return L"アイス";
  case TerrainMaterial::Water:
    return L"ウォーター";
  case TerrainMaterial::Lava:
    return L"溶岩";
  case TerrainMaterial::Stone:
    return L"ストーン";
  default:
    return L"ラフ";
  }
}

std::wstring ResolveDirection(float angle) {
  constexpr float step = DirectX::XM_PI / 8.0f;
  if (angle > step && angle <= step * 3.0f) return L"↗";
  if (angle > step * 3.0f && angle <= step * 5.0f) return L"→";
  if (angle > step * 5.0f && angle <= step * 7.0f) return L"↘";
  if (angle > step * 7.0f || angle <= -step * 7.0f) return L"↓";
  if (angle < -step * 5.0f) return L"↙";
  if (angle < -step * 3.0f) return L"←";
  if (angle < -step) return L"↖";
  return L"↑";
}

} // namespace

void WindPanel::Initialize(game::ui::UiParts parts) {
  m_parts.DestroyAll();
  m_parts = std::move(parts);
  const float x = game::ui::kWindCardX;
  const float y = game::ui::kWindCardY;

  game::components::UIText background;
  background.x = x + 8.0f;
  background.y = y + 32.0f;
  background.width = 142.0f;
  background.height = 112.0f;
  background.style.bgColor = {0.05f, 0.08f, 0.07f, 0.68f};
  background.style.borderColor = {0.75f, 0.80f, 0.76f, 0.75f};
  background.style.borderWidth = 3.0f;
  background.style.cornerRadius = 56.0f;
  background.style.hasShadow = true;
  background.style.shadowColor = {0.0f, 0.0f, 0.0f, 0.6f};
  background.style.shadowOffsetY = 3.0f;
  background.layer = game::ui::kLayerWind - 1;
  m_background = m_parts.AddText(background);

  game::components::UIImage surface = game::components::UIImage::Create(
      "Assets/all_terrain_ui_assets/fairway.png", x + 29.0f, y - 5.0f);
  surface.width = 100.0f;
  surface.height = 94.0f;
  surface.layer = game::ui::kLayerWind + 1;
  m_surfaceTexture = m_parts.AddImage(surface);

  game::components::UIText label;
  label.text = L"フェアウェイ";
  label.x = x + 18.0f;
  label.y = y + 77.0f;
  label.width = 122.0f;
  label.height = 34.0f;
  label.style = graphics::TextStyle::Guide();
  label.style.fontFamily = "Kiwi Maru Medium";
  label.style.fontSize = 18.0f;
  label.layer = game::ui::kLayerWind + 2;
  m_label = m_parts.AddText(label);

  game::components::UIText value;
  value.text = L"--";
  value.x = x + 168.0f;
  value.y = y + 55.0f;
  value.width = 80.0f;
  value.height = 40.0f;
  value.style = graphics::TextStyle::Guide();
  value.style.fontFamily = "Share Tech Mono";
  value.style.fontSize = 29.0f;
  value.style.align = graphics::TextAlign::Right;
  value.layer = game::ui::kLayerWind + 1;
  m_value = m_parts.AddText(value);

  game::components::UIText direction;
  direction.text = L"↑ m/s";
  direction.x = x + 250.0f;
  direction.y = y + 61.0f;
  direction.width = 80.0f;
  direction.height = 32.0f;
  direction.style = graphics::TextStyle::Guide();
  direction.style.fontFamily = "Barlow Condensed SemiBold";
  direction.style.fontSize = 18.0f;
  direction.style.align = graphics::TextAlign::Left;
  direction.layer = game::ui::kLayerWind + 1;
  m_directionAndUnit = m_parts.AddText(direction);

  game::components::UIText rule;
  rule.x = x + 158.0f;
  rule.y = y + 96.0f;
  rule.width = game::ui::kWindCardWidth - 158.0f;
  rule.height = 2.0f;
  rule.style.bgColor = {1.0f, 1.0f, 1.0f, 0.9f};
  rule.layer = game::ui::kLayerWind;
  m_rule = m_parts.AddText(rule);
}

void WindPanel::Update(float elapsedTime, float windSpeed,
                       const DirectX::XMFLOAT2 &windDirection, float cameraYaw,
                       game::components::TerrainMaterial terrain) {
  m_surfaceTexture.SetTexture(SurfaceTexture(terrain));
  m_label.SetText(SurfaceLabel(terrain));

  wchar_t buffer[32];
  swprintf(buffer, 32, L"%.1f", windSpeed);
  m_value.SetText(buffer);

  if (!m_directionAndUnit.IsValid()) return;

  const DirectX::XMVECTOR worldDirection =
      DirectX::XMVectorSet(windDirection.x, 0.0f, windDirection.y, 0.0f);
  const DirectX::XMVECTOR cameraForward =
      DirectX::XMVectorSet(std::sin(cameraYaw), 0.0f, std::cos(cameraYaw),
                           0.0f);
  DirectX::XMFLOAT3 cross;
  DirectX::XMStoreFloat3(
      &cross, DirectX::XMVector3Cross(cameraForward, worldDirection));
  const float dot = DirectX::XMVectorGetX(
      DirectX::XMVector3Dot(cameraForward, worldDirection));
  m_directionAndUnit.SetText(ResolveDirection(std::atan2(cross.y, dot)) +
                             L" m/s");

  const float speedFactor = std::clamp(windSpeed / 12.0f, 0.0f, 1.0f);
  const float cycle = 0.55f * 1.9f / (1.9f + speedFactor * 4.6f);
  const float phase = std::fmod(elapsedTime, cycle) / cycle;
  const float rise = std::sin(phase * DirectX::XM_PI);
  m_directionAndUnit.SetY(game::ui::kWindCardY + 61.0f -
                          rise * (3.0f + std::min(windSpeed, 12.0f) * 0.5f));
}

void WindPanel::SetVisible(bool visible) { m_parts.SetVisible(visible); }

void WindPanel::SetOpacity(float opacity) { m_parts.SetOpacity(opacity); }

void WindPanel::Shutdown() {
  m_parts.DestroyAll();
  m_background = {};
  m_surfaceTexture = {};
  m_label = {};
  m_value = {};
  m_directionAndUnit = {};
  m_rule = {};
}

} // namespace game::controllers::hud
