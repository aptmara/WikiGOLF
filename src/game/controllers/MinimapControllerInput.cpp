/**
 * @file MinimapControllerInput.cpp
 * @brief MinimapControllerInput の実装
*/

#include "MinimapController.h"
#include "MinimapControllerInternals.h"
#include "../components/Transform.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/Camera.h"
#include "../components/Skybox.h"
#include "../components/WikiComponents.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../ecs/World.h"
#include "../utils/UIConstants.h"
#include <algorithm>
#include <cmath>
#include <format>

using namespace DirectX;
using namespace game::components;


namespace game::controllers {

using namespace DirectX;
using namespace game::components;

/**
 * @brief 入力によるマップビューの終了処理をまとめて行います。
*/
MinimapController::MapViewResult MinimapController::CloseMapViewByInput(
    const Parts &parts, GolfGameState *golfState, ecs::Entity skyboxEntity,
    const char *reason) {
  if (!m_isMapView) return {};
  const MapViewResult result = ToggleMapView(parts, golfState, skyboxEntity);
  LOG_INFO("MinimapController", "Map view closed ({})", reason);
  ++m_inputActivity.closed;
  return result;
}

/**
 * @brief ユーザー入力を処理しマップビュー操作に反映します。
*/
MinimapController::MapViewResult MinimapController::ProcessInput(
    const core::Input &input, float dt, float time, const Parts &parts,
    GolfGameState *golfState, int mouseX, int mouseY, float fieldWidth,
    float fieldDepth, ecs::Entity skyboxEntity,
    const InputPermissions &permissions) {
  MapViewResult result;
  const bool isOniMode = golfState && golfState->isOniMode;
  if (!isOniMode && !m_isMapView && m_isVisible &&
      input.GetMouseButtonDown(0)) {
    const minimap_detail::MarkerBounds dropdownBounds{
        m_flagFilterDropdownX, m_flagFilterDropdownY,
        m_flagFilterDropdownWidth, m_flagFilterDropdownHeight};
    if (m_flagFilterDropdownEntity != UINT32_MAX &&
        minimap_detail::ContainsScreenPoint(
            dropdownBounds, static_cast<float>(mouseX),
            static_cast<float>(mouseY))) {
      m_flagFilterDropdownOpen = !m_flagFilterDropdownOpen;
      UpdateFlagFilterToggles(parts.texts, golfState);
      return result;
    }

    if (m_flagFilterDropdownOpen) {
      for (const auto &toggle : m_flagFilterToggles) {
        const minimap_detail::MarkerBounds bounds{
            toggle.x, toggle.y, toggle.width, toggle.height};
        if (!minimap_detail::ContainsScreenPoint(
                bounds, static_cast<float>(mouseX),
                static_cast<float>(mouseY))) {
          continue;
        }
        if (m_flagFilterAvailable[toggle.filterIndex]) {
          m_flagFilterEnabled[toggle.filterIndex] =
              !m_flagFilterEnabled[toggle.filterIndex];
          UpdateFlagFilterToggles(parts.texts, golfState);
        }
        return result;
      }
    }
  }

  if (input.GetKeyDown('M')) {
    if (!m_isMapView) {
      if (permissions.openWithM) {
        result = ToggleMapView(parts, golfState, skyboxEntity);
        ++m_inputActivity.opened;
        const char *mapViewState = "OFF";
        if (m_isMapView) {
          mapViewState = "ON";
        }
        LOG_INFO("MinimapController", "Map view: {}", mapViewState);
      }
    } else if (permissions.closeWithM) {
      // Mは開閉のトグル。閉じた直後のマップ操作は行わない。
      return CloseMapViewByInput(parts, golfState, skyboxEntity, "M");
    }
  }

  if (!m_isMapView) return result;

  // 動的な最大ズーム倍率を算出（フィールドサイズを考慮）
  float extent = (std::max)(fieldWidth, fieldDepth);
  m_maxMapZoom = game::utils::CalculateMaxMapZoom(extent, minimap_detail::kMinMapViewSpan, m_baseMaxMapZoom);

  // マップビューの操作処理
  if (permissions.closeWithEscape && input.GetKeyDown(VK_ESCAPE)) {
    const MapViewResult closed =
        CloseMapViewByInput(parts, golfState, skyboxEntity, "ESC");
    result.freeCursor = result.freeCursor || closed.freeCursor;
  }

  if (permissions.recenter &&
      (input.GetKeyDown(VK_SPACE) || input.GetKeyDown('C'))) {
    SyncMapCenterToBall(parts.transforms, 0.0f, fieldWidth, fieldDepth, true);
    m_targetMapZoom = std::clamp(fieldWidth / std::max(10.0f, fieldWidth * 0.25f), game::ui::kMapMinZoom, m_maxMapZoom);
  }

  if (permissions.fitCourse && input.GetKeyDown('F')) {
    SyncMapCenterToBall(parts.transforms, 0.0f, fieldWidth, fieldDepth, true);
    float extentVal = (std::max)(fieldWidth, fieldDepth);
    m_targetMapZoom = extentVal / 220.0f * 0.9f;
    m_targetMapZoom = std::clamp(m_targetMapZoom, game::ui::kMapMinZoom, m_maxMapZoom);
  }

  if (permissions.resetZoom && input.GetKeyDown('0')) {
    m_targetMapZoom = 1.0f;
  }

  if (permissions.toggleHelp && input.GetKeyDown(VK_OEM_2)) { // '/' or '?'
    m_mapHelpVisible = !m_mapHelpVisible;
    ++m_inputActivity.helpToggled;
  }

  float wheel = input.GetMouseScrollDelta();
  if (permissions.zoomWithWheel && wheel != 0.0f) {
    m_targetMapZoom *= std::pow(1.12f, wheel);
    m_targetMapZoom = game::utils::ClampMapZoom(m_targetMapZoom, game::ui::kMapMinZoom, m_maxMapZoom);
    ++m_inputActivity.wheelZoomed;
  }
  if (permissions.zoomWithKeys &&
      (input.GetKeyDown(VK_OEM_PLUS) || input.GetKeyDown(VK_ADD))) {
    m_targetMapZoom *= 1.12f;
    m_targetMapZoom = game::utils::ClampMapZoom(m_targetMapZoom, game::ui::kMapMinZoom, m_maxMapZoom);
  }
  if (permissions.zoomWithKeys &&
      (input.GetKeyDown(VK_OEM_MINUS) || input.GetKeyDown(VK_SUBTRACT))) {
    m_targetMapZoom /= 1.12f;
    m_targetMapZoom = game::utils::ClampMapZoom(m_targetMapZoom, game::ui::kMapMinZoom, m_maxMapZoom);
  }

  float zoomLerp = 1.0f - std::exp(-10.0f * dt);
  m_mapZoom += (m_targetMapZoom - m_mapZoom) * zoomLerp;

  const bool panHeld =
      (permissions.panWithLeftDrag && input.GetMouseButton(0)) ||
      (permissions.panWithRightDrag && input.GetMouseButton(1));
  if (panHeld) {
    int deltaX = mouseX - m_prevMouseX;
    int deltaY = mouseY - m_prevMouseY;
    if (deltaX != 0 || deltaY != 0) {
      float extent = std::max(fieldWidth, fieldDepth);
      float viewSpan = extent / std::max(0.01f, m_mapZoom);
      float panSpeed = viewSpan * game::ui::kMapPanSpeedFactor;

      m_mapCenter.x -= deltaX * panSpeed;
      m_mapCenter.y += deltaY * panSpeed;
      m_mapPanVelocity = {0.0f, 0.0f};
      ++m_inputActivity.panned;
    }
  }

  DirectX::XMFLOAT2 beforeClamp = m_mapCenter;
  m_mapCenter = game::utils::ClampMapCenter(m_mapCenter, fieldWidth, fieldDepth, 2.0f);

  if (beforeClamp.x != m_mapCenter.x || beforeClamp.y != m_mapCenter.y) {
    m_mapBoundaryHitTime = time;
    if (beforeClamp.x != m_mapCenter.x) m_mapPanVelocity.x *= -0.3f;
    if (beforeClamp.y != m_mapCenter.y) m_mapPanVelocity.y *= -0.3f;
  }

  m_prevMouseX = mouseX;
  m_prevMouseY = mouseY;
  return result;
}

bool MinimapController::IsPointerOverFlagFilters(int mouseX,
                                                 int mouseY) const {
  if (m_isMapView || !m_isVisible) {
    return false;
  }
  const minimap_detail::MarkerBounds dropdownBounds{
      m_flagFilterDropdownX, m_flagFilterDropdownY,
      m_flagFilterDropdownWidth, m_flagFilterDropdownHeight};
  if (m_flagFilterDropdownEntity != UINT32_MAX &&
      minimap_detail::ContainsScreenPoint(
          dropdownBounds, static_cast<float>(mouseX),
          static_cast<float>(mouseY))) {
    return true;
  }
  if (!m_flagFilterDropdownOpen) {
    return false;
  }
  for (const auto &toggle : m_flagFilterToggles) {
    const minimap_detail::MarkerBounds bounds{
        toggle.x, toggle.y, toggle.width, toggle.height};
    if (minimap_detail::ContainsScreenPoint(
            bounds, static_cast<float>(mouseX),
            static_cast<float>(mouseY))) {
      return true;
    }
  }
  return false;
}

} // namespace game::controllers
