/**
 * @file MinimapController.cpp
 * @brief MinimapController の実装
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

MinimapController::Parts::Parts(ecs::World &world)
    : images(world), texts(world), transforms(world), skyboxes(world),
      cameras(world), golfState(world.GetGlobal<GolfGameState>()),
      aimPin(world.GetGlobal<AimPinState>()) {}

void MinimapController::Initialize(Config cfg,
                                   const graphics::GraphicsDevice &graphics) {
  m_cfg = cfg;
  m_minimapRenderer = std::make_unique<game::systems::MapSys>();
  m_minimapRenderer->Initialize(
      graphics.GetDevice(), static_cast<int>(game::ui::kMinimapWidth),
      static_cast<int>(game::ui::kMinimapHeight));

  // 変化駆動レンダリングの状態をリセット（初回は必ず1回描画させる）
  m_minimapHasRenderedOnce = false;
  m_lastRenderedCenter = {0.0f, 0.0f, 0.0f};
  m_lastRenderedZoom = -1.0f;
  m_lastRenderedFieldWidth = -1.0f;
  m_lastRenderedFieldDepth = -1.0f;
  m_lastRenderedSpan = -1.0f;
  m_lastRenderedMoveCount = -1;
  m_pendingMoveCount = -1;
}

void MinimapController::Shutdown(ecs::World &world) {
  m_entityOwner.DestroyAll(world);
  m_guideOverlay.Shutdown(world);
  m_mapHelpLines.clear();
  m_mapHoleIcons.clear();
  m_minimapRenderer.reset();
  m_minimapRenderPending = false;

  m_minimapEntity = UINT32_MAX;
  m_minimapMarkerEntity = UINT32_MAX;
  m_minimapBallIconEntity = UINT32_MAX;
  m_minimapPulseMarkerEntity = UINT32_MAX;
  m_aimPinMarkerEntity = UINT32_MAX;
  m_minimapHelpEntity = UINT32_MAX;
  m_minimapKeyHintEntity = UINT32_MAX;
  m_mapViewportBoundsEntity = UINT32_MAX;
  m_holeHoverLabelEntity = UINT32_MAX;
  m_landingPreviewRangeEntity = UINT32_MAX;
  m_landingPreviewCenterEntity = UINT32_MAX;
  m_mapZoomIndicatorBg = UINT32_MAX;
  m_mapZoomIndicatorText = UINT32_MAX;
  m_mapCoordText = UINT32_MAX;
  m_mapDistanceText = UINT32_MAX;
  m_mapHelpPanelBg = UINT32_MAX;
  m_mapHelpTitle = UINT32_MAX;
  m_mapOpenHintBg = UINT32_MAX;
  m_mapOpenHintText = UINT32_MAX;
  m_flagFilterDropdownEntity = UINT32_MAX;
  m_flagFilterDropdownOpen = false;
  m_flagFilterToggles.clear();
}

/**
 * @brief ミニマップUI全体の表示状態を切り替えます。
 *
 * 入力: 表示フラグ（visible）
 * 変更: UIImageやUITextの表示フラグ
 * 出力: なし（副作用としてコンポーネントの表示状態が変化）
*/
void MinimapController::SetVisible(const Parts &parts, bool visible) {
    if (!visible && m_isVisible) {
      // 非表示化：再表示時に必ず1回再描画させるため状態を無効化する
      m_minimapHasRenderedOnce = false;
      m_minimapRenderPending = false;
      m_lastRenderedMoveCount = -1;
    }
    m_isVisible = visible;
    auto setUIImg = [&](ecs::Entity e, bool v) {
        if (e == UINT32_MAX) return;
        if (auto* img = parts.images.Get<components::UIImage>(e)) img->visible = v;
    };
    auto setUITxt = [&](ecs::Entity e, bool v) {
        if (e == UINT32_MAX) return;
        if (auto* t = parts.texts.Get<components::UIText>(e)) t->visible = v;
    };

    // 表示中のマーカー・ホール・軌道はUpdateMinimapが個別に管理する。
    // 毎フレームのSetVisible(true)で消すと、更新間引き中に点滅する。
    setUIImg(m_minimapEntity,            visible);
    setUIImg(m_minimapKeyHintEntity,     visible);
    setUITxt(m_minimapHelpEntity,        visible && !m_isMapView);
    setUITxt(m_mapViewportBoundsEntity,  visible && m_isMapView);
    if (visible) {
      UpdateFlagFilterToggles(parts.texts, parts.golfState);
      return;
    }

    // 非表示要求時だけ動的要素をすべて確実に隠す。
    setUITxt(m_minimapMarkerEntity,      false);
    setUIImg(m_minimapBallIconEntity,    false);
    setUITxt(m_minimapPulseMarkerEntity, false);
    setUITxt(m_aimPinMarkerEntity,       false);
    m_guideOverlay.Hide(parts.images);
    setUITxt(m_holeHoverLabelEntity,     false);
    setUITxt(m_flagFilterDropdownEntity, false);
    for (const auto& toggle : m_flagFilterToggles) {
      setUITxt(toggle.entity, false);
    }

    // ズームインジケーター
    setUITxt(m_mapZoomIndicatorBg,   false); // マップビュー時のみ表示のため常にfalse
    setUITxt(m_mapZoomIndicatorText, false);

    // 座標・距離テキスト（マップビュー時のみ）
    setUITxt(m_mapCoordText,    false);
    setUITxt(m_mapDistanceText, false);

    // ヘルプパネル
    setUITxt(m_mapHelpPanelBg, false);
    setUITxt(m_mapHelpTitle,   false);
    for (auto e : m_mapHelpLines) setUITxt(e, false);

    // 簡易操作ヒント
    setUITxt(m_mapOpenHintBg,   false);
    setUITxt(m_mapOpenHintText, false);

    // ホールアイコン
    for (auto& icon : m_mapHoleIcons) {
        setUIImg(icon.iconEntity, false);
    }
}

void MinimapController::SetHudOpacity(const Parts &parts, float opacity) {
    const float effectiveOpacity =
        m_isMapView ? 1.0f : std::clamp(opacity, 0.0f, 1.0f);
    parts.images.Each(
        [&](ecs::Entity entity, components::UIImage& image) {
          if (m_entityOwner.Owns(entity)) image.opacity = effectiveOpacity;
        });
    parts.texts.Each(
        [&](ecs::Entity entity, components::UIText& text) {
          if (m_entityOwner.Owns(entity)) text.opacity = effectiveOpacity;
        });
}

} // namespace game::controllers
