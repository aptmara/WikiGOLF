/**
 * @file TitleCinematicMotion.cpp
 * @brief カメラの視線と打球の水切り・周回軌道を時刻から計算する。
 */
#include "TitleCinematicMotion.h"
#include "TitleCinematicCommon.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

namespace {
float PathCenterX(float z, float teeX, float teeZ) {
  return teeX + 2.4f * std::sin((z - teeZ) * 0.14f);
}

} // namespace
void TitleCinematicMotion::Build(core::GameContext &ctx,
                                 const TitleTerrainLayout &terrain) {
  m_waterLevel = terrain.pondWaterLevelY;
  const float teeX = terrain.teePositionXZ.x;
  const float teeZ = terrain.teePositionXZ.y;
  const float teeGroundY = SampleGroundY(ctx, teeX, teeZ);
  const XMFLOAT3 ballTeePos{teeX, teeGroundY + 0.24f, teeZ};
  const XMFLOAT3 skip1Pos{0.65f, terrain.pondWaterLevelY + 0.12f, -27.7f};
  const XMFLOAT3 skip2Pos{1.68f, terrain.pondWaterLevelY + 0.12f, -24.5f};
  const XMFLOAT3 globeCenter{0.0f, 2.70f, 0.0f};
  m_ballSpline.Clear();
  m_ballSpline.AddKey(kShotImpactTime, ballTeePos);
  m_ballSpline.AddKey(4.32f, {teeX + 0.14f, teeGroundY + 0.58f, teeZ + 0.65f});
  m_ballSpline.AddKey(5.05f, {-1.35f, 2.25f, -35.4f});
  m_ballSpline.AddKey(5.80f, kFirstLink);
  m_ballSpline.AddKey(6.36f, {0.15f, 1.48f, -29.2f});
  m_ballSpline.AddKey(kWaterSkip1Time, skip1Pos);
  m_ballSpline.AddKey(7.14f, {1.18f, terrain.pondWaterLevelY + 0.52f, -26.1f});
  m_ballSpline.AddKey(kWaterSkip2Time, skip2Pos);
  m_ballSpline.AddKey(8.05f, {2.25f, 2.05f, -22.2f});
  m_ballSpline.AddKey(8.65f, kSecondLink);
  m_ballSpline.AddKey(9.60f, {1.5f, 4.95f, -15.0f});
  m_ballSpline.AddKey(10.60f, kLastLink);
  m_ballSpline.AddKey(11.15f, {-3.20f, 4.80f, -3.60f});
  m_ballSpline.AddKey(11.70f, {-3.50f, 5.30f, 1.50f});
  m_ballSpline.AddKey(12.22f, {0.00f, 4.35f, 3.90f});
  m_ballSpline.AddKey(12.74f, {2.85f, 3.20f, 1.00f});
  m_ballSpline.AddKey(13.25f, globeCenter);

  const float pondY = terrain.pondWaterLevelY;
  m_camPosSpline.Clear();
  m_camLookSpline.Clear();
  const auto addGlideBeat = [&](float time, float z, float eyeLift,
                                float lookAheadZ, float lookLift) {
    const float x = PathCenterX(z, teeX, teeZ);
    const float y = SampleGroundY(ctx, x, z) + eyeLift;
    m_camPosSpline.AddKey(time, {x, y, z});
    const float lz = z + lookAheadZ;
    const float lx = PathCenterX(lz, teeX, teeZ) +
                     5.0f * (1.0f - Smooth(-4.85f, -2.70f, time));
    const float ly = SampleGroundY(ctx, lx, lz) + lookLift;
    m_camLookSpline.AddKey(time, {lx, ly, lz});
  };
  addGlideBeat(-kLeadIn, -74.0f, 20.5f, 28.0f, 9.20f);
  addGlideBeat(-4.35f, -73.1f, 19.4f, 27.0f, 8.00f);
  addGlideBeat(-3.55f, -71.3f, 12.9f, 23.0f, 4.40f);
  addGlideBeat(-2.75f, -68.7f, 4.10f, 17.0f, 1.00f);
  addGlideBeat(-2.05f, -66.1f, 0.55f, 14.0f, 0.35f);
  addGlideBeat(-0.85f, -60.9f, 0.18f, 11.0f, 0.54f);
  addGlideBeat(0.30f, -55.1f, 0.14f, 11.5f, 0.48f);
  addGlideBeat(1.45f, -49.2f, 0.15f, 11.0f, 0.54f);

  const float x27 = teeX - 0.65f;
  m_camPosSpline.AddKey(2.65f,
                        {x27, SampleGroundY(ctx, x27, -43.4f) + 0.38f, -43.4f});
  m_camLookSpline.AddKey(2.65f,
                         {teeX + 0.10f, teeGroundY + 0.72f, teeZ + 1.2f});

  const float shotYaw = std::atan2(kFirstLink.x - teeX, kFirstLink.z - teeZ);
  XMFLOAT3 golferOffset{};
  XMStoreFloat3(&golferOffset,
                XMVector3Transform(XMVectorSet(-0.9f, 0.0f, -0.4f, 0.0f),
                                   XMMatrixRotationY(shotYaw)));
  const float golferX = teeX + golferOffset.x;
  const float golferZ = teeZ + golferOffset.z;
  const float golferY = SampleGroundY(ctx, golferX, golferZ);
  m_camPosSpline.AddKey(3.55f,
                        {teeX + 0.36f, teeGroundY + 0.40f, teeZ - 2.45f});
  m_camLookSpline.AddKey(3.55f, {golferX + 0.30f, golferY + 0.88f, golferZ});
  m_camPosSpline.AddKey(4.15f,
                        {teeX + 0.34f, teeGroundY + 0.37f, teeZ - 2.30f});
  m_camLookSpline.AddKey(4.15f, {golferX + 0.30f, golferY + 0.88f, golferZ});
  m_camPosSpline.AddKey(4.55f,
                        {teeX + 0.25f, teeGroundY + 0.85f, teeZ - 1.65f});
  m_camLookSpline.AddKey(4.55f,
                         {teeX + 0.05f, teeGroundY + 1.12f, teeZ + 1.30f});
  m_camPosSpline.AddKey(5.10f,
                        {teeX - 0.04f, teeGroundY + 1.70f, teeZ - 0.20f});
  m_camLookSpline.AddKey(5.10f, {-1.35f, 2.60f, -35.40f});

  m_camPosSpline.AddKey(5.65f, {-1.95f, 2.70f, -36.78f});
  m_camLookSpline.AddKey(5.65f, {-0.40f, 4.18f, -30.60f});

  m_camPosSpline.AddKey(6.10f, {-1.10f, 3.10f, -33.40f});
  m_camLookSpline.AddKey(6.10f, {-0.12f, 2.70f, -29.30f});
  m_camPosSpline.AddKey(6.53f, {-0.37f, 2.64f, -30.61f});
  m_camLookSpline.AddKey(6.53f, {0.89f, pondY + 0.55f, -27.18f});
  m_camPosSpline.AddKey(6.86f, {0.02f, pondY + 2.12f, -29.22f});
  m_camLookSpline.AddKey(6.86f, {1.11f, pondY + 0.25f, -26.52f});
  m_camPosSpline.AddKey(7.48f, {0.65f, pondY + 1.42f, -27.72f});
  m_camLookSpline.AddKey(7.48f, {1.96f, pondY + 1.08f, -23.45f});

  m_camPosSpline.AddKey(8.18f, {1.35f, 1.95f, -25.26f});
  m_camLookSpline.AddKey(8.18f, {2.60f, 4.28f, -19.80f});
  m_camPosSpline.AddKey(8.65f, {1.92f, 2.80f, -23.67f});
  m_camLookSpline.AddKey(8.65f, {2.60f, 4.38f, -19.80f});
  m_camPosSpline.AddKey(9.36f, {2.57f, 3.50f, -19.73f});
  m_camLookSpline.AddKey(9.36f, {1.50f, 5.33f, -14.80f});

  m_camPosSpline.AddKey(10.15f, {1.47f, 4.60f, -15.85f});
  m_camLookSpline.AddKey(10.15f, {0.20f, 5.88f, -10.20f});
  m_camPosSpline.AddKey(10.60f, {0.77f, 4.72f, -13.82f});
  m_camLookSpline.AddKey(10.60f, {-0.25f, 4.52f, -9.20f});
  m_camPosSpline.AddKey(11.15f, {0.20f, 4.55f, -10.12f});
  m_camLookSpline.AddKey(11.15f, {-1.10f, 3.72f, 0.0f});

  m_camPosSpline.AddKey(11.60f, {-0.04f, 4.39f, -9.24f});
  m_camLookSpline.AddKey(11.60f, {-0.22f, 3.35f, 0.0f});
  m_camPosSpline.AddKey(12.35f, {-0.16f, 4.28f, -9.35f});
  m_camLookSpline.AddKey(12.35f, {0.0f, 3.02f, 0.0f});
  m_camPosSpline.AddKey(13.30f, {-0.14f, 4.12f, -9.80f});
  m_camLookSpline.AddKey(13.30f, {0.0f, 2.70f, 0.0f});
  m_camPosSpline.AddKey(13.76f, {-0.12f, 4.08f, -9.95f});
  m_camLookSpline.AddKey(13.76f, {0.0f, 2.70f, 0.0f});

  m_camPosSpline.AddKey(14.45f, {-0.08f, 4.05f, -10.03f});
  m_camLookSpline.AddKey(14.45f, {0.0f, 2.70f, 0.0f});

  m_camPosSpline.AddKey(15.10f, {0.0f, 4.05f, -10.20f});
  m_camLookSpline.AddKey(15.10f, {0.0f, 2.65f, 0.0f});

  m_camPosSpline.AddKey(17.40f, {0.0f, 4.20f, -12.0f});
  m_camLookSpline.AddKey(17.40f, {0.0f, 2.50f, 0.0f});

  m_camPosSpline.AddKey(kTimelineEnd, kMenuCamPos);
  m_camLookSpline.AddKey(kTimelineEnd, {0.0f, kMenuCamLook.y, kMenuCamLook.z});
}

TitleCinematicMotion::CameraPose
TitleCinematicMotion::SampleCamera(core::GameContext &ctx, float time,
                                   const XMFLOAT3 &teeBall) const {
  XMFLOAT3 eye, direction, light;
  eye = m_camPosSpline.EvaluateCamera(time).position;
  if (time < 2.65f) {
    const float u = std::clamp((time + kLeadIn) / 3.65f, 0.0f, 1.0f);
    const float descent = u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
    const float clearance = 0.19f + 20.31f * (1.0f - descent);
    const float groundY = SampleGroundY(ctx, eye.x, eye.z) + clearance;
    const float pathWeight = Smooth(1.15f, 2.65f, time);
#ifdef WIKIGOLF_DEBUG_TOOLS
    float groundClearanceOffset = 0.0f;
    if (m_originalEyePath.Size() > 0) {
      groundClearanceOffset = eye.y - m_originalEyePath.EvaluateCamera(time).position.y;
    }
#endif
    eye.y = groundY + (eye.y - groundY) * pathWeight;
#ifdef WIKIGOLF_DEBUG_TOOLS
    eye.y += groundClearanceOffset * (1.0f - pathWeight);
#endif
  }

  auto look = m_camLookSpline.EvaluateCamera(time).position;
  look.x += kMenuCamLook.x * Smooth(kMenuTurnStart, kTimelineEnd, time);
  const XMVECTOR origin = XMLoadFloat3(&eye);
  XMVECTOR aim = XMLoadFloat3(&look);
  const float skim =
      Smooth(-3.35f, -1.45f, time) * (1.0f - Smooth(1.05f, 2.65f, time));
  const XMVECTOR ahead = XMVectorAdd(
      origin,
      XMVectorScale(XMVector3Normalize(XMVectorSubtract(aim, origin)), 5.5f));
  const XMVECTOR guide = XMVectorLerp(
      XMVectorAdd(ahead,
                  XMVectorSet(0.36f * std::sin(time * 1.55f) * skim,
                              (0.28f + 0.12f * std::cos(time * 2.25f)) * skim,
                              0.0f, 0.0f)),
      XMLoadFloat3(&teeBall), Smooth(1.10f, 2.80f, time));
  XMStoreFloat3(&light, guide);
  const float follow = (0.32f + 0.68f * Smooth(1.05f, 2.25f, time)) *
                       (1.0f - Smooth(2.15f, 3.45f, time));
  aim = XMVectorLerp(aim, guide, follow);
  XMStoreFloat3(&direction, XMVector3Normalize(XMVectorSubtract(aim, origin)));
  return {eye, direction, light};
}

TitleCinematicMotion::CameraPose
TitleCinematicMotion::EvaluateCamera(core::GameContext &ctx, float t) const {
  const XMFLOAT3 teeBall =
      m_ballSpline.EvaluateSmooth(kShotImpactTime).position;
  constexpr float weights[] = {924, 792, 495, 220, 66, 12, 1};
  XMVECTOR eye = XMVectorZero();
  XMVECTOR forward = XMVectorZero();
  XMVECTOR light = XMVectorZero();
  for (int i = -6; i <= 6; ++i) {
    const auto [position, direction, guide] = SampleCamera(
        ctx, std::clamp(t + 0.16f * i, -kLeadIn, kTimelineEnd), teeBall);
    const float weight = weights[std::abs(i)] / 4096.0f;
    eye = XMVectorAdd(eye, XMVectorScale(XMLoadFloat3(&position), weight));
    forward =
        XMVectorAdd(forward, XMVectorScale(XMLoadFloat3(&direction), weight));
    light = XMVectorAdd(light, XMVectorScale(XMLoadFloat3(&guide), weight));
  }
  const float settle = Smooth(17.4f, kTimelineEnd, t);
  if (settle > 0.0f) {
    const auto end = SampleCamera(ctx, kTimelineEnd, teeBall);
    eye = XMVectorLerp(eye, XMLoadFloat3(&end.eye), settle);
    forward = XMVectorLerp(forward, XMLoadFloat3(&end.forward), settle);
  }
  CameraPose result;
  XMStoreFloat3(&result.eye, eye);
  XMStoreFloat3(&result.forward, forward);
  XMStoreFloat3(&result.guide, light);
  return result;
}

SplineSample TitleCinematicMotion::EvaluateShot(float time) const {
  auto result = BaseShot(time);
  if (time >= 6.36f && time < 8.05f) {
    ApplyWaterSkip(time, result);
  }
  if (time >= kOrbitStart && time <= kOrbitEnd) {
    ApplyOrbit(time, result);
  }
  return result;
}

void TitleCinematicMotion::ApplyWaterSkip(float time,
                                          SplineSample &result) const {
  const float water = m_waterLevel + 0.12f;
  const float arcHeight = 0.40f;
  const float bounceSpeed =
      4.0f * arcHeight / (kWaterSkip2Time - kWaterSkip1Time);
  const auto interpolateHeight = [&](float start, float end, float y0, float y1,
                                     float v0, float v1) {
    const float duration = end - start;
    const float u = std::clamp((time - start) / duration, 0.0f, 1.0f);
    const float u2 = u * u, u3 = u2 * u;
    result.position.y = (2 * u3 - 3 * u2 + 1) * y0 +
                        (u3 - 2 * u2 + u) * duration * v0 +
                        (-2 * u3 + 3 * u2) * y1 + (u3 - u2) * duration * v1;
    result.tangent.y =
        ((6 * u2 - 6 * u) * y0 + (3 * u2 - 4 * u + 1) * duration * v0 +
         (-6 * u2 + 6 * u) * y1 + (3 * u2 - 2 * u) * duration * v1) /
        duration;
  };
  if (time < kWaterSkip1Time) {
    const auto start = m_ballSpline.EvaluateSmooth(6.36f);
    interpolateHeight(6.36f, kWaterSkip1Time, start.position.y, water,
                      start.tangent.y, -bounceSpeed);
  } else if (time < kWaterSkip2Time) {
    const float duration = kWaterSkip2Time - kWaterSkip1Time;
    const float u = (time - kWaterSkip1Time) / duration;
    result.position.y = water + 4.0f * arcHeight * u * (1.0f - u);
    result.tangent.y = bounceSpeed * (1.0f - 2.0f * u);
  } else {
    const auto end = m_ballSpline.EvaluateSmooth(8.05f);
    interpolateHeight(kWaterSkip2Time, 8.05f, water, end.position.y,
                      bounceSpeed, end.tangent.y);
  }
}

void TitleCinematicMotion::ApplyOrbit(float time, SplineSample &result) const {
  const auto start = m_ballSpline.EvaluateSmooth(kOrbitStart);
  const auto &p = start.position;
  const auto &v = start.tangent;
  const float r = std::hypot(p.x, p.z);
  const float radialSpeed = (p.x * v.x + p.z * v.z) / r;
  const float angularSpeed = (p.z * v.x - p.x * v.z) / (r * r);
  const float heading = std::atan2(p.x, p.z);
  const auto orbitPosition = [&](float sampleTime) {
    if (sampleTime <= kOrbitStart) {
      return m_ballSpline.EvaluateSmooth(sampleTime).position;
    }
    constexpr float duration = 2.10f;
    const float age = std::min(sampleTime - kOrbitStart, duration);
    const float u = age / duration;
    const float spin = u * u * (1.50f - 0.50f * u);
    const float angle = heading + angularSpeed * age +
                        (6.0f * kPi - angularSpeed * duration) * spin;
    const float entry = age * std::exp(-age * 5.0f);
    const float close = 1.0f - Smooth(0.72f, 1.0f, u);
    const float radius =
        (r + radialSpeed * entry - 1.80f * Smooth(0.0f, 0.86f, u)) * close;
    const float lift =
        0.27f * std::sin(angle - heading) * Smooth(0.0f, 0.32f, u);
    return XMFLOAT3{std::sin(angle) * radius,
                    p.y + (2.70f - p.y) * Smooth(0.0f, 1.0f, u) +
                        (v.y * entry + lift) * close,
                    std::cos(angle) * radius};
  };
  result.position = orbitPosition(time);
  constexpr float step = 0.005f;
  const XMFLOAT3 before = orbitPosition(time - step);
  const XMFLOAT3 after = orbitPosition(time + step);
  result.tangent = {(after.x - before.x) / (2.0f * step),
                    (after.y - before.y) / (2.0f * step),
                    (after.z - before.z) / (2.0f * step)};
}

} // namespace game::scenes::title_cinematic
