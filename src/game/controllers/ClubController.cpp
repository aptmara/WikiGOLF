/**
 * @file ClubController.cpp
 * @brief ClubController の実装
*/

#include "ClubController.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../core/Profiler.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../resources/ResourceManager.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "../systems/WikiTerrainSystem.h"
#include "../utils/AimPinClubSelection.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "../utils/TerrainBounds.h"
#include "../utils/TrajectorySimulation.h"
#include <algorithm>
#include <cmath>

namespace game::controllers {

using namespace DirectX;
using namespace game::components;

namespace {

/**
 * @brief ワールドの+Z方向を0としたヨー角から、ゴルファーモデルの回転を作る。
 * @details SkeletalModelは左手系へ変換して読み込むためモデル正面が-Zになる。
 *          その分を180度補正し、呼び出し側は「yaw方向を向く」とだけ考えればよい。
*/
XMVECTOR GolferRotationFromYaw(float yaw) {
  return XMQuaternionRotationRollPitchYaw(0.0f, yaw + XM_PI, 0.0f);
}

} // namespace

void ClubController::Initialize(ecs::World &world,
                                resources::ResourceManager &resource,
                                game::systems::WikiTerrainSystem *terrainSystem) {
  m_terrainSystem = terrainSystem;
  InitializeClubs();
  InitializeClubModel(world, resource);
}

void ClubController::Shutdown(ecs::World &world) {
  m_entityOwner.DestroyAll(world);
  m_clubModelEntity = UINT32_MAX;
}

ClubController::InputResult
ClubController::UpdateInput(const core::Input &input, const InputParams &params,
                            GolfGameState *state) {
  InputResult result;
  if (!params.allowInput) {
    return result;
  }

  // Q/E キーでクラブを切り替える（HUD 側にリスト表示を移管したため Expand 不要）
  if (input.GetKeyUp('E')) {
    result.clubChanged = SwitchClub(state, 1);
  } else if (input.GetKeyUp('Q')) {
    result.clubChanged = SwitchClub(state, -1);
  }

  return result;
}

std::string ClubController::GetPhaseClipName(const char *suffix) const {
  const bool isPutter = m_currentClub.categoryEN == "Putter";
  return (isPutter ? std::string("Putt_") : std::string("FullSwing_")) + suffix;
}

float ClubController::ClipDuration(const std::string &clipName) const {
  const graphics::AnimationClip *clip = m_golferModel.FindClip(clipName);
  return clip ? clip->duration : 0.0f;
}

float ClubController::GetGolferHeight() const {
  if (!m_golferModelValid) {
    return 2.0f;
  }
  return m_golferModel.GetBindPoseHeight() * kGolferScale;
}

float ClubController::GetImpactDelay() const {
  return m_currentClub.categoryEN == "Putter" ? kPuttImpactSeconds
                                              : kFullSwingImpactSeconds;
}

XMFLOAT3
ClubController::ConstrainToTerrain(const XMFLOAT3 &position) const {
  if (!m_terrainSystem) {
    return position;
  }

  const auto terrainData = m_terrainSystem->GetTerrainData();
  if (!terrainData || !game::utils::HasValidTerrainGrid(*terrainData)) {
    return position;
  }

  XMFLOAT3 result = game::utils::ClampToTerrainBounds(
      position, game::utils::CalculateTerrainWorldBounds(*terrainData));
  result.y = game::physics::ToVisualSurfaceHeight(
      m_terrainSystem->GetHeight(result.x, result.z));
  return result;
}

void ClubController::BeginGolferTeleport(const XMFLOAT3 &target) {
  m_golferTeleportTarget = target;
  m_golferWalking = false;

  if (m_golferFadeAlpha <= 0.0f) {
    m_golferStandPos = m_golferTeleportTarget;
    m_golferTeleportPhase = GolferTeleportPhase::FadingIn;
    return;
  }

  m_golferTeleportPhase = GolferTeleportPhase::FadingOut;
}

void ClubController::UpdateGolferTeleport(float dt) {
  const float fadeStep = dt / kGolferFadeSeconds;
  if (m_golferTeleportPhase == GolferTeleportPhase::FadingOut) {
    m_golferFadeAlpha = (std::max)(0.0f, m_golferFadeAlpha - fadeStep);
    if (m_golferFadeAlpha <= 0.0f) {
      m_golferStandPos = m_golferTeleportTarget;
      m_golferTeleportPhase = GolferTeleportPhase::FadingIn;
    }
  } else if (m_golferTeleportPhase == GolferTeleportPhase::FadingIn) {
    m_golferFadeAlpha = (std::min)(1.0f, m_golferFadeAlpha + fadeStep);
    if (m_golferFadeAlpha >= 1.0f) {
      m_golferTeleportPhase = GolferTeleportPhase::None;
    }
  }
}

namespace {

bool EndsWith(const std::string &s, const char *suffix) {
  const size_t n = std::char_traits<char>::length(suffix);
  return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

/** @brief 素材の遷移仕様に合わせたクロスフェード秒数*/
float CrossfadeSeconds(const std::string &from, const std::string &to) {
  if (from.empty()) {
    return 0.0f;
  }
  if (EndsWith(from, "_Charge") && EndsWith(to, "_Hold")) {
    return 0.0f; // 溜め終わりと維持の開始は同一姿勢（ゼロブレンド）
  }
  if (EndsWith(from, "_Hold") && EndsWith(to, "_Hit")) {
    return 0.08f; // 維持→打つは80msクロスフェード、Hitの時計は即開始
  }
  return 0.2f;
}

} // namespace

void ClubController::AdvanceClip(const std::string &clipName, bool loop,
                                 float dt) {
  if (clipName != m_currentClipName) {
    m_prevClipName = m_currentClipName;
    m_prevClipTime = m_clipTime;
    m_crossfadeDuration = CrossfadeSeconds(m_currentClipName, clipName);
    m_crossfadeTimer = 0.0f;
    m_currentClipName = clipName;
    m_clipTime = 0.0f;
  }

  m_clipTime += dt;
  const float duration = ClipDuration(clipName);
  if (duration > 0.0f) {
    m_clipTime = loop ? std::fmod(m_clipTime, duration)
                      : std::clamp(m_clipTime, 0.0f, duration);
  }

  if (m_crossfadeTimer < m_crossfadeDuration) {
    m_crossfadeTimer += dt;
  }
}

void ClubController::UpdateGolferPose(const graphics::GraphicsDevice &graphics,
                                      resources::ResourceManager &resource) {
  if (!m_golferModelValid) {
    return;
  }

  PROFILE_SCOPE("Golfer.Skinning");
  const graphics::AnimationClip *clip =
      m_golferModel.FindClip(m_currentClipName);
  if (m_crossfadeDuration > 0.0f && m_crossfadeTimer < m_crossfadeDuration) {
    const graphics::AnimationClip *prev =
        m_golferModel.FindClip(m_prevClipName);
    const float prevTime =
        prev ? std::clamp(m_prevClipTime, 0.0f, prev->duration) : 0.0f;
    m_golferModel.ComputeBlendedPose(prev, prevTime, clip, m_clipTime,
                                     m_crossfadeTimer / m_crossfadeDuration,
                                     m_golferPoseScratch);
  } else {
    m_golferModel.ComputePose(clip, m_clipTime, m_golferPoseScratch);
  }

  if (auto *mesh = resource.GetMesh(m_golferMeshHandle)) {
    PROFILE_SCOPE("Golfer.Upload");
    mesh->UpdateVertices(graphics.GetContext(), m_golferPoseScratch);
  }
}

void ClubController::UpdateAnimation(float dt,
                                     const graphics::GraphicsDevice &graphics,
                                     resources::ResourceManager &resource,
                                     ecs::Entity ballEntity,
                                     const XMFLOAT3 &shotDirection,
                                     const ShotState &shot, ClubModels models,
                                     ClubReadTransforms transforms) {
  auto *clubTr = models.Get<Transform>(m_clubModelEntity);
  auto *clubMr = models.Get<MeshRenderer>(m_clubModelEntity);
  auto *ballTr = transforms.Get<Transform>(ballEntity);

  if (!clubTr || !clubMr || !ballTr) {
    return;
  }

  // ゴルファーの構え位置候補: ボールから見て斜め後方、ショット方向を向いた位置。
  // ※ここでは「今のボール位置に対する理想の立ち位置」を計算するだけで、
  //   実際にその場へ移動するのはIdle中の歩行(下記)のみ。
  //   ショット実行中/結果表示中にボールが転がっても追従して瞬間移動しないようにする。
  const float facingYaw = std::atan2(shotDirection.x, shotDirection.z);
  const XMVECTOR localOffset =
      XMVectorSet(kGolferStanceOffsetX, 0.0f, kGolferStanceOffsetZ, 0.0f);
  const XMMATRIX rotMatrix = XMMatrixRotationY(facingYaw);
  const XMVECTOR worldOffset = XMVector3Transform(localOffset, rotMatrix);

  XMFLOAT3 targetStandPos;
  XMStoreFloat3(&targetStandPos,
               XMVectorAdd(XMLoadFloat3(&ballTr->position), worldOffset));
  // ゴルファーの足元はボールのY座標ではなく地面の高さに合わせる。
  // ボールがティーやスタートピンの上に乗って浮いている場合でも、
  // ゴルファーが宙に浮いて見えないようにするため。
  if (m_terrainSystem) {
    targetStandPos = ConstrainToTerrain(targetStandPos);
  } else {
    targetStandPos.y = ballTr->position.y;
  }

  if (!m_golferPositionInitialized) {
    // 初回は歩かずその場に配置し、ドット状に出現させる。
    m_golferStandPos = targetStandPos;
    m_golferPositionInitialized = true;
    m_golferFadeAlpha = 0.0f;
    m_golferTeleportPhase = GolferTeleportPhase::FadingIn;
  }

  const bool isIdlePhase = (shot.phase == ShotState::Phase::Idle);

  // 歩いている途中でショット体勢へ入った場合は、歩行を続けず構え位置へ
  // ドット状に消えてテレポートする。
  if (!isIdlePhase && m_golferWalking) {
    BeginGolferTeleport(targetStandPos);
  }

  // Idle中にボールが新しい位置にあると判定したら歩いて向かう。
  // ただし新ホール開始などの大移動はカメラに映っていないため瞬間移動でよい。
  if (isIdlePhase && !m_golferWalking &&
      m_golferTeleportPhase == GolferTeleportPhase::None) {
    const float dx = targetStandPos.x - m_golferStandPos.x;
    const float dz = targetStandPos.z - m_golferStandPos.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > kGolferTeleportDistance) {
      BeginGolferTeleport(targetStandPos);
    } else if (dist > kGolferWalkTriggerDistance) {
      m_golferWalking = true;
      m_golferWalkTarget = targetStandPos;
    }
  }

  if (m_golferTeleportPhase == GolferTeleportPhase::FadingOut) {
    // フェード中にも最新のボール位置とショット方向を反映する。
    m_golferTeleportTarget = targetStandPos;
  }
  UpdateGolferTeleport(dt);

  float yaw = facingYaw + XMConvertToRadians(kGolferYawOffsetDeg);
  std::string clipName = "Idle";
  bool loop = true;

  if (isIdlePhase && m_golferWalking) {
    const float dx = m_golferWalkTarget.x - m_golferStandPos.x;
    const float dz = m_golferWalkTarget.z - m_golferStandPos.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (dist < 0.05f) {
      m_golferStandPos = m_golferWalkTarget;
      m_golferWalking = false;
    } else {
      const float step = (std::min)(kGolferWalkSpeed * dt, dist);
      m_golferStandPos.x += dx / dist * step;
      m_golferStandPos.z += dz / dist * step;
      m_golferStandPos.y = m_golferWalkTarget.y;
      yaw = std::atan2(dx, dz); // 歩く方向を向く
    }
    clipName = "WalkInPlace";
    loop = true;
  }

  m_golferStandPos = ConstrainToTerrain(m_golferStandPos);

  clubTr->position = m_golferStandPos;
  XMStoreFloat4(&clubTr->rotation, GolferRotationFromYaw(yaw));

  clubMr->usesDitherFade = true;
  clubMr->color.w = m_golferFadeAlpha;
  clubMr->isVisible = m_golferFadeAlpha > 0.0f;

  const bool swingInProgress = m_clubAnimPhase == ClubAnimPhase::Downswing ||
                               m_clubAnimPhase == ClubAnimPhase::FollowThrough;
  const bool isExecuting = shot.phase == ShotState::Phase::Executing;
  const bool isImpactSwingCommitted =
      shot.phase == ShotState::Phase::ImpactTiming && shot.swingCommitted;
  const bool isShowingResult = shot.phase == ShotState::Phase::ShowResult ||
                               shot.phase == ShotState::Phase::RestoringCamera;
  const bool swinging = isExecuting || isImpactSwingCommitted ||
                        (isShowingResult && swingInProgress);

  if (swinging) {
    // 打つ・振り抜き(Hit)。インパクト確定の瞬間から再生し、クリップ開始から
    // GetImpactDelay()秒後(クラブ最下点)にシーン側がボールを発射する。
    clipName = GetPhaseClipName("Hit");
    loop = false;
    if (!swingInProgress && m_clubAnimPhase != ClubAnimPhase::Finished) {
      m_clubAnimPhase = ClubAnimPhase::Downswing;
      m_clubAnimTimer = 0.0f;
    }
    if (m_clubAnimPhase == ClubAnimPhase::Downswing &&
        m_currentClipName == clipName && m_clipTime >= ClipDuration(clipName)) {
      m_clubAnimPhase = ClubAnimPhase::FollowThrough;
    }
    if (m_clubAnimPhase == ClubAnimPhase::FollowThrough) {
      m_clubAnimTimer += dt;
      if (m_clubAnimTimer > 0.6f) {
        m_clubAnimPhase = ClubAnimPhase::Finished;
      }
    }
    if (m_clubAnimPhase == ClubAnimPhase::Finished) {
      // スイング後は構えていた場所でIdleへ戻る（ボールが止まったら歩いて追いかける）
      clipName = "Idle";
      loop = true;
    }
  } else {
    switch (shot.phase) {
    case ShotState::Phase::Idle:
      m_clubAnimPhase = ClubAnimPhase::Idle;
      m_clubAnimTimer = 0.0f;
      if (!m_golferWalking) {
        clipName = "Idle";
        loop = true;
      }
      break;

    case ShotState::Phase::PowerCharging:
    case ShotState::Phase::ImpactTiming: {
      // ため量(ゲージ値)に関わらず溜め(Charge)を最後まで再生し、維持(Hold)で待機する
      if (m_clubAnimPhase != ClubAnimPhase::Backswing) {
        m_clubAnimPhase = ClubAnimPhase::Backswing;
        m_chargeFinished = false;
      }
      const std::string chargeClip = GetPhaseClipName("Charge");
      if (!m_chargeFinished && m_currentClipName == chargeClip &&
          m_clipTime >= ClipDuration(chargeClip)) {
        m_chargeFinished = true;
      }
      clipName = m_chargeFinished ? GetPhaseClipName("Hold") : chargeClip;
      loop = m_chargeFinished;
      break;
    }

    default:
      clipName = "Idle";
      loop = true;
      break;
    }
  }

  AdvanceClip(clipName, loop, dt);
  UpdateGolferPose(graphics, resource);
}

XMFLOAT3 ClubController::BeginCelebration(const XMFLOAT3 &holePos,
                                          const XMFLOAT3 &cameraPos) {
  const float h = GetGolferHeight();

  XMVECTOR toCam = XMVectorSet(cameraPos.x - holePos.x, 0.0f,
                               cameraPos.z - holePos.z, 0.0f);
  if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1e-4f) {
    toCam = XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
  }
  toCam = XMVector3Normalize(toCam);
  const XMVECTOR side =
      XMVectorSet(XMVectorGetZ(toCam), 0.0f, -XMVectorGetX(toCam), 0.0f);

  XMVECTOR spot = XMLoadFloat3(&holePos);
  spot = XMVectorAdd(spot, XMVectorScale(toCam, kCelebrateFrontRatio * h));
  spot = XMVectorAdd(spot, XMVectorScale(side, kCelebrateSideRatio * h));
  XMStoreFloat3(&m_celebrationSpot, spot);
  m_celebrationSpot.y = holePos.y;
  m_celebrationSpot = ConstrainToTerrain(m_celebrationSpot);

  const float dx = m_celebrationSpot.x - m_golferStandPos.x;
  const float dz = m_celebrationSpot.z - m_golferStandPos.z;
  if (!m_golferPositionInitialized ||
      std::sqrt(dx * dx + dz * dz) > kCelebrateMaxWalkRatio * h) {
    // 遠くにいる場合はドット状に消え、画面外(ポールの横方向)から
    // 歩いて入ってくる位置へテレポートする。
    XMFLOAT3 walkInPosition;
    XMStoreFloat3(
        &walkInPosition,
        XMVectorAdd(spot, XMVectorScale(side, kCelebrateWalkInRatio * h)));
    walkInPosition.y = holePos.y;
    BeginGolferTeleport(ConstrainToTerrain(walkInPosition));
    m_golferPositionInitialized = true;
  }

  m_golferWalking = false;
  m_clubAnimPhase = ClubAnimPhase::Idle;
  m_clubAnimTimer = 0.0f;
  m_celebrationStage = CelebrationStage::Walking;
  return m_celebrationSpot;
}

void ClubController::UpdateCelebration(float dt,
                                       const graphics::GraphicsDevice &graphics,
                                       resources::ResourceManager &resource,
                                       const XMFLOAT3 &cameraPos,
                                       ClubModels models) {
  if (m_celebrationStage == CelebrationStage::None) {
    return;
  }

  auto *tr = models.Get<Transform>(m_clubModelEntity);
  auto *mr = models.Get<MeshRenderer>(m_clubModelEntity);
  if (!tr || !mr || !m_golferModelValid) {
    m_celebrationStage = CelebrationStage::Done;
    return;
  }
  mr->usesDitherFade = true;
  UpdateGolferTeleport(dt);
  mr->color.w = m_golferFadeAlpha;
  mr->isVisible = m_golferFadeAlpha > 0.0f;

  if (m_golferTeleportPhase != GolferTeleportPhase::None) {
    m_golferStandPos = ConstrainToTerrain(m_golferStandPos);
    tr->position = m_golferStandPos;
    const float teleportYaw =
        std::atan2(m_celebrationSpot.x - m_golferStandPos.x,
                   m_celebrationSpot.z - m_golferStandPos.z);
    XMStoreFloat4(&tr->rotation, GolferRotationFromYaw(teleportYaw));
    AdvanceClip("Idle", true, dt);
    UpdateGolferPose(graphics, resource);
    return;
  }

  std::string clipName = "Celebrate";
  bool loop = false;
  // 到着後はカメラの方を向く（歩行時と同じく+Zを正面とする向き）
  float yaw = std::atan2(cameraPos.x - m_golferStandPos.x,
                         cameraPos.z - m_golferStandPos.z);

  if (m_celebrationStage == CelebrationStage::Walking) {
    const float dx = m_celebrationSpot.x - m_golferStandPos.x;
    const float dz = m_celebrationSpot.z - m_golferStandPos.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (dist < 0.05f) {
      m_golferStandPos = m_celebrationSpot;
      m_celebrationStage = CelebrationStage::Celebrating;
    } else {
      const float step = (std::min)(kGolferWalkSpeed * dt, dist);
      m_golferStandPos.x += dx / dist * step;
      m_golferStandPos.z += dz / dist * step;
      m_golferStandPos.y = m_celebrationSpot.y;
      yaw = std::atan2(dx, dz);
      clipName = "WalkInPlace";
      loop = true;
    }
  }

  if (m_celebrationStage == CelebrationStage::Celebrating &&
      m_currentClipName == clipName && m_clipTime >= ClipDuration(clipName)) {
    m_clubAnimTimer += dt;
    if (m_clubAnimTimer > kCelebrateHoldSeconds) {
      m_celebrationStage = CelebrationStage::Done;
    }
  }

  m_golferStandPos = ConstrainToTerrain(m_golferStandPos);

  tr->position = m_golferStandPos;
  XMStoreFloat4(&tr->rotation, GolferRotationFromYaw(yaw));

  AdvanceClip(clipName, loop, dt);
  UpdateGolferPose(graphics, resource);
}

void ClubController::EndCelebration() {
  m_celebrationStage = CelebrationStage::None;
  m_golferPositionInitialized = false; // 次のコースではボール横に取り直す
  m_golferWalking = false;
  m_golferFadeAlpha = 0.0f;
  m_golferTeleportPhase = GolferTeleportPhase::None;
  m_clubAnimPhase = ClubAnimPhase::Idle;
  m_clubAnimTimer = 0.0f;
}

bool ClubController::GetCelebrateRemainingSeconds(float &outSeconds) const {
  if (m_celebrationStage != CelebrationStage::Celebrating &&
      m_celebrationStage != CelebrationStage::Done) {
    return false;
  }
  if (m_currentClipName != "Celebrate") {
    return false;
  }
  outSeconds = (std::max)(0.0f, ClipDuration("Celebrate") - m_clipTime);
  return true;
}

bool ClubController::GetGolferFaceWorldPosition(ClubReadTransforms transforms,
                                                XMFLOAT3 &outPos) const {
  if (!m_golferModelValid) {
    return false;
  }
  auto *tr = transforms.Get<Transform>(m_clubModelEntity);
  if (!tr) {
    return false;
  }
  XMFLOAT3 local{};
  if (!m_golferModel.ComputeBoneVertexCentroid("Head", m_golferPoseScratch,
                                               local)) {
    return false;
  }
  XMStoreFloat3(&outPos, XMVector3TransformCoord(XMLoadFloat3(&local),
                                                 tr->GetWorldMatrix()));
  return true;
}

const ClubController::Club &ClubController::GetCurrentClub() const {
  return m_currentClub;
}

int ClubController::GetCurrentClubIndex() const { return m_currentClubIndex; }

float ClubController::GetRecommendedCameraDistance(float fieldScale) const {
  if (m_currentClub.categoryEN == "Putter") {
    return 3.0f * fieldScale;
  }
  if (m_currentClub.categoryEN == "Wedge") {
    return 4.0f * fieldScale;
  }
  return 5.0f * fieldScale;
}

void ClubController::InitializeClubs() {
  m_availableClubs.clear();

  m_availableClubs = {
      {"ドライバー", 119.0f, 10.5f, "Assets/textures/Clubs/1W_driver.png", 1.0f, "DR", "Driver"},
      {"ウッド", 79.0f, 18.0f, "Assets/textures/Clubs/5W_fairway_wood.png", 1.0f, "FW", "Wood"},
      {"アイアン", 55.0f, 31.0f, "Assets/textures/Clubs/7I_iron.png", 1.0f, "IR", "Iron"},
      {"ピッチングウェッジ", 28.0f, 45.0f, "Assets/textures/Clubs/PW_pitching_wedge.png", 1.0f, "PW", "Wedge"},
      {"サンドウェッジ", 21.0f, 56.0f, "Assets/textures/Clubs/SW_sand_wedge.png", 1.0f, "SW", "Wedge"},
      {"パター", 10.0f, 0.0f, "Assets/textures/Clubs/PT_putter.png", 1.0f, "PT", "Putter"},
  };

  // 各クラブの基準飛距離(平坦・無風フェアウェイ基準)を動的に算出する。
  // ExecuteShotと予測線(ShotGuidePath)はこの表を通じて「目標飛距離→初速」を
  // 逆引きするため、maxPower/launchAngleを調整すればここも自動で追従する。
  for (auto &club : m_availableClubs) {
    game::physics::BallPhysicsParams ballParams;
    ballParams.rollingFrictionScale = club.rollingFrictionScale;
    club.carryTable = game::physics::BuildCarryDistanceTable(
        club.maxPower, club.launchAngle, ballParams);
    club.baseCarryDistance = club.carryTable.distances.empty()
                                 ? 0.0f
                                 : club.carryTable.distances.back();
  }

  m_currentClubIndex = 0;
  m_currentClub = m_availableClubs[0];

}

void ClubController::InitializeClubModel(ecs::World &world,
                                         resources::ResourceManager &resource) {
  m_clubModelEntity = m_entityOwner.Create(world);

  auto &tr = world.Add<Transform>(m_clubModelEntity);
  tr.position = {0.0f, 0.0f, 0.0f};
  tr.scale = {1.0f, 1.0f, 1.0f};

  auto &mr = world.Add<MeshRenderer>(m_clubModelEntity);
  mr.shader = resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                  L"Assets/shaders/BasicPS.hlsl");
  mr.color = {0.9f, 0.9f, 0.9f, 1.0f};
  mr.isVisible = false;
  mr.usesDitherFade = true;

  m_golferModelValid =
      m_golferModel.LoadFromFile("Assets/models/G01_Robot_Golfer_Phases.glb");

  if (m_golferModelValid) {
    tr.scale = {kGolferScale, kGolferScale, kGolferScale};

    m_golferPoseScratch = m_golferModel.GetBindPoseVertices();
    m_golferMeshHandle = resource.CreateDynamicSkinnedMesh(
        m_golferPoseScratch, m_golferModel.GetIndices());
    mr.mesh = m_golferMeshHandle;

    // パーツごとのbaseColorFactorを頂点カラーとして焼き込んで塗り分けている
    // （SkeletalModel::LoadFromFile参照）。このモデルの埋め込みテクスチャは
    // 透明背景+デカール線のみの装飾用画像で、機体全体のベースカラーとして
    // 適用するとアルファテストでデカール以外が破棄されワイヤーフレーム状に
    // なってしまうため使用しない（1メッシュ=1テクスチャの制約のため、
    // パーツ単色とデカールの部分適用を両立できない）。
    mr.hasTexture = false;
    mr.color = {1.0f, 1.0f, 1.0f, 1.0f};

    LOG_INFO("WikiGolf", "Robot golfer model loaded (scale={})",
             kGolferScale);
  } else {
    LOG_ERROR("WikiGolf", "Robot golfer model load failed. Falling back to "
                          "the static club model");
    mr.mesh = resource.LoadMesh("Assets/models/golf_club.glb");
    tr.scale = {0.5f, 0.5f, 0.5f};
  }

  m_clubAnimPhase = ClubAnimPhase::Idle;
  m_clubAnimTimer = 0.0f;
  m_currentClipName = "Idle";
  m_clipTime = 0.0f;

  LOG_INFO("WikiGolf", "Golf club model initialized");
}

bool ClubController::SwitchClub(GolfGameState *state, int direction) {
  if (m_availableClubs.empty()) {
    return false;
  }

  m_currentClubIndex += direction;
  if (m_currentClubIndex < 0) {
    m_currentClubIndex = static_cast<int>(m_availableClubs.size()) - 1;
  }
  if (m_currentClubIndex >= static_cast<int>(m_availableClubs.size())) {
    m_currentClubIndex = 0;
  }

  m_currentClub = m_availableClubs[m_currentClubIndex];
  if (state) {
    state->rollingFrictionScale = m_currentClub.rollingFrictionScale;
  }

  LOG_INFO("WikiGolf", "Switched Club: {}", m_currentClub.name);
  return true;
}

bool ClubController::SelectClubForAimPin(
    const std::vector<float> &requiredPowerRatios, bool pathHasAbnormalSlope,
    GolfGameState *state) {
  if (m_availableClubs.empty() ||
      requiredPowerRatios.size() != m_availableClubs.size()) {
    return false;
  }

  std::vector<game::utils::AimPinClubCandidate> candidates;
  candidates.reserve(m_availableClubs.size());
  for (size_t i = 0; i < m_availableClubs.size(); ++i) {
    const auto &club = m_availableClubs[i];
    candidates.push_back({requiredPowerRatios[i], club.baseCarryDistance,
                          club.categoryEN == "Putter"});
  }

  const size_t bestIndex =
      game::utils::SelectAimPinClubIndex(candidates, pathHasAbnormalSlope);
  return SelectClubByIndex(state, bestIndex);
}

bool ClubController::ResetToFirstClub(GolfGameState *state) {
  return SelectClubByIndex(state, 0);
}

bool ClubController::SelectClubByIndex(GolfGameState *state, size_t index) {
  if (index >= m_availableClubs.size()) {
    return false;
  }

  m_currentClubIndex = static_cast<int>(index);
  m_currentClub = m_availableClubs[index];
  if (state) {
    state->rollingFrictionScale = m_currentClub.rollingFrictionScale;
  }

  LOG_INFO("WikiGolf", "Switched to club: {}", m_currentClub.name);
  return true;
}

void AnimateGolfer(ClubController &club, float dt,
                   const graphics::GraphicsDevice &graphics,
                   resources::ResourceManager &resource, ecs::Entity ballEntity,
                   const DirectX::XMFLOAT3 &shotDirection,
                   const game::components::ShotState &shot,
                   ClubController::ClubModels models,
                   ClubController::ClubReadTransforms transforms) {
  club.UpdateAnimation(dt, graphics, resource, ballEntity, shotDirection, shot,
                       models, transforms);
}

} // namespace game::controllers
