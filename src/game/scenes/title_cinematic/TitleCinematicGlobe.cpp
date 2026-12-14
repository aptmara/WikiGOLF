/**
 * @file TitleCinematicGlobe.cpp
 * @brief 記事の位置と回転、記事間を結ぶ線の頂点、Wikipedia球の表示状態を更新する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

namespace {
constexpr float kPhi = 1.618033989f;
constexpr XMFLOAT3 kNetworkPoints[12] = {
    {0, 1, kPhi}, {0, -1, kPhi}, {0, 1, -kPhi}, {0, -1, -kPhi},
    {1, kPhi, 0}, {-1, kPhi, 0}, {1, -kPhi, 0}, {-1, -kPhi, 0},
    {kPhi, 0, 1}, {kPhi, 0, -1}, {-kPhi, 0, 1}, {-kPhi, 0, -1}};
constexpr int kNetworkEdges[30][2] = {
    {0, 1},  {0, 4},  {0, 5},  {0, 8},  {0, 10}, {1, 6},  {1, 7},  {1, 8},
    {1, 10}, {2, 3},  {2, 4},  {2, 5},  {2, 9},  {2, 11}, {3, 6},  {3, 7},
    {3, 9},  {3, 11}, {4, 5},  {4, 8},  {4, 9},  {5, 10}, {5, 11}, {6, 7},
    {6, 8},  {6, 9},  {7, 10}, {7, 11}, {8, 9},  {10, 11}};

XMVECTOR BuildSphereTangentRotation(const XMFLOAT3 &outwardDir) {
  const XMVECTOR zAxis =
      XMVectorNegate(XMVector3Normalize(XMLoadFloat3(&outwardDir)));
  XMVECTOR refUp;
  if ((std::abs(outwardDir.y) > 0.94f)) {
    refUp = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  } else {
    refUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
  }

  const XMVECTOR xAxis = XMVector3Normalize(XMVector3Cross(refUp, zAxis));
  const XMVECTOR yAxis = XMVector3Normalize(XMVector3Cross(zAxis, xAxis));
  XMMATRIX basis = XMMatrixIdentity();
  basis.r[0] = xAxis;
  basis.r[1] = yAxis;
  basis.r[2] = zAxis;
  return XMQuaternionRotationMatrix(basis);
}

} // namespace
void TitleCinematicDirector::UpdateArticleBurst(core::GameContext &ctx,
                                                float t) {
  const auto *burstCamera =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 cameraRotation = CameraRotation(burstCamera);

  size_t burstPage = 0;
  for (size_t page = 1; page < m_pages.size(); ++page) {
    if (t >= m_pages[page].hitTime) {
      burstPage = page;
    }
  }
  const auto &impactPage = m_pages[burstPage];
  const float burstAge = t - impactPage.hitTime;
  const auto hitSample = m_motion.EvaluateShot(impactPage.hitTime);
  XMVECTOR forward = XMLoadFloat3(&hitSample.tangent);
  if (XMVectorGetX(XMVector3LengthSq(forward)) < 1.0e-6f) {
    forward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  }
  forward = XMVector3Normalize(forward);
  XMVECTOR right = XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), forward);
  if (XMVectorGetX(XMVector3LengthSq(right)) < 1.0e-6f) {
    right = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
  }
  right = XMVector3Normalize(right);
  const XMVECTOR up = XMVector3Normalize(XMVector3Cross(forward, right));
  for (size_t i = 0; i < m_articleBurst.size(); ++i) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_articleBurst[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_articleBurst[i]);
    if (!renderer || !transform) {
      continue;
    }
    const float seed = static_cast<float>(i);
    const float delay = 0.12f * std::fmod(seed * 0.618034f, 1.0f);
    const float age = burstAge - delay;
    const float fade =
        Smooth(0.0f, 0.20f, age) * (1.0f - Smooth(1.05f, 1.75f, age));
    renderer->isVisible = fade > 0.01f;
    if (!renderer->isVisible) {
      continue;
    }
    const float angle = seed * 2.399963f;
    const float speed = 4.0f + 3.8f * std::fmod(seed * 0.381966f, 1.0f);
    const float distance = speed * std::max(age, 0.0f);
    const XMVECTOR radial = XMVectorAdd(XMVectorScale(right, std::cos(angle)),
                                        XMVectorScale(up, std::sin(angle)));
    const XMVECTOR offset = XMVectorAdd(
        XMVectorScale(radial, distance),
        XMVectorScale(forward,
                      (1.8f + 2.0f * std::fmod(seed * 0.27f, 1.0f)) * age));
    XMStoreFloat3(&transform->position,
                  XMVectorAdd(XMLoadFloat3(&impactPage.hitWorldPos), offset));
    const XMVECTOR tumble = XMQuaternionRotationRollPitchYaw(
        age * (0.5f + std::fmod(seed, 4.0f)), age * 0.65f,
        angle * 0.35f + age * 0.8f);
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionMultiply(tumble, XMLoadFloat4(&cameraRotation)));
    const float size = (0.48f + 0.35f * std::fmod(seed * 0.71f, 1.0f)) * fade;
    transform->scale = {size, size, size};
  }
}

void TitleCinematicDirector::UpdateArticleShell(core::GameContext &ctx,
                                                float t) {
  constexpr float kShellRadius = 1.735f;
  const float assemblySpin = 0.25f * (t - 13.00f);
  for (size_t i = 0; i < m_extraArticles.size(); ++i) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_extraArticles[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_extraArticles[i]);
    if (!renderer || !transform) {
      continue;
    }
    const auto &slot = m_extraSlots[i];
    const float start = 10.86f + slot.snapOrder * 0.70f + slot.randA * 0.30f;
    const float snapEnd = 12.04f + slot.snapOrder * 1.03f + slot.randB * 0.12f;
    const float appear = Smooth(start, start + 0.44f, t);
    const float crystalStart = 13.22f + slot.snapOrder * 0.42f;
    const float crystalReveal =
        1.0f - Smooth(crystalStart, crystalStart + 0.26f, t);
    renderer->isVisible = (appear > 0.01f && crystalReveal > 0.01f);
    if (!renderer->isVisible) {
      continue;
    }

    const float rawFly =
        std::clamp((t - start) / std::max(snapEnd - start, 0.25f), 0.0f, 1.0f);
    const float fly = rawFly * rawFly * (3.0f - 2.0f * rawFly);
    const float snapMorph = Smooth(snapEnd - 0.52f, snapEnd, t);

    const float settleAge = t - snapEnd;
    float radialBounce;
    if (settleAge > 0.0f && settleAge < 0.30f) {
      radialBounce =
          std::sin(settleAge * 26.0f) * std::exp(-settleAge * 12.0f) * 0.055f;
    } else {
      radialBounce = 0.0f;
    }

    float spiralDir;
    if (i % 2 == 0) {
      spiralDir = 1.0f;
    } else {
      spiralDir = -1.0f;
    }
    const float curTheta =
        (slot.theta - assemblySpin) +
        (1.0f - fly) * (1.55f + slot.randA * 1.10f) * spiralDir;
    const float curPhi =
        std::clamp(slot.phi * (0.45f + 0.55f * fly) +
                       (1.0f - fly) * (slot.randB - 0.5f) * 0.80f,
                   -1.48f, 1.48f);
    const float curR =
        kShellRadius +
        (4.0f + slot.randA * 3.6f) * std::pow(1.0f - fly, 1.55f) + radialBounce;
    const XMFLOAT3 dir{std::cos(curPhi) * std::sin(curTheta), std::sin(curPhi),
                       -std::cos(curPhi) * std::cos(curTheta)};
    XMFLOAT3 pos{dir.x * curR, 2.70f + dir.y * curR, dir.z * curR};
    const float depthFlow = (1.0f - fly) * (1.0f - fly);
    pos.z += (4.0f + 7.0f * slot.randA) * depthFlow;
    pos.x += (slot.randB - 0.5f) * 2.4f * depthFlow;
    pos.y += std::sin(slot.theta * 2.0f + t * 1.8f) * 0.35f * depthFlow;
    if (fly < 0.85f && pos.z < -3.8f) {
      const float push = (-3.8f - pos.z) * (1.0f - fly);
      pos.z = -3.8f + push * 0.25f;
      const float shift = 1.2f + push * 0.65f;
      if (pos.x >= 0.0f) {
        pos.x += shift;
      } else {
        pos.x -= shift;
      }
    }
    transform->position = pos;

    const XMVECTOR tangentQ = BuildSphereTangentRotation(dir);
    const XMVECTOR tumbleQ = XMQuaternionRotationRollPitchYaw(
        (1.0f - fly) * 0.40f, 0.0f, (1.0f - fly) * (slot.randB - 0.5f) * 0.85f);
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionMultiply(tumbleQ, tangentQ));

    const float s =
        appear * (1.08f - 0.08f * fly) * (0.94f + 0.12f * slot.randB);
    transform->scale = {s, s, s};

    const float lockFlash =
        0.42f * std::exp(-std::pow((t - snapEnd) / 0.14f, 2.0f));
    renderer->color = {1.0f, 1.0f, 1.0f, 1.0f};
    renderer->customFlags = {2.0f, snapMorph, 0.0f, 0.0f};
    renderer->articleOverlayUv = {lockFlash, crystalReveal,
                                  static_cast<float>(i) * 0.173f, snapMorph};
  }
}

void TitleCinematicDirector::UpdateGlobeNodesAndEdges(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  auto *globeEdgesRenderer =
      ctx.world.Get<components::MeshRenderer>(m_globeEdges.entity);
  if (!globeEdgesRenderer) {
    return;
  }
  const float fade =
      Smooth(11.40f, 11.95f, t) * (1.0f - Smooth(13.65f, 14.35f, t));
  globeEdgesRenderer->isVisible = fade > 0.001f;
  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 cameraRotation = CameraRotation(cameraTransform);
  const float gather = Smooth(12.05f, 13.30f, t);
  const float release = Smooth(13.30f, 14.60f, t);
  const float radius = 4.10f - 2.30f * gather + 2.60f * release;
  const XMMATRIX rotation =
      XMMatrixRotationY((t - 11.40f) * 0.65f) * XMMatrixRotationX(0.35f);
  std::array<XMFLOAT3, 12> points{};
  for (size_t i = 0; i < points.size(); ++i) {
    XMVECTOR p = XMVector3Normalize(XMLoadFloat3(&kNetworkPoints[i]));
    p = XMVector3TransformNormal(XMVectorScale(p, radius), rotation);
    XMStoreFloat3(&points[i],
                  XMVectorAdd(p, XMVectorSet(0.0f, 2.70f, 0.0f, 0.0f)));
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_globeNodes[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_globeNodes[i]);
    if (!renderer || !transform) {
      continue;
    }
    const float appear = Smooth(11.45f + 0.035f * static_cast<float>(i),
                                11.80f + 0.035f * static_cast<float>(i), t);
    renderer->isVisible = fade * appear > 0.01f;
    renderer->color = {0.75f, 1.15f, 1.55f, fade * appear * 0.90f};
    transform->position = points[i];
    transform->rotation = cameraRotation;
    const float size = 0.13f + 0.10f * gather;
    transform->scale = {size, size, size};
  }
  if (!globeEdgesRenderer->isVisible) {
    return;
  }
  const XMVECTOR camera = XMLoadFloat3(&cameraEye);
  for (size_t i = 0; i < 30; ++i) {
    const float delay = 11.55f + 0.025f * static_cast<float>(i);
    const float grow = Smooth(delay, delay + 0.40f, t);
    const XMVECTOR a = XMLoadFloat3(&points[kNetworkEdges[i][0]]);
    const XMVECTOR b =
        XMVectorLerp(a, XMLoadFloat3(&points[kNetworkEdges[i][1]]), grow);
    XMVECTOR side =
        XMVector3Cross(XMVectorSubtract(b, a), XMVectorSubtract(camera, a));
    if (XMVectorGetX(XMVector3LengthSq(side)) < 1.0e-6f) {
      side = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    } else {
      side = XMVector3Normalize(side);
    }
    side = XMVectorScale(side, 0.026f + 0.012f * gather);
    const XMVECTOR positions[4] = {
        XMVectorSubtract(a, side), XMVectorAdd(a, side),
        XMVectorSubtract(b, side), XMVectorAdd(b, side)};
    for (size_t j = 0; j < 4; ++j) {
      auto &vertex = m_globeEdges.vertices[i * 4 + j];
      XMStoreFloat3(&vertex.position, positions[j]);
      vertex.color = {0.48f + 0.62f * gather, 0.95f + 0.20f * gather,
                      1.45f - 0.35f * gather, fade * grow * 0.62f};
    }
  }
  if (auto *mesh = ctx.resource.GetMesh(m_globeEdges.mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), m_globeEdges.vertices);
  }
}

void TitleCinematicDirector::UpdateGlobeReveal(core::GameContext &ctx,
                                               float t) {
  const float globeReveal =
      Smooth(kGlobeAppearTime - 0.10f, kGlobeAppearTime + 0.70f, t);
  const float teeRise = Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.72f, t);
  const float birthGlow =
      0.75f * Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.38f, t) *
      (1.0f - Smooth(kGlobeAppearTime + 1.05f, kGlobeAppearTime + 2.35f, t));
  const float sweepProgress =
      Smooth(kGlobeAppearTime, kGlobeAppearTime + 1.35f, t);
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    const float s = 3.42f * (0.94f + 0.06f * globeReveal +
                             0.035f * std::sin(globeReveal * kPi));
    globe->scale = {s, s, s};
    XMStoreFloat4(&globe->rotation,
                  XMQuaternionRotationRollPitchYaw(XMConvertToRadians(15.0f),
                                                   m_sceneClock * 0.25f, 0.0f));
  }
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    renderer->isVisible = globeReveal > 0.001f;
    renderer->articleOverlayUv = {birthGlow, sweepProgress, 0.0f, 0.0f};
  }
  if (auto *tee = ctx.world.Get<components::Transform>(m_refs.teeLoEntity)) {
    tee->position = {0.0f, -0.75f + 1.25f * teeRise, 0.0f};
  }
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    renderer->isVisible = teeRise > 0.01f;
  }
}

} // namespace game::scenes::title_cinematic
