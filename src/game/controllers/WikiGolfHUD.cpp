/**
 * @file WikiGolfHUD.cpp
 * @brief 通常時画面のHUDを管理するコントローラー
 *
 * 通常時は四隅へ必要情報を寄せ、中央のプレー領域を空ける。
 *
 * 入力: GolfGameState, ShotState, クラブ情報, 風情報, カメラ情報
 * 出力: UIText/UIImage/UIBarGauge エンティティの表示・テキスト更新
 *
 * 呼び出し元: WikiGolfScene::OnUpdate -> m_hud->Update(...)
*/
#include "WikiGolfHUD.h"
#include "hud/HudStyles.h"
#include "../../ecs/World.h"
#include "../components/UIText.h"
#include "../components/UIImage.h"
#include "../components/WikiComponents.h"
#include "../../core/StringUtils.h"
#include "../utils/ShotGaugeRules.h"
#include "../utils/UIConstants.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace game {
namespace controllers {

// =====================================================
// Initialize
// =====================================================

void WikiGolfHUD::Initialize(ecs::World& world,
                             graphics::TextRenderer* textRenderer) {
    m_textRenderer = textRenderer;
    m_courseInfoPanel.Initialize(game::ui::UiParts(world));
    m_windPanel.Initialize(game::ui::UiParts(world));
    m_clubSelectionPanel.Initialize(game::ui::UiParts(world));
    m_shotGaugePanel.Initialize(game::ui::UiParts(world));
    m_minimapDecorationPanel.Initialize(game::ui::UiParts(world));
    m_normalHudOpacity = 1.0f;
    m_shotSequenceActive = false;
    m_isVisible = true;
    m_tutorialPresentation = false;
    m_tutorialShowCourseInfo = false;
    m_tutorialShowClubSelection = false;
    m_tutorialShowMinimapDecoration = false;
}

void WikiGolfHUD::Shutdown() {
    m_courseInfoPanel.Shutdown();
    m_clubSelectionPanel.Shutdown();
    m_minimapDecorationPanel.Shutdown();
    m_shotGaugePanel.Shutdown();
    m_windPanel.Shutdown();
    m_textRenderer = nullptr;
    m_elapsedTime = 0.0f;
    m_normalHudOpacity = 1.0f;
    m_shotSequenceActive = false;
    m_isVisible = true;
    m_tutorialPresentation = false;
    m_tutorialShowCourseInfo = false;
    m_tutorialShowClubSelection = false;
    m_tutorialShowMinimapDecoration = false;
}

// =====================================================
// Update
// =====================================================

void WikiGolfHUD::Update(float dt,
                         const game::components::GolfGameState& state,
                         game::components::ShotState::Phase shotPhase,
                         bool swingCommitted,
                         float currentPower, float confirmedPower,
                         float confirmedImpact, float impactCenter,
                         float windSpeed, const DirectX::XMFLOAT2& windDir, float cameraYaw,
                         const std::vector<ClubUIData>& clubs,
                         int currentClubIndex,
                         float distanceToTarget, float heightDiff,
                         const game::components::AimPinState* aimPin)
{
    m_elapsedTime += dt;

    m_courseInfoPanel.Update(state);
    m_windPanel.Update(m_elapsedTime, windSpeed, windDir, cameraYaw,
                       state.currentMaterial);
    m_clubSelectionPanel.Update(m_textRenderer, m_elapsedTime, clubs,
                                currentClubIndex);

    ClubUIData currentClubData;
    if (currentClubIndex >= 0 && currentClubIndex < clubs.size()) {
        currentClubData = clubs[currentClubIndex];
    }
    m_shotGaugePanel.Update(dt, shotPhase, currentPower, confirmedPower,
                            confirmedImpact, impactCenter, currentClubData,
                            aimPin, swingCommitted);
    UpdateNormalHudTransition(dt, shotPhase);
}

void WikiGolfHUD::UpdateNormalHudTransition(
    float dt, game::components::ShotState::Phase shotPhase) {
    using Phase = game::components::ShotState::Phase;
    const bool active = shotPhase == Phase::PowerCharging ||
                        shotPhase == Phase::ImpactTiming ||
                        shotPhase == Phase::Executing;
    if (active) {
        m_shotSequenceActive = true;
        m_normalHudOpacity = 0.0f;
    } else {
        if (m_shotSequenceActive) {
            m_shotSequenceActive = false;
            m_normalHudOpacity = 0.0f;
        }
        const float duration = game::ui::kNormalHudFadeDuration;
        m_normalHudOpacity = std::min(
            1.0f, m_normalHudOpacity + std::max(0.0f, dt) / duration);
    }
    ApplyNormalHudOpacity();
}

void WikiGolfHUD::ApplyNormalHudOpacity() {
    const bool visible = m_isVisible && m_normalHudOpacity > 0.001f;
    const bool showAll = !m_tutorialPresentation;
    m_courseInfoPanel.SetVisible(
        visible && (showAll || m_tutorialShowCourseInfo));
    m_windPanel.SetVisible(visible && showAll);
    m_clubSelectionPanel.SetVisible(
        visible && (showAll || m_tutorialShowClubSelection));
    m_minimapDecorationPanel.SetVisible(
        visible && (showAll || m_tutorialShowMinimapDecoration));
    m_courseInfoPanel.SetOpacity(m_normalHudOpacity);
    m_windPanel.SetOpacity(m_normalHudOpacity);
    m_clubSelectionPanel.SetOpacity(m_normalHudOpacity);
    m_minimapDecorationPanel.SetOpacity(m_normalHudOpacity);
}

void WikiGolfHUD::UpdatePowerGauge(float fillValue, float markerValue,
                                   float minPower, float maxPower) {
    m_shotGaugePanel.UpdatePowerGauge(fillValue, markerValue, minPower,
                                      maxPower);
}

void WikiGolfHUD::UpdateJudge(const std::wstring& text,
                              const DirectX::XMFLOAT4& color) {
    m_shotGaugePanel.UpdateJudge(text, color);
}

void WikiGolfHUD::ResetShotUI() {
    m_shotGaugePanel.Reset();
    SetShotPhaseUIVisible(false);
}

void WikiGolfHUD::SetGaugeVisible(bool visible) {
    m_shotGaugePanel.SetGaugeVisible(visible);
}

void WikiGolfHUD::SetImpactZonesVisible(bool visible) {
    m_shotGaugePanel.SetImpactZonesVisible(visible);
}

// -------------------------------------------------------
// 通常時 <-> ショット時 UI 切り替え
// 入力: shotPhase = true なら ゲージ表示、クラブリスト薄く
// 変更: ショットボタン/操作ヘルプの visible を制御
// 出力: 各エンティティの visible 変更
// -------------------------------------------------------
void WikiGolfHUD::SetShotPhaseUIVisible(bool shotPhase) {
    if (shotPhase) {
        m_shotSequenceActive = true;
        m_normalHudOpacity = 0.0f;
        ApplyNormalHudOpacity();
    }

} // SetShotPhaseUIVisible

// -----------------------------------------------------------------
// HUD全体の表示/非表示切り替え（ロード中は非表示）
// 入力: visible=false → 全UIエンティティを非表示
// 変更: UIText の visible フラグを一括更新
// 出力: なし（副作用: ECS UIText コンポーネントの visible 変更）
// -----------------------------------------------------------------
void WikiGolfHUD::SetVisible(bool visible) {
    m_isVisible = visible;
    ApplyNormalHudOpacity();
    m_shotGaugePanel.SetVisible(visible);

}

void WikiGolfHUD::SetTutorialPresentation(
    bool enabled, bool showCourseInfo, bool showClubSelection,
    bool showMinimapDecoration) {
    m_tutorialPresentation = enabled;
    m_tutorialShowCourseInfo = showCourseInfo;
    m_tutorialShowClubSelection = showClubSelection;
    m_tutorialShowMinimapDecoration = showMinimapDecoration;
    ApplyNormalHudOpacity();
}

} // namespace controllers
} // namespace game
