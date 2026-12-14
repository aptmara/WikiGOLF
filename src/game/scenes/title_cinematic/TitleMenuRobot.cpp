/**
 * @file TitleMenuRobot.cpp
 * @brief メニュー内のゴルファーの移動、スイング、打球を更新する。
 */
#include "TitleMenuRobot.h"
#include "../../../core/GameContext.h"
#include "../../../core/Logger.h"
#include "../../../core/ScreenConstants.h"
#include "../../../ecs/EntityOwner.h"
#include "../../../ecs/World.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../components/Camera.h"
#include "../../components/GrassField.h"
#include "../../components/MeshRenderer.h"
#include "../../components/Transform.h"
#include "../../systems/GrassFieldBuilder.h"
#include <algorithm>
#include <cmath>
#include <windows.h>

namespace game::scenes::title_cinematic {

using namespace DirectX;

namespace {

constexpr float kPi = 3.14159265f;

// ロボットの画面での身長（仮想 1280x720 の px。立ち位置 0 での値）
constexpr float kTargetScreenHeightPx = 115.0f;

// 立ち位置の足元（仮想 1280x720 の画面座標）。バンカー（x 930〜1170, y 570〜640）の外
constexpr float kStandScreen[3][2] = {{1130.0f, 672.0f}, {975.0f, 692.0f}, {1195.0f, 612.0f}};
constexpr float kEntryScreenX = 1340.0f; ///< 入ってくる位置（画面の右外）

constexpr float kWalkSpeedPerHeight = 0.70f; ///< 歩く速さ[身長/秒]（WalkInPlace 1 周 1.2 秒に合わせる）
constexpr float kFadeSeconds = 0.25f;        ///< クリップのクロスフェード
constexpr float kYawFollow = 8.0f;           ///< 向きを回す速さ（指数）
constexpr float kYawMaxRate = 7.0f;          ///< 向きを回す上限[rad/秒]
constexpr float kBallRadiusPerHeight = 0.05f;

float WrapPi(float a) {
  while (a > kPi) a -= 2.0f * kPi;
  while (a < -kPi) a += 2.0f * kPi;
  return a;
}

float Smooth01(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

/** @brief 撮影用の指定（a / b / c / walk）。なければ 0 */
char ReadDebugMode() {
  static const char mode = [] () -> char {
  char value[16] = {};
  if (GetEnvironmentVariableA("WIKIGOLF_TITLE_DEBUG_ROBOT", value, sizeof(value)) == 0) return 0;
  if (value[0] == 'a' || value[0] == 'b' || value[0] == 'c') return value[0];
  if (value[0] == 'w') return 'w';
  return 0;
  }();
  return mode;
}

/** @brief 当たる瞬間のクラブ先端（導入のゴルファーと同じ求め方） */
bool ComputeClubTip(const graphics::SkeletalModel &model,
                    const std::vector<graphics::Vertex> &posed, XMFLOAT3 &out) {
  XMFLOAT3 club{}, hand{};
  if (!model.ComputeBoneVertexCentroid("Club", posed, club)) return false;
  out = club;
  if (model.ComputeBoneVertexCentroid("Hand_R", posed, hand)) {
    out = {club.x + (club.x - hand.x) * 0.88f, club.y + (club.y - hand.y) * 0.88f,
           club.z + (club.z - hand.z) * 0.88f};
  }
  return true;
}

} // namespace

TitleMenuRobot::TitleMenuRobot() {
  if (ReadDebugMode() != 0) {
    m_rng.seed(12345u);
  } else {
    m_rng.seed(std::random_device{}());
  }
}

float TitleMenuRobot::Rand(float a, float b) {
  return std::uniform_real_distribution<float>(a, b)(m_rng);
}

float TitleMenuRobot::GroundY(core::GameContext &ctx, float x, float z) const {
  if (const auto *source = ctx.world.GetGlobal<components::GrassFieldSource>();
      source && source->data) {
    return systems::SampleGrassFieldHeight(*source->data, x, z);
  }
  return 0.0f;
}

bool TitleMenuRobot::RayGround(core::GameContext &ctx, const XMFLOAT3 &origin,
                               const XMFLOAT3 &dir, XMFLOAT3 &hit) const {
  if (dir.y > -0.005f) return false;
  constexpr float kStep = 0.5f;
  constexpr float kMax = 140.0f;
  float prevT = 0.0f;
  for (float t = kStep; t <= kMax; t += kStep) {
    const float x = origin.x + dir.x * t;
    const float y = origin.y + dir.y * t;
    const float z = origin.z + dir.z * t;
    if (y <= GroundY(ctx, x, z)) {
      float lo = prevT, hi = t;
      for (int i = 0; i < 12; ++i) {
        const float mid = 0.5f * (lo + hi);
        const float mx = origin.x + dir.x * mid;
        const float mz = origin.z + dir.z * mid;
        if (origin.y + dir.y * mid <= GroundY(ctx, mx, mz)) {
          hi = mid;
        } else {
          lo = mid;
        }
      }
      hit = {origin.x + dir.x * hi, origin.y + dir.y * hi, origin.z + dir.z * hi};
      return true;
    }
    prevT = t;
  }
  return false;
}

/** @brief 画面座標（仮想解像度）の足元を地面に落とした、ワールドの位置 */
XMFLOAT3 TitleMenuRobot::StandAt(core::GameContext &ctx, int index, float screenXOverride) const {
  const auto *camTr = ctx.world.Get<components::Transform>(m_camera);
  XMFLOAT3 result = {6.5f, 0.0f, 8.0f};
  if (!camTr) return result;
  float fovY = XM_PIDIV4;
  if (const auto *cam = ctx.world.Get<components::Camera>(m_camera)) fovY = cam->fov;
  const float ty = std::tan(fovY * 0.5f);
  const float tx = ty * (core::kVirtualScreenWidth / core::kVirtualScreenHeight);
  float px;
  if (screenXOverride >= 0.0f) {
    px = screenXOverride;
  } else {
    px = kStandScreen[index][0];
  }
  const float py = kStandScreen[index][1];
  const float ndcX = px / (core::kVirtualScreenWidth * 0.5f) - 1.0f;
  const float ndcY = 1.0f - py / (core::kVirtualScreenHeight * 0.5f);
  const XMMATRIX m = XMMatrixRotationQuaternion(XMLoadFloat4(&camTr->rotation));
  const XMVECTOR d = XMVector3Normalize(XMVectorAdd(
      m.r[2], XMVectorAdd(XMVectorScale(m.r[0], ndcX * tx), XMVectorScale(m.r[1], ndcY * ty))));
  XMFLOAT3 dir{};
  XMStoreFloat3(&dir, d);
  XMFLOAT3 hit{};
  if (RayGround(ctx, camTr->position, dir, hit)) {
    result = hit;
  }
  return result;
}

/**
 * @brief 構え（Address の最後）のクラブ先端を球の位置とみなし、Hit クリップの中で
 *        先端が最もそこへ近づく時刻を当たる瞬間とします。
 * @param bySpeed true なら、近づく時刻ではなく先端が最も速い時刻にする
 *        （パットは Hit の最初と最後も構えの位置に戻るので、近さでは決まらない）
 */
TitleMenuRobot::Impact TitleMenuRobot::EstimateImpact(const char *clipName, bool bySpeed) const {
  Impact result;
  const graphics::AnimationClip *address = m_model.FindClip("Address");
  const graphics::AnimationClip *clip = m_model.FindClip(clipName);
  if (!address || !clip || clip->duration <= 0.0f) return result;
  std::vector<graphics::Vertex> tmp = m_model.GetBindPoseVertices();
  XMFLOAT3 ball{};
  m_model.ComputePose(address, address->duration, tmp);
  if (!ComputeClubTip(m_model, tmp, ball)) return result;
  result.tipLocal = ball;

  constexpr float kSample = 1.0f / 60.0f;
  const int n = static_cast<int>(clip->duration / kSample);
  float best = 1.0e9f;
  float bestSpeed = -1.0f;
  XMFLOAT3 prev{};
  for (int i = 0; i <= n; ++i) {
    const float t = static_cast<float>(i) * kSample;
    m_model.ComputePose(clip, t, tmp);
    XMFLOAT3 tip{};
    if (!ComputeClubTip(m_model, tmp, tip)) return result;
    const float dx = tip.x - ball.x, dy = tip.y - ball.y, dz = tip.z - ball.z;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (bySpeed) {
      if (i > 0) {
        const float vx = (tip.x - prev.x) / kSample, vy = (tip.y - prev.y) / kSample,
                    vz = (tip.z - prev.z) / kSample;
        const float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
        if (speed > bestSpeed) {
          bestSpeed = speed;
          best = dist;
          result.time = t - 0.5f * kSample;
          result.velLocal = {vx, vy, vz};
        }
      }
    } else if (dist < best) {
      best = dist;
      result.time = t;
      if (i > 0) {
        result.velLocal = {(tip.x - prev.x) / kSample, (tip.y - prev.y) / kSample,
                           (tip.z - prev.z) / kSample};
      }
    }
    prev = tip;
  }
  LOG_INFO("TitleMenuRobot", "{}: impact={:.2f}s dist={:.3f} ball=({:.3f},{:.3f},{:.3f}) vel=({:.2f},{:.2f},{:.2f})",
           clipName, result.time, best, ball.x, ball.y, ball.z, result.velLocal.x, result.velLocal.y,
           result.velLocal.z);
  return result;
}

bool TitleMenuRobot::Initialize(core::GameContext &ctx, ecs::EntityOwner &owner,
                                ecs::Entity cameraEntity) {
  m_camera = cameraEntity;
  const ULONGLONG initStart = GetTickCount64();
  if (!m_model.LoadFromFile("Assets/models/G01_Robot_Golfer_Phases.glb")) {
    LOG_WARN("TitleMenuRobot", "Robot model failed to load");
    return false;
  }
  const auto *camTr = ctx.world.Get<components::Transform>(m_camera);
  if (!camTr) return false;
  m_camPos = camTr->position;

  // 立ち位置と、身長が画面で kTargetScreenHeightPx になる倍率
  for (int i = 0; i < 3; ++i) {
    m_standScreen.push_back({kStandScreen[i][0], kStandScreen[i][1]});
    m_stands.push_back(StandAt(ctx, i));
  }
  m_entry = StandAt(ctx, 0, kEntryScreenX);
  {
    float fovY = XM_PIDIV4;
    if (const auto *cam = ctx.world.Get<components::Camera>(m_camera)) fovY = cam->fov;
    const XMMATRIX m = XMMatrixRotationQuaternion(XMLoadFloat4(&camTr->rotation));
    const XMVECTOR rel = XMVectorSubtract(XMLoadFloat3(&m_stands[0]), XMLoadFloat3(&camTr->position));
    const float depth = std::max(0.5f, XMVectorGetX(XMVector3Dot(rel, m.r[2])));
    const float pxPerWorld = core::kVirtualScreenHeight / (2.0f * depth * std::tan(fovY * 0.5f));
    m_height = kTargetScreenHeightPx / pxPerWorld;
    m_scale = m_height / std::max(m_model.GetBindPoseHeight(), 0.01f);
  }
  m_ballRadius = m_height * kBallRadiusPerHeight;

  m_impactFull = EstimateImpact("FullSwing_Hit", false);
  m_impactPutt = EstimateImpact("Putt_Hit", true);

  auto shader = ctx.resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                        L"Assets/shaders/BasicPS.hlsl");

  m_entity = owner.Create(ctx.world);
  auto &tr = ctx.world.Add<components::Transform>(m_entity);
  tr.position = m_stands[0];
  tr.scale = {m_scale, m_scale, m_scale};
  auto &mr = ctx.world.Add<components::MeshRenderer>(m_entity);
  mr.shader = shader;
  mr.hasTexture = false;
  mr.color = {1.0f, 1.0f, 1.0f, 1.0f};
  mr.boundsScale = 3.0f;
  mr.castShadow = true;
  mr.isVisible = false;
  m_scratch = m_model.GetBindPoseVertices();
  m_mesh = ctx.resource.CreateDynamicSkinnedMesh(m_scratch, m_model.GetIndices());
  mr.mesh = m_mesh;

  m_ballEntity = owner.Create(ctx.world);
  auto &btr = ctx.world.Add<components::Transform>(m_ballEntity);
  const auto sphere = ctx.resource.LoadMesh("builtin/sphere");
  float sphereRadius = 0.5f;
  if (const auto *sm = ctx.resource.GetMesh(sphere)) {
    sphereRadius = std::max(sm->GetBounds().Radius, 0.0001f);
  }
  m_ballScale = m_ballRadius / sphereRadius;
  btr.scale = {m_ballScale, m_ballScale, m_ballScale};
  auto &bmr = ctx.world.Add<components::MeshRenderer>(m_ballEntity);
  bmr.mesh = sphere;
  bmr.shader = shader;
  bmr.hasTexture = false;
  bmr.color = {0.98f, 0.98f, 0.96f, 1.0f};
  bmr.castShadow = true;
  bmr.isVisible = false;

  m_debugMode = ReadDebugMode();
  LOG_INFO("TitleMenuRobot", "init took {} ms", static_cast<unsigned long long>(GetTickCount64() - initStart));
  LOG_INFO("TitleMenuRobot", "init: height={:.2f} scale={:.3f} stand0=({:.2f},{:.2f},{:.2f})",
           m_height, m_scale, m_stands[0].x, m_stands[0].y, m_stands[0].z);
  return true;
}

float TitleMenuRobot::YawToCamera() const {
  return std::atan2(m_camPos.x - m_pos.x, m_camPos.z - m_pos.z);
}

void TitleMenuRobot::SetClip(const char *name, bool loop, float /*duration*/) {
  const graphics::AnimationClip *next = m_model.FindClip(name);
  if (!next) next = m_model.FindClip("Idle");
  if (next == m_clip && loop && m_clipLoop) return; // 歩き・待機の続き
  m_prevClip = m_clip;
  m_prevTime = m_clipTime;
  m_prevLoop = m_clipLoop;
  m_clip = next;
  m_clipTime = 0.0f;
  m_clipLoop = loop;
  if (m_prevClip) {
    m_fade = 0.0f;
  } else {
    m_fade = 1.0f;
  }
}

void TitleMenuRobot::StartStep(core::GameContext &ctx, const Step &step) {
  m_stepTime = 0.0f;
  m_impactDone = false;
  if (m_debugMode) {
    const char *stepName = step.clip;
    if (step.walk) {
      stepName = "Walk";
    }
    LOG_INFO("TitleMenuRobot", "t={:.2f} step {} walk={}", m_clock, stepName,
             step.walk);
  }
  switch (step.face) {
  case Face::Fixed: m_yawTarget = step.yaw; break;
  case Face::ToCamera: m_yawTarget = YawToCamera() + step.yawOffset; break;
  case Face::ToGlobe:
    m_yawTarget = std::atan2(m_globePos.x - m_pos.x, m_globePos.z - m_pos.z);
    break;
  case Face::Keep: break;
  }
  if (step.walk) {
    m_yawTarget = std::atan2(step.target.x - m_pos.x, step.target.z - m_pos.z);
    SetClip("WalkInPlace", true, 0.0f);
    return;
  }
  SetClip(step.clip, step.loop, step.duration);
  if (step.ev == Ev::PlaceFull) PlaceBall(ctx, false);
  if (step.ev == Ev::PlacePutt) PlaceBall(ctx, true);
  if (step.ev == Ev::HideBall) m_ballState = BallState::Hidden;
}

/** @brief 足元に球を置く（当たる瞬間のクラブ先端の真下。向きは打つ体勢の向き） */
void TitleMenuRobot::PlaceBall(core::GameContext &ctx, bool putt) {
  auto tip = m_impactFull.tipLocal;
  if (putt) {
    tip = m_impactPutt.tipLocal;
  }
  const XMMATRIX rot = XMMatrixRotationY(m_yawTarget + kPi);
  const XMVECTOR off = XMVector3TransformNormal(
      XMVectorSet(tip.x * m_scale, 0.0f, tip.z * m_scale, 0.0f), rot);
  m_ballPos = {m_pos.x + XMVectorGetX(off), 0.0f, m_pos.z + XMVectorGetZ(off)};
  m_ballPos.y = GroundY(ctx, m_ballPos.x, m_ballPos.z) + m_ballRadius;
  m_ballVel = {0.0f, 0.0f, 0.0f};
  m_ballState = BallState::Rest;
  m_ballTime = 0.0f;
}

/** @brief スイングの種類に応じて打球の初速度と飛行・転がりの状態を設定する。 */
void TitleMenuRobot::LaunchBall(bool putt) {
  if (m_ballState != BallState::Rest) return;
  const float sx = std::sin(m_shotDir), sz = std::cos(m_shotDir);
  m_ballTime = 0.0f;
  if (putt) {
    const float v = m_height * 1.8f;
    m_ballVel = {sx * v, 0.0f, sz * v};
    m_ballState = BallState::Rolling;
  } else {
    const float vh = m_height * 6.0f;
    m_ballVel = {sx * vh, m_height * 5.5f, sz * vh};
    m_ballState = BallState::Flying;
  }
}

void TitleMenuRobot::UpdateBall(core::GameContext &ctx, float dt) {
  auto *mr = ctx.world.Get<components::MeshRenderer>(m_ballEntity);
  auto *tr = ctx.world.Get<components::Transform>(m_ballEntity);
  if (!mr || !tr) return;
  float scaleMul = 1.0f;
  switch (m_ballState) {
  case BallState::Hidden:
  case BallState::Rest:
    break;
  case BallState::Flying: {
    m_ballTime += dt;
    m_ballVel.y -= m_height * 7.0f * dt;
    m_ballPos.x += m_ballVel.x * dt;
    m_ballPos.y += m_ballVel.y * dt;
    m_ballPos.z += m_ballVel.z * dt;
    if (m_ballTime > 3.2f || m_ballPos.y < GroundY(ctx, m_ballPos.x, m_ballPos.z)) {
      m_ballState = BallState::Hidden;
    }
    break;
  }
  case BallState::Rolling: {
    m_ballTime += dt;
    constexpr float kRollTime = 1.5f;
    const float k = std::clamp(1.0f - m_ballTime / kRollTime, 0.0f, 1.0f);
    // 速さは直線的に落ちる（v0 から 0 へ）。位置は速さを積分する
    const float vScale = k;
    const float v0x = m_ballVel.x, v0z = m_ballVel.z;
    m_ballPos.x += v0x * vScale * dt;
    m_ballPos.z += v0z * vScale * dt;
    m_ballPos.y = GroundY(ctx, m_ballPos.x, m_ballPos.z) + m_ballRadius;
    if (m_ballTime >= kRollTime) {
      m_ballState = BallState::Sinking;
      m_ballTime = 0.0f;
    }
    break;
  }
  case BallState::Sinking: {
    m_ballTime += dt;
    scaleMul = 1.0f - Smooth01(m_ballTime / 0.3f);
    m_ballPos.y = GroundY(ctx, m_ballPos.x, m_ballPos.z) + m_ballRadius * scaleMul;
    if (m_ballTime >= 0.3f) m_ballState = BallState::Hidden;
    break;
  }
  }
  const bool visible = m_ballState != BallState::Hidden;
  mr->isVisible = visible;
  if (visible) {
    tr->position = m_ballPos;
    const float s = m_ballScale * scaleMul;
    tr->scale = {s, s, s};
  }
}

/** @brief ポインターの光線とゴルファーを囲むカプセルの交差を判定する。 */
bool TitleMenuRobot::PickRobot(const Input &in) const {
  if (!in.hasRay) return false;
  const XMVECTOR o = XMLoadFloat3(&in.rayOrigin);
  const XMVECTOR d = XMVector3Normalize(XMLoadFloat3(&in.rayDir));
  const XMVECTOR a = XMLoadFloat3(&m_pos);
  const XMVECTOR b = XMVectorAdd(a, XMVectorSet(0.0f, m_height * 0.85f, 0.0f, 0.0f));
  const XMVECTOR e = XMVectorSubtract(b, a);
  const XMVECTOR w0 = XMVectorSubtract(o, a);
  const float A = XMVectorGetX(XMVector3Dot(d, d));
  const float B = XMVectorGetX(XMVector3Dot(d, e));
  const float C = XMVectorGetX(XMVector3Dot(e, e));
  const float D = XMVectorGetX(XMVector3Dot(d, w0));
  const float E = XMVectorGetX(XMVector3Dot(e, w0));
  const float denom = A * C - B * B;
  float sSeg;
  if (denom > 1.0e-6f) {
    sSeg = (A * E - B * D) / denom;
  } else {
    sSeg = 0.0f;
  }
  sSeg = std::clamp(sSeg, 0.0f, 1.0f);
  float tRay = (B * sSeg - D) / A;
  if (tRay < 0.0f) tRay = 0.0f;
  const XMVECTOR pr = XMVectorAdd(o, XMVectorScale(d, tRay));
  const XMVECTOR ps = XMVectorAdd(a, XMVectorScale(e, sSeg));
  const float dist = XMVectorGetX(XMVector3Length(XMVectorSubtract(pr, ps)));
  return dist < m_height * 0.30f;
}

/** @brief 実行中の動作を first で置き換え、歩行中なら移動先を次の動作に保存する。 */
void TitleMenuRobot::Interrupt(core::GameContext &ctx, const Step &first) {
  if (m_ballState == BallState::Rest) m_ballState = BallState::Hidden;
  if (!m_queue.empty() && m_queue.front().walk) {
    m_queue.insert(m_queue.begin(), first);
  } else {
    m_queue.clear();
    m_queue.push_back(first);
  }
  StartStep(ctx, m_queue.front());
}

void TitleMenuRobot::PlanAct(char act) {
  const float shot = Rand(-0.45f, 0.10f);
  m_shotDir = shot;
  const float facing = shot + kPi * 0.5f; // 打つ方向が体の左に来る向き（導入と同じ横向き）
  auto clip = [&](const char *name, float dur, bool loop = false) {
    Step s;
    s.clip = name;
    s.duration = dur;
    s.loop = loop;
    return s;
  };
  Step turn = clip("Idle", Rand(0.9f, 1.5f), true);
  turn.face = Face::Fixed;
  turn.yaw = facing;

  if (act == 'a') {
    m_queue.push_back(turn);
    Step addr = clip("Address", Rand(1.2f, 1.8f));
    addr.ev = Ev::PlaceFull;
    m_queue.push_back(addr);
    m_queue.push_back(clip("FullSwing_Charge", 1.78f));
    m_queue.push_back(clip("FullSwing_Hold", Rand(0.3f, 0.6f)));
    Step hit = clip("FullSwing_Hit", m_impactFull.time + 1.7f);
    hit.ev = Ev::ImpactFull;
    hit.impactAt = m_impactFull.time;
    m_queue.push_back(hit);
  } else if (act == 'b') {
    m_queue.push_back(turn);
    Step addr = clip("Address", Rand(1.2f, 1.8f));
    addr.ev = Ev::PlacePutt;
    m_queue.push_back(addr);
    m_queue.push_back(clip("Putt_Charge", 0.85f));
    m_queue.push_back(clip("Putt_Hold", Rand(0.3f, 0.6f)));
    Step hit = clip("Putt_Hit", m_impactPutt.time + 1.6f);
    hit.ev = Ev::ImpactPutt;
    hit.impactAt = m_impactPutt.time;
    m_queue.push_back(hit);
  } else {
    m_queue.push_back(turn);
    m_queue.push_back(clip("PracticeSwing", 6.0f));
  }
  if (act == 'a' || act == 'b') {
    Step cheer = clip("Celebrate", 3.0f);
    cheer.face = Face::ToCamera;
    cheer.yawOffset = Rand(-0.35f, 0.35f);
    m_queue.push_back(cheer);
  }
  float restDuration = 0.4f;
  if (!m_debugMode) {
    restDuration = Rand(1.0f, 2.2f);
  }
  Step rest = clip("Idle", restDuration, true);
  rest.ev = Ev::HideBall;
  if (act == 'c') {
    rest.face = Face::ToCamera;
    rest.yawOffset = Rand(-0.5f, 0.5f);
  }
  m_queue.push_back(rest);
}

void TitleMenuRobot::PlanNext(core::GameContext &ctx) {
  auto walkTo = [&](int idx) {
    m_standIndex = idx;
    Step walk;
    walk.walk = true;
    walk.target = m_stands[static_cast<size_t>(idx)];
    m_queue.push_back(walk);
  };
  auto settle = [&](float seconds) {
    Step idle;
    idle.clip = "Idle";
    idle.loop = true;
    idle.duration = seconds;
    idle.face = Face::ToCamera;
    idle.yawOffset = Rand(-0.6f, 0.6f);
    m_queue.push_back(idle);
  };
  if (m_debugMode == 'w') {
    walkTo((m_standIndex + 1) % 3);
    return;
  }
  if (m_debugMode == 'a' || m_debugMode == 'b' || m_debugMode == 'c') {
    PlanAct(m_debugMode);
    return;
  }
  if (m_actsSinceMove >= m_movesAfter) {
    // 別の立ち位置へ歩いて移る
    int idx = m_standIndex;
    while (idx == m_standIndex) idx = static_cast<int>(Rand(0.0f, 2.999f));
    walkTo(idx);
    settle(Rand(1.0f, 1.8f));
    m_actsSinceMove = 0;
    m_movesAfter = 2 + static_cast<int>(Rand(0.0f, 2.999f));
    return;
  }
  char act = m_lastAct;
  while (act == m_lastAct) act = "abc"[static_cast<int>(Rand(0.0f, 2.999f))];
  m_lastAct = act;
  PlanAct(act);
  ++m_actsSinceMove;
  (void)ctx;
}

bool TitleMenuRobot::Update(core::GameContext &ctx, ecs::EntityOwner &owner,
                            ecs::Entity cameraEntity, float dt, const Input &in) {
  if (m_failed) return false;
  const bool wantRobot = in.menuReady || ReadDebugMode() != 0;
  if (!m_initialized) {
    if (!wantRobot) return false;
    if (!Initialize(ctx, owner, cameraEntity)) {
      m_failed = true;
      return false;
    }
    m_initialized = true;
  }
  auto *mr = ctx.world.Get<components::MeshRenderer>(m_entity);
  auto *tr = ctx.world.Get<components::Transform>(m_entity);
  if (!mr || !tr) return false;
  m_globePos = in.globePos;
  m_clock += dt;

  // 登場: 撮影用は立ち位置から、ふだんは右の画面外から歩いて入る
  if (!m_spawned) {
    m_spawned = true;
    if (m_debugMode == 'w') {
      m_pos = m_entry;
      m_standIndex = 0;
    } else if (m_debugMode) {
      m_pos = m_stands[0];
      m_yaw = m_yawTarget = YawToCamera();
    } else {
      m_pos = m_entry;
    }
    mr->isVisible = true;
    if (!m_debugMode || m_debugMode == 'w') {
      Step walk;
      walk.walk = true;
      walk.target = m_stands[0];
      m_standIndex = 0;
      m_queue.push_back(walk);
      Step idle;
      idle.clip = "Idle";
      idle.loop = true;
      if (m_debugMode) {
        idle.duration = 0.0f;
      } else {
        idle.duration = Rand(1.2f, 1.8f);
      }
      idle.face = Face::ToCamera;
      idle.yawOffset = 0.35f;
      if (!m_debugMode) m_queue.push_back(idle);
      m_yaw = m_yawTarget = std::atan2(m_stands[0].x - m_pos.x, m_stands[0].z - m_pos.z);
    } else {
      PlanNext(ctx);
    }
    m_yaw = m_yawTarget;
    StartStep(ctx, m_queue.front());
  }

  // マウスで触れたら喜ぶ。決定の打ち出し中は、地球儀の方を向いて喜び続ける
  bool consumed = false;
  if (in.launching) {
    if (!m_launchHandled) {
      m_launchHandled = true;
      Step cheer;
      cheer.clip = "Celebrate";
      cheer.loop = true;
      cheer.duration = 1.0e9f;
      cheer.face = Face::ToGlobe;
      m_queue.clear();
      Interrupt(ctx, cheer);
    }
  } else if (in.clickAllowed && PickRobot(in)) {
    consumed = true;
    Step cheer;
    cheer.clip = "Celebrate";
    cheer.duration = 2.6f;
    cheer.face = Face::ToCamera;
    Interrupt(ctx, cheer);
  }

  if (!m_queue.empty()) {
    Step &s = m_queue.front();
    m_stepTime += dt;
    bool done = false;
    if (s.walk) {
      const float dx = s.target.x - m_pos.x, dz = s.target.z - m_pos.z;
      const float dist = std::sqrt(dx * dx + dz * dz);
      const float stepLen = kWalkSpeedPerHeight * m_height * dt;
      if (dist <= stepLen) {
        m_pos.x = s.target.x;
        m_pos.z = s.target.z;
        done = true;
      } else {
        m_pos.x += dx / dist * stepLen;
        m_pos.z += dz / dist * stepLen;
        m_yawTarget = std::atan2(dx, dz);
      }
    } else {
      if ((s.ev == Ev::ImpactFull || s.ev == Ev::ImpactPutt) && !m_impactDone &&
          m_stepTime >= s.impactAt) {
        m_impactDone = true;
        if (m_debugMode) LOG_INFO("TitleMenuRobot", "t={:.2f} impact", m_clock);
        LaunchBall(s.ev == Ev::ImpactPutt);
      }
      done = m_stepTime >= s.duration;
    }
    if (done) {
      m_queue.erase(m_queue.begin());
      if (m_queue.empty()) PlanNext(ctx);
      StartStep(ctx, m_queue.front());
    }
  }

  {
    const float diff = WrapPi(m_yawTarget - m_yaw);
    float turn = diff * (1.0f - std::exp(-kYawFollow * dt));
    const float maxTurn = kYawMaxRate * dt;
    turn = std::clamp(turn, -maxTurn, maxTurn);
    m_yaw = WrapPi(m_yaw + turn);
  }

  // クリップを進める（切り替え直後は前のクリップとのクロスフェード）
  auto advance = [](const graphics::AnimationClip *clip, float &time, bool loop, float dtv) {
    if (!clip || clip->duration <= 0.0f) return;
    time += dtv;
    if (loop) {
      time = std::fmod(time, clip->duration);
    } else {
      time = std::min(time, clip->duration);
    }
  };
  advance(m_clip, m_clipTime, m_clipLoop, dt);
  if (m_fade < 1.0f) {
    advance(m_prevClip, m_prevTime, m_prevLoop, dt);
    m_fade = std::min(1.0f, m_fade + dt / kFadeSeconds);
  }
  if (m_fade < 1.0f && m_prevClip) {
    m_model.ComputeBlendedPose(m_prevClip, m_prevTime, m_clip, m_clipTime, Smooth01(m_fade),
                               m_scratch);
  } else {
    m_model.ComputePose(m_clip, m_clipTime, m_scratch);
  }
  if (auto *mesh = ctx.resource.GetMesh(m_mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), m_scratch);
  }

  // 足元の地面に合わせて置く
  m_pos.y = GroundY(ctx, m_pos.x, m_pos.z);
  tr->position = m_pos;
  XMStoreFloat4(&tr->rotation, XMQuaternionRotationRollPitchYaw(0.0f, m_yaw + kPi, 0.0f));

  UpdateBall(ctx, dt);
  return consumed;
}

} // namespace game::scenes::title_cinematic
