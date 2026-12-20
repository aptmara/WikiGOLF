/**
 * @file ShotController.cpp
 * @brief ShotController の実装
*/

#include "ShotController.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../components/PhysicsComponents.h"
#include "../components/WikiComponents.h"
#include "../components/Transform.h"
#include "../utils/CarryDistanceTable.h"
#include "../utils/ShotGaugeRules.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace game::controllers {

namespace {

void AdvanceGauge(float& value, float& direction, float speed, float dt) {
    value += direction * speed * dt;
    if (value >= 1.0f) {
        value = 1.0f;
        direction = -1.0f;
    } else if (value <= 0.0f) {
        value = 0.0f;
        direction = 1.0f;
    }
}

// 左ボタンは視点回転ドラッグとしても使うため、押下からこの距離(px)以上
// マウスが動いた場合はドラッグ扱いとし、パワーチャージ開始のクリックとは
// みなさない（CameraController::ProcessInputの回転条件と対になる）。
constexpr int kAimClickMoveThreshold = 6;

} // namespace

ShotInputResult ShotController::ProcessShot(float dt, bool canAim, const core::Input& input,
                                            game::components::GolfGameState& state,
                                            game::components::ShotState& shotState,
                                            const DirectX::XMFLOAT3& ballPosition) {
    ShotInputResult result;
    auto* shot = &shotState;

    bool debugClick = false;
#ifdef WIKIGOLF_DEBUG_TOOLS
    debugClick = UpdateDebugAutoShot(*shot, dt, canAim);
#endif

    switch (shot->phase) {
    case game::components::ShotState::Phase::Idle: {
        if (!canAim) {
            shot->aimClickTracking = false;
            break;
        }

        if (debugClick) {
            shot->aimClickTracking = false;
            shot->phase = game::components::ShotState::Phase::PowerCharging;
            shot->powerGaugePos = 0.0f;
            shot->powerGaugeDir = 1.0f;
            result.chargeStarted = true;
            break;
        }

        if (input.GetMouseButtonDown(0)) {
            const auto pos = input.GetMousePosition();
            shot->aimClickTracking = true;
            shot->aimClickPressX = pos.x;
            shot->aimClickPressY = pos.y;
        }

        // 押下から動かさずに離した場合だけ「クリック」として扱う。
        // しきい値以上動いた場合はCameraController側の視点回転ドラッグ
        // として消費されており、ここではチャージを開始しない。
        if (shot->aimClickTracking && input.GetMouseButtonUp(0)) {
            shot->aimClickTracking = false;
            const auto pos = input.GetMousePosition();
            const int dx = pos.x - shot->aimClickPressX;
            const int dy = pos.y - shot->aimClickPressY;
            if (dx * dx + dy * dy <= kAimClickMoveThreshold * kAimClickMoveThreshold) {
                // パワーチャージ開始
                shot->phase = game::components::ShotState::Phase::PowerCharging;
                shot->powerGaugePos = 0.0f;
                shot->powerGaugeDir = 1.0f;
                result.chargeStarted = true;
            }
        }
        break;
    }

    case game::components::ShotState::Phase::PowerCharging: {
        // パワー決定
        if (input.GetMouseButtonDown(0) || debugClick) {
            shot->confirmedPower = shot->powerGaugePos;
            shot->phase = game::components::ShotState::Phase::ImpactTiming;
            shot->impactGaugePos = 0.0f;
            shot->impactGaugeDir = 1.0f;
            // インパクトの「パーフェクト」位置を確定パワーの位置に合わせる。
            // 100%で止めたら中心も100%(狙った距離と判定中心をずらさない)。
            shot->impactPerfectCenter =
                game::utils::ResolveImpactPerfectCenter(shot->confirmedPower);
            result.powerDecided = true;
            break;
        }

        // 右クリックキャンセル
        if (input.GetMouseButtonDown(1)) {
            shot->Reset();
            result.cancelled = true;
            break;
        }

        // パワーゲージ往復
        AdvanceGauge(shot->powerGaugePos, shot->powerGaugeDir,
                     shot->powerGaugeSpeed, dt);
        break;
    }

    case game::components::ShotState::Phase::ImpactTiming: {
        // スイング中(最下点でボール発射待ち)は入力もゲージ進行も受け付けない
        if (shot->swingCommitted) {
            break;
        }

        // インパクト決定
        if (input.GetMouseButtonDown(0) || debugClick) {
            shot->confirmedImpact = shot->impactGaugePos;
            shot->swingCommitted = true;

            // 判定ロジック（パーフェクト中心はパワー確定位置に連動する）
            shot->judgement = game::utils::EvaluateImpactJudgement(
                shot->confirmedImpact, shot->impactPerfectCenter);

            state.lastShotPosition = ballPosition;
            result.shotFired = true;
            break;
        }

        // キャンセル
        if (input.GetMouseButtonDown(1)) {
            shot->Reset();
            result.cancelled = true;
            break;
        }

        // インパクトゲージ往復
        AdvanceGauge(shot->impactGaugePos, shot->impactGaugeDir,
                     shot->impactGaugeSpeed, dt);
        break;
    }

    default:
        break;
    }

    return result;
}

#ifdef WIKIGOLF_DEBUG_TOOLS
bool ShotController::UpdateDebugAutoShot(const game::components::ShotState& shotState, float dt, bool canAim) {
    if (!m_debugAutoShotRead) {
        m_debugAutoShotRead = true;
        char* value = nullptr;
        size_t length = 0;
        if (_dupenv_s(&value, &length, "WIKIGOLF_DEBUG_AUTO_SHOT") == 0 && value) {
            m_debugAutoShotWait = static_cast<float>(std::atof(value));
            std::free(value);
        }
    }
    if (!(m_debugAutoShotWait > 0.0f)) {
        return false;
    }
    const auto* shot = &shotState;

    const int phase = static_cast<int>(shot->phase);
    if (phase != m_debugAutoShotPhase) {
        m_debugAutoShotPhase = phase;
        m_debugAutoShotTimer = 0.0f;
    }
    m_debugAutoShotTimer += dt;
    using Phase = game::components::ShotState::Phase;
    constexpr float kTargetPower = 0.7f;
    constexpr float kImpactWindow = 0.04f;
    constexpr float kImpactGiveUpSeconds = 3.0f;
    switch (shot->phase) {
    case Phase::Idle:
        if (!canAim) {
            m_debugAutoShotTimer = 0.0f;
            return false;
        }
        return m_debugAutoShotTimer >= m_debugAutoShotWait;
    case Phase::PowerCharging:
        return shot->powerGaugePos >= kTargetPower;
    case Phase::ImpactTiming:
        if (shot->swingCommitted) {
            return false;
        }
        // フレームが重くて判定帯を飛び越えても止まらないよう、一定時間で打つ
        if (std::abs(shot->impactGaugePos - shot->impactPerfectCenter) <= kImpactWindow ||
            m_debugAutoShotTimer >= kImpactGiveUpSeconds) {
            LOG_INFO("Debug", "Debug auto shot: power={:.2f}", shot->confirmedPower);
            return true;
        }
        return false;
    default:
        return false;
    }
}
#endif

StruckBall ShotController::ExecuteShot(game::components::GolfGameState& state,
                                       game::components::ShotState& shot,
                                       game::components::RigidBody* ballBody,
                                       const game::components::Transform* ballTransform,
                                       const DirectX::XMFLOAT3& shotDir,
                                       const ClubController::Club& club) {
    state.shotCount++;
    state.totalShotCount++;

    // 「基本飛距離からの変位」でショットの強さを決定する。
    // ゲージ比率と判定結果を距離の倍率として基準飛距離に掛け、
    // 目標飛距離をクラブごとのキャリー距離テーブルで初速へ逆引きする。
    const float distanceRatio = game::utils::ClampGaugeValue(
        shot.confirmedPower > 0.0f ? shot.confirmedPower : shot.powerGaugePos);
    const float judgementMultiplier =
        game::utils::GetJudgementDistanceMultiplier(shot.judgement);
    const float targetDistance =
        club.baseCarryDistance * distanceRatio * judgementMultiplier;
    const float power =
        game::utils::LookupSpeedForDistance(club.carryTable, targetDistance);

    float angleRad = DirectX::XMConvertToRadians(club.launchAngle);
    float vy = power * std::sin(angleRad);
    float vxz = power * std::cos(angleRad);

    // インパクト確定後は針が止まるので、impactGaugeDir は確定した瞬間の向きのまま。
    const bool impactLate = game::utils::IsImpactLate(
        shot.confirmedImpact, shot.impactPerfectCenter, shot.impactGaugeDir);
    const DirectX::XMFLOAT3 finalDir = game::utils::ApplyImpactSideError(
        shotDir, shot.judgement, impactLate);

    if (ballBody) {
        ballBody->velocity = {finalDir.x * vxz, vy, finalDir.z * vxz};
        ballBody->angularVelocity = {0.0f, 0.0f, 0.0f}; // simplified
    }
    state.isBallGrounded = false;
    state.currentBallSpeed = power;

    shot.phase = game::components::ShotState::Phase::Executing;
    // ゲージの可視性（インパクト確定後の保持表示含む）は HUD 側で一元管理する。

    StruckBall struck;
    struck.speed = power;
    struck.direction = finalDir;
    if (ballTransform) {
        struck.hasPosition = true;
        struck.position = ballTransform->position;
    }
    return struck;
}

} // namespace game::controllers
