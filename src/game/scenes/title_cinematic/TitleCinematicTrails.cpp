/**
 * @file TitleCinematicTrails.cpp
 * @brief 打球と先導光の軌跡、リンクの円環、衝撃波の頂点を更新する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

TitleCinematicDirector::RibbonStrip
TitleCinematicDirector::CreateRibbonStrip(core::GameContext &ctx,
                                          size_t segmentCount,
                                          resources::ShaderHandle shader) {
  RibbonStrip ribbon;
  ribbon.segmentCount = segmentCount;
  const size_t vertCount = (segmentCount + 1) * 2;
  ribbon.vertices.resize(vertCount);
  for (size_t i = 0; i <= segmentCount; ++i) {
    const float v = static_cast<float>(i) / static_cast<float>(segmentCount);
    float spread = 0;
    if (i == 0) {
      spread = -45.0f;
    } else if (i == segmentCount) {
      spread = 45.0f;
    }
    ribbon.vertices[i * 2 + 0].position = {spread, spread * 0.4f, spread};
    ribbon.vertices[i * 2 + 1].position = {spread, spread * 0.4f, spread};
    ribbon.vertices[i * 2 + 0].texCoord = {0.0f, v};
    ribbon.vertices[i * 2 + 1].texCoord = {1.0f, v};
    ribbon.vertices[i * 2 + 0].normal = {0.0f, 1.0f, 0.0f};
    ribbon.vertices[i * 2 + 1].normal = {0.0f, 1.0f, 0.0f};
  }
  std::vector<uint32_t> indices;
  indices.reserve(segmentCount * 6);
  for (size_t i = 0; i < segmentCount; ++i) {
    const uint32_t a = static_cast<uint32_t>(i * 2);
    const uint32_t b = a + 1u;
    const uint32_t c = a + 2u;
    const uint32_t d = a + 3u;
    indices.push_back(a);
    indices.push_back(c);
    indices.push_back(b);
    indices.push_back(b);
    indices.push_back(c);
    indices.push_back(d);
  }
  ribbon.mesh = ctx.resource.CreateDynamicSkinnedMesh(ribbon.vertices, indices);
  m_dynamicMeshes.push_back(ribbon.mesh);
  ribbon.entity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(ribbon.entity);
  auto &renderer = ctx.world.Add<components::MeshRenderer>(ribbon.entity);
  renderer.mesh = ribbon.mesh;
  renderer.shader = shader;
  renderer.isTransparent = true;
  renderer.blendMode = components::BlendMode::Add;
  renderer.twoSided = true;
  renderer.boundsScale = 60.0f;
  renderer.keepsVisibleAtDistance = true;
  renderer.isVisible = false;
  return ribbon;
}

void TitleCinematicDirector::UpdateRibbonGeometry(
    core::GameContext &ctx, RibbonStrip &ribbon,
    const std::vector<DirectX::XMFLOAT3> &points,
    const DirectX::XMFLOAT3 &cameraEye, float headWidth, float tailWidth,
    const DirectX::XMFLOAT4 &headColor, const DirectX::XMFLOAT4 &tailColor) {
  if (points.size() < 2) {
    return;
  }
  const size_t n = points.size();
  const XMVECTOR cam = XMLoadFloat3(&cameraEye);
  for (size_t i = 0; i < n; ++i) {
    const float u = static_cast<float>(i) / static_cast<float>(n - 1);
    const XMFLOAT3 &p = points[i];
    const XMFLOAT3 &pPrev = points[std::max<size_t>(1, i) - 1];
    const XMFLOAT3 &pNext = points[std::min(i + 1, n - 1)];

    XMVECTOR tang =
        XMVectorSubtract(XMLoadFloat3(&pNext), XMLoadFloat3(&pPrev));
    if (XMVectorGetX(XMVector3LengthSq(tang)) < 1.0e-8f) {
      tang = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    } else {
      tang = XMVector3Normalize(tang);
    }
    XMVECTOR toCam = XMVectorSubtract(cam, XMLoadFloat3(&p));
    if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1.0e-6f) {
      toCam = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    } else {
      toCam = XMVector3Normalize(toCam);
    }
    XMVECTOR side = XMVector3Cross(tang, toCam);
    if (XMVectorGetX(XMVector3LengthSq(side)) < 1.0e-6f) {
      side = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    } else {
      side = XMVector3Normalize(side);
    }

    const float halfW = 0.5f * (headWidth + (tailWidth - headWidth) * u);
    const XMVECTOR pv = XMLoadFloat3(&p);
    XMFLOAT4 col{headColor.x + (tailColor.x - headColor.x) * u,
                 headColor.y + (tailColor.y - headColor.y) * u,
                 headColor.z + (tailColor.z - headColor.z) * u,
                 headColor.w + (tailColor.w - headColor.w) * u};

    XMStoreFloat3(&ribbon.vertices[i * 2 + 0].position,
                  XMVectorSubtract(pv, XMVectorScale(side, halfW)));
    XMStoreFloat3(&ribbon.vertices[i * 2 + 1].position,
                  XMVectorAdd(pv, XMVectorScale(side, halfW)));
    ribbon.vertices[i * 2 + 0].color = col;
    ribbon.vertices[i * 2 + 1].color = col;
  }
  if (auto *mesh = ctx.resource.GetMesh(ribbon.mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), ribbon.vertices);
  }
}

void TitleCinematicDirector::UpdateTrails(core::GameContext &ctx, float t,
                                          const DirectX::XMFLOAT3 &cameraEye) {
  UpdateGuideTrail(ctx, t, cameraEye);
  UpdateShotTrail(ctx, t, cameraEye);
  UpdateOrbitWake(ctx, t, cameraEye);
  UpdateLinkArches(ctx, t, cameraEye);
  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 cameraRotation = CameraRotation(cameraTransform);

  const XMMATRIX cameraBasis =
      XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));

  UpdateLinkRings(ctx, t, cameraEye, cameraBasis);
  UpdatePortalRings(ctx, t, cameraEye);
  UpdateSpeedLines(ctx, t, cameraEye, cameraBasis);
  UpdateWindRibbons(ctx, t, cameraEye, cameraBasis);
  UpdateOrbitalRings(ctx, t, cameraEye);
  UpdateShotShock(ctx, t, cameraEye);
  UpdateGlobeShock(ctx, t, cameraEye);
  UpdateSunShafts(ctx, t, cameraEye, false);
}

void TitleCinematicDirector::UpdateGuideTrail(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  if (t >= -4.80f && t <= 2.80f &&
      (m_approachLightSamples.empty() ||
       t > m_approachLightSamples.back().first)) {
    m_approachLightSamples.emplace_back(t, m_approachLightPos);
  }
  const float oldestLightSample =
      t - (0.20f + 0.48f * Smooth(-2.65f, -1.15f, t));
  m_approachLightSamples.erase(
      std::remove_if(m_approachLightSamples.begin(),
                     m_approachLightSamples.end(),
                     [oldestLightSample](const auto &sample) {
                       return sample.first < oldestLightSample;
                     }),
      m_approachLightSamples.end());
  if (auto *renderer = ctx.world.Get<components::MeshRenderer>(
          m_approachLightTrail.entity)) {
    const float alpha =
        Smooth(-4.80f, -4.05f, t) * (1.0f - Smooth(2.15f, 2.80f, t));
    renderer->isVisible = alpha > 0.01f && m_approachLightSamples.size() >= 2;
    if (renderer->isVisible) {
      std::vector<XMFLOAT3> points;
      points.reserve(m_approachLightTrail.segmentCount + 1);
      const size_t last = m_approachLightSamples.size() - 1;
      for (size_t i = 0; i <= m_approachLightTrail.segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_approachLightTrail.segmentCount);
        const float index = (1.0f - u) * static_cast<float>(last);
        const size_t a = std::min(static_cast<size_t>(index), last);
        const size_t b = std::min(a + 1, last);
        const float mix = index - static_cast<float>(a);
        const auto &p = m_approachLightSamples[a].second;
        const auto &q = m_approachLightSamples[b].second;
        points.push_back({p.x + (q.x - p.x) * mix, p.y + (q.y - p.y) * mix,
                          p.z + (q.z - p.z) * mix});
      }
      UpdateRibbonGeometry(ctx, m_approachLightTrail, points, cameraEye, 0.12f,
                           0.01f, {1.55f, 1.25f, 0.66f, alpha * 0.90f},
                           {0.72f, 1.00f, 1.28f, 0.0f});
    }
  }
}

void TitleCinematicDirector::UpdateShotTrail(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_ballRibbon.entity)) {
    const float ribbonAlpha =
        Smooth(kShotImpactTime, kShotImpactTime + 0.15f, t) *
        (1.0f - Smooth(13.10f, 13.65f, t));
    renderer->isVisible = ribbonAlpha > 0.01f;
    if (renderer->isVisible) {
      std::vector<XMFLOAT3> points;
      points.reserve(m_ballRibbon.segmentCount + 1);
      const float span = 0.70f - 0.32f * Smooth(11.40f, 13.05f, t);
      for (size_t i = 0; i <= m_ballRibbon.segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_ballRibbon.segmentCount);
        const float sampleT = std::clamp(t - span * u, kShotImpactTime, 13.25f);
        points.push_back(m_motion.EvaluateShot(sampleT).position);
      }
      const float orbitSpeed = Smooth(11.40f, 13.10f, t);
      UpdateRibbonGeometry(ctx, m_ballRibbon, points, cameraEye,
                           0.14f + 0.075f * orbitSpeed, 0.02f,
                           {1.45f, 1.25f, 0.65f, ribbonAlpha * 0.92f},
                           {0.35f, 0.78f, 1.35f, 0.0f});
    }
  }
}

void TitleCinematicDirector::UpdateOrbitWake(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  const float wakeEnv =
      Smooth(11.30f, 11.75f, t) * (1.0f - Smooth(13.20f, 13.65f, t));
  for (size_t w = 0; w < m_orbitWake.size(); ++w) {
    auto &wake = m_orbitWake[w];
    auto *renderer = ctx.world.Get<components::MeshRenderer>(wake.entity);
    if (!renderer) {
      continue;
    }
    renderer->isVisible = wakeEnv > 0.01f;
    if (!renderer->isVisible) {
      continue;
    }
    std::vector<XMFLOAT3> points;
    points.reserve(wake.segmentCount + 1);
    float side;
    if (w == 0) {
      side = -1.0f;
    } else {
      side = 1.0f;
    }
    for (size_t i = 0; i <= wake.segmentCount; ++i) {
      const float u =
          static_cast<float>(i) / static_cast<float>(wake.segmentCount);
      const float sampleTime =
          std::clamp(t - u * (0.46f + 0.09f * w), 11.15f, 13.25f);
      const auto sample = m_motion.EvaluateShot(sampleTime);
      XMVECTOR tangent = XMLoadFloat3(&sample.tangent);
      XMVECTOR lateral =
          XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), tangent);
      if (XMVectorGetX(XMVector3LengthSq(lateral)) < 1.0e-6f) {
        lateral = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
      } else {
        lateral = XMVector3Normalize(lateral);
      }
      XMFLOAT3 point{};
      XMStoreFloat3(&point,
                    XMVectorAdd(XMLoadFloat3(&sample.position),
                                XMVectorScale(lateral, side * 0.24f * u)));
      points.push_back(point);
    }
    XMFLOAT4 color;
    if (w == 0) {
      color = XMFLOAT4{0.45f, 1.15f, 1.65f, wakeEnv * 0.85f};
    } else {
      color = XMFLOAT4{1.55f, 1.16f, 0.48f, wakeEnv * 0.75f};
    }

    UpdateRibbonGeometry(ctx, wake, points, cameraEye, 0.12f, 0.01f, color,
                         {color.x, color.y, color.z, 0.0f});
  }
}

void TitleCinematicDirector::UpdateLinkArches(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  for (size_t a = 0; a < 2; ++a) {
    const float startT = m_pages[a].hitTime;
    const float nextHit = m_pages[a + 1].hitTime;
    const float grow =
        std::clamp((t - startT) / (nextHit - startT), 0.0f, 1.0f);
    const float fade = 1.0f - Smooth(nextHit + 0.15f, nextHit + 0.75f, t);
    const float alpha = grow * fade;
    if (auto *renderer =
            ctx.world.Get<components::MeshRenderer>(m_linkArches[a].entity)) {
      renderer->isVisible = alpha > 0.01f;
      if (renderer->isVisible) {
        std::vector<XMFLOAT3> points;
        points.reserve(m_linkArches[a].segmentCount + 1);
        for (size_t i = 0; i <= m_linkArches[a].segmentCount; ++i) {
          const float u = static_cast<float>(i) /
                          static_cast<float>(m_linkArches[a].segmentCount) *
                          grow;
          points.push_back(
              m_motion.EvaluateShot(startT + (nextHit - startT) * u).position);
        }
        UpdateRibbonGeometry(ctx, m_linkArches[a], points, cameraEye, 0.10f,
                             0.065f, {0.30f, 0.72f, 1.65f, alpha * 0.48f},
                             {0.62f, 1.10f, 1.65f, alpha * 0.28f});
      }
    }
  }
}

void TitleCinematicDirector::UpdatePortalRings(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  for (size_t r = 0; r < m_portalRings.size(); ++r) {
    auto &ring = m_portalRings[r];
    auto *renderer = ctx.world.Get<components::MeshRenderer>(ring.entity);
    if (!renderer) {
      continue;
    }
    const size_t pageIndex = r / 4;
    const float age =
        t - m_pages[pageIndex].hitTime - 0.13f * static_cast<float>(r % 4);
    const float envelope =
        Smooth(0.0f, 0.10f, age) * (1.0f - Smooth(0.40f, 0.87f, age));
    renderer->isVisible = envelope > 0.001f;
    if (!renderer->isVisible) {
      continue;
    }
    const float sampleTime =
        std::min(m_pages[pageIndex].hitTime + age * 0.75f, 13.25f);
    const auto sample = m_motion.EvaluateShot(sampleTime);
    XMVECTOR forward = XMLoadFloat3(&sample.tangent);
    if (XMVectorGetX(XMVector3LengthSq(forward)) < 1.0e-6f) {
      forward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    }
    forward = XMVector3Normalize(forward);
    XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    if (std::abs(XMVectorGetX(XMVector3Dot(forward, up))) > 0.95f) {
      up = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    }
    const XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forward));
    up = XMVector3Normalize(XMVector3Cross(forward, right));
    float radius = 0.42f;
    if (pageIndex == 2) {
      radius = 0.65f;
    }
    radius += age * 1.85f;
    const XMVECTOR center = XMLoadFloat3(&sample.position);
    std::vector<XMFLOAT3> points;
    points.reserve(ring.segmentCount + 1);
    for (size_t i = 0; i <= ring.segmentCount; ++i) {
      const float angle = 2.0f * kPi * static_cast<float>(i) /
                          static_cast<float>(ring.segmentCount);
      const XMVECTOR offset =
          XMVectorAdd(XMVectorScale(right, std::cos(angle) * radius),
                      XMVectorScale(up, std::sin(angle) * radius));
      XMFLOAT3 point{};
      XMStoreFloat3(&point, XMVectorAdd(center, offset));
      points.push_back(point);
    }
    float width = 0.055f;
    XMFLOAT4 ringColor{0.30f, 0.78f, 1.30f, envelope * 0.68f};
    if (pageIndex == 1) {
      ringColor = {1.18f, 0.88f, 0.46f, envelope * 0.68f};
    } else if (pageIndex == 2) {
      width = 0.075f;
      ringColor = {0.75f, 0.94f, 1.32f, envelope * 0.68f};
    }

    UpdateRibbonGeometry(ctx, ring, points, cameraEye, width, width, ringColor,
                         ringColor);
  }
}

void TitleCinematicDirector::UpdateOrbitalRings(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  const float orbEnv =
      Smooth(12.35f, 13.20f, t) * (1.0f - Smooth(14.55f, 15.65f, t));
  for (size_t r = 0; r < m_orbitalRings.size(); ++r) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_orbitalRings[r].entity);
    if (!renderer) {
      continue;
    }
    renderer->isVisible = orbEnv > 0.01f;
    if (!renderer->isVisible) {
      continue;
    }
    float radius = 2.18f + Smooth(12.35f, 14.80f, t) * 0.56f;
    float spin = -1.25f * t + static_cast<float>(r) * 1.1f;
    float tiltX = -0.52f, tiltZ = 0.42f, w = 0.072f;
    XMFLOAT4 col{0.42f, 0.94f, 1.48f, orbEnv * 0.62f};
    if (r == 0) {
      radius = 1.98f + Smooth(12.35f, 14.80f, t) * 0.42f;
      spin = 0.95f * t;
      tiltX = 0.45f;
      tiltZ = -0.32f;
      w = 0.088f;
      col = {1.32f, 1.06f, 0.44f, orbEnv * 0.72f};
    }

    const XMMATRIX rot = XMMatrixRotationY(spin) * XMMatrixRotationX(tiltX) *
                         XMMatrixRotationZ(tiltZ);
    std::vector<XMFLOAT3> points;
    points.reserve(m_orbitalRings[r].segmentCount + 1);
    for (size_t i = 0; i <= m_orbitalRings[r].segmentCount; ++i) {
      const float a = (static_cast<float>(i) /
                       static_cast<float>(m_orbitalRings[r].segmentCount)) *
                      2.0f * kPi;
      XMFLOAT3 p{};
      XMStoreFloat3(&p,
                    XMVector3Transform(XMVectorSet(std::cos(a) * radius, 0.0f,
                                                   std::sin(a) * radius, 0.0f),
                                       rot));
      points.push_back({p.x, p.y + 2.70f, p.z});
    }

    UpdateRibbonGeometry(ctx, m_orbitalRings[r], points, cameraEye, w, w, col,
                         col);
  }
}

void TitleCinematicDirector::UpdateGlobeShock(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  if (auto *meadowRenderer =
          ctx.world.Get<components::MeshRenderer>(m_meadowShockRing.entity)) {
    const float shockAge = t - kGlobeAppearTime;
    const bool shockActive = shockAge >= 0.0f && shockAge < 3.40f;
    meadowRenderer->isVisible = shockActive;
    if (shockActive) {
      const float shockRadius = 4.0f + shockAge * 15.0f;
      std::vector<XMFLOAT3> points;
      points.reserve(m_meadowShockRing.segmentCount + 1);
      for (size_t i = 0; i <= m_meadowShockRing.segmentCount; ++i) {
        const float ang = (static_cast<float>(i) /
                           static_cast<float>(m_meadowShockRing.segmentCount)) *
                          2.0f * kPi;
        const float wx = std::cos(ang) * shockRadius;
        const float wz = std::sin(ang) * shockRadius;
        points.push_back({wx, SampleGroundY(ctx, wx, wz) + 0.34f, wz});
      }
      const float shockFade = Smooth(0.0f, 0.14f, shockAge) *
                              (1.0f - Smooth(1.10f, 3.30f, shockAge));
      const float w = 0.72f * (0.45f + 0.55f * shockFade);
      const XMFLOAT4 goldCol{1.42f, 1.16f, 0.48f, shockFade * 0.84f};
      const XMFLOAT4 cyanCol{0.58f, 1.05f, 1.32f, shockFade * 0.62f};
      UpdateRibbonGeometry(ctx, m_meadowShockRing, points, cameraEye, w, w,
                           goldCol, goldCol);
      for (size_t i = 0; i < points.size(); ++i) {
        const float ang = (static_cast<float>(i) /
                           static_cast<float>(m_meadowShockRing.segmentCount)) *
                          2.0f * kPi;
        const float mix = 0.5f - 0.5f * std::cos(ang);
        const XMFLOAT4 col{goldCol.x + (cyanCol.x - goldCol.x) * mix,
                           goldCol.y + (cyanCol.y - goldCol.y) * mix,
                           goldCol.z + (cyanCol.z - goldCol.z) * mix,
                           goldCol.w + (cyanCol.w - goldCol.w) * mix};
        m_meadowShockRing.vertices[i * 2 + 0].color = col;
        m_meadowShockRing.vertices[i * 2 + 1].color = col;
      }
      if (auto *mesh = ctx.resource.GetMesh(m_meadowShockRing.mesh)) {
        mesh->UpdateVertices(ctx.graphics.GetContext(),
                             m_meadowShockRing.vertices);
      }
    }
  }

  if (auto *rayRenderer =
          ctx.world.Get<components::MeshRenderer>(m_birthSunburstEntity)) {
    const float rayEnv =
        Smooth(13.15f, 13.55f, t) * (1.0f - Smooth(14.65f, 15.65f, t));
    rayRenderer->isVisible = rayEnv > 0.01f;
    if (rayRenderer->isVisible) {
      if (auto *rayTransform =
              ctx.world.Get<components::Transform>(m_birthSunburstEntity)) {
        const XMFLOAT3 globeCenter{0.0f, 2.70f, 0.0f};
        const XMVECTOR globeVec = XMLoadFloat3(&globeCenter);
        XMVECTOR toCam = XMVectorSubtract(XMLoadFloat3(&cameraEye), globeVec);
        if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1.0e-4f) {
          toCam = XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
        } else {
          toCam = XMVector3Normalize(toCam);
        }
        XMStoreFloat3(&rayTransform->position,
                      XMVectorSubtract(globeVec, XMVectorScale(toCam, 0.55f)));
        const float s = 0.72f + 1.15f * Smooth(13.15f, 14.30f, t);
        rayTransform->scale = {s, s, s};
        const XMMATRIX billMat = XMMatrixInverse(
            nullptr,
            XMMatrixLookAtLH(XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f), toCam,
                             XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)));
        const XMVECTOR billQ = XMQuaternionRotationMatrix(billMat);
        const XMVECTOR spinQ =
            XMQuaternionRotationAxis(toCam, (t - 13.15f) * 0.16f);
        XMStoreFloat4(&rayTransform->rotation,
                      XMQuaternionMultiply(billQ, spinQ));
      }
      rayRenderer->color = {1.12f, 1.02f, 0.84f, rayEnv * 0.40f};
    }
  }
}

void TitleCinematicDirector::UpdateShotShock(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye) {
  const float teeX = m_refs.terrainLayout.teePositionXZ.x;
  const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float teeGroundY = SampleGroundY(ctx, teeX, teeZ);
  if (auto *shockRenderer =
          ctx.world.Get<components::MeshRenderer>(m_impactShockRing.entity)) {
    const float shockAge = t - kShotImpactTime;
    shockRenderer->isVisible = shockAge >= 0.0f && shockAge < 0.42f;
    if (shockRenderer->isVisible) {
      const auto launchSample = m_motion.BaseShot(kShotImpactTime + 0.02f);
      XMVECTOR launchDir = XMLoadFloat3(&launchSample.tangent);
      if (XMVectorGetX(XMVector3LengthSq(launchDir)) < 1.0e-6f) {
        launchDir = XMVectorSet(0.0f, 0.3f, 1.0f, 0.0f);
      }
      launchDir = XMVector3Normalize(launchDir);
      XMVECTOR refUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
      if (std::abs(XMVectorGetX(XMVector3Dot(launchDir, refUp))) > 0.96f) {
        refUp = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
      }
      const XMVECTOR uAxis =
          XMVector3Normalize(XMVector3Cross(refUp, launchDir));
      const XMVECTOR vAxis =
          XMVector3Normalize(XMVector3Cross(launchDir, uAxis));

      const XMFLOAT3 teeBallOrigin{teeX, teeGroundY + 0.24f, teeZ};
      const XMVECTOR centerVec =
          XMVectorAdd(XMLoadFloat3(&teeBallOrigin),
                      XMVectorScale(launchDir, 0.12f + shockAge * 2.2f));
      const float r = 0.14f + Smooth(0.0f, 0.42f, shockAge) * 1.65f;

      std::vector<XMFLOAT3> points;
      points.reserve(m_impactShockRing.segmentCount + 1);
      for (size_t i = 0; i <= m_impactShockRing.segmentCount; ++i) {
        const float ang = (static_cast<float>(i) /
                           static_cast<float>(m_impactShockRing.segmentCount)) *
                          2.0f * kPi;
        const XMVECTOR offset =
            XMVectorAdd(XMVectorScale(uAxis, std::cos(ang) * r),
                        XMVectorScale(vAxis, std::sin(ang) * r));
        XMFLOAT3 p{};
        XMStoreFloat3(&p, XMVectorAdd(centerVec, offset));
        points.push_back(p);
      }
      const float shockFade = 1.0f - Smooth(0.06f, 0.42f, shockAge);
      const float w = 0.14f * (0.35f + 0.65f * shockFade);
      const XMFLOAT4 shockCol{1.45f, 1.28f, 0.72f, shockFade * 0.88f};
      UpdateRibbonGeometry(ctx, m_impactShockRing, points, cameraEye, w, w,
                           shockCol, shockCol);
    }
  }
}

void TitleCinematicDirector::UpdateLinkRings(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMMATRIX &cameraBasis) {
  const XMVECTOR cameraRight = XMVector3Normalize(cameraBasis.r[0]);
  const XMVECTOR cameraUp = XMVector3Normalize(cameraBasis.r[1]);
  for (size_t p = 0; p < m_linkImpactRings.size(); ++p) {
    auto &ring = m_linkImpactRings[p];
    auto *renderer = ctx.world.Get<components::MeshRenderer>(ring.entity);
    if (!renderer) {
      continue;
    }
    const float age = t - m_pages[p].hitTime;
    const float seeking =
        Smooth(-0.59f, -0.32f, age) * (1.0f - Smooth(-0.10f, 0.0f, age));
    const float impact =
        Smooth(0.0f, 0.06f, age) * (1.0f - Smooth(0.28f, 0.95f, age));
    const float envelope = std::max(seeking * 0.45f, impact);
    renderer->isVisible = envelope > 0.001f;
    if (!renderer->isVisible) {
      continue;
    }
    float radius;
    if (age < 0.0f) {
      radius = 0.85f - 0.60f * Smooth(-0.59f, 0.0f, age);
    } else {
      radius = 0.25f + 4.1f * Smooth(0.0f, 0.95f, age);
    }

    const XMVECTOR center = XMLoadFloat3(&m_pages[p].hitWorldPos);
    std::vector<XMFLOAT3> points;
    points.reserve(ring.segmentCount + 1);
    for (size_t i = 0; i <= ring.segmentCount; ++i) {
      const float angle = 2.0f * kPi * static_cast<float>(i) /
                          static_cast<float>(ring.segmentCount);
      const XMVECTOR offset =
          XMVectorAdd(XMVectorScale(cameraRight, std::cos(angle) * radius),
                      XMVectorScale(cameraUp, std::sin(angle) * radius));
      XMFLOAT3 point{};
      XMStoreFloat3(&point, XMVectorAdd(center, offset));
      points.push_back(point);
    }
    float ringWidth;
    if (age < 0.0f) {
      ringWidth = 0.032f;
    } else {
      ringWidth = 0.085f;
    }
    UpdateRibbonGeometry(ctx, ring, points, cameraEye, ringWidth, ringWidth,
                         {0.35f, 0.80f, 1.25f, envelope * 0.75f},
                         {0.95f, 1.05f, 1.25f, envelope * 0.75f});
  }
}

void TitleCinematicDirector::UpdateSpeedLines(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMMATRIX &cameraBasis) {
  const XMVECTOR cameraRight = XMVector3Normalize(cameraBasis.r[0]);
  const XMVECTOR cameraUp = XMVector3Normalize(cameraBasis.r[1]);
  const XMVECTOR cameraForward = XMVector3Normalize(cameraBasis.r[2]);
  const XMVECTOR cameraPosition = XMLoadFloat3(&cameraEye);
  float approach = 0.0f;
  for (const auto &page : m_pages) {
    const float surge =
        Smooth(page.hitTime - 0.85f, page.hitTime - 0.08f, t) *
        (1.0f - Smooth(page.hitTime + 0.18f, page.hitTime + 0.75f, t));
    approach = std::max(approach, surge);
  }
  const float speedEnv =
      Smooth(-3.55f, -1.70f, t) * (1.0f - Smooth(1.40f, 2.90f, t)) +
      Smooth(4.15f, 4.85f, t) * (1.0f - Smooth(5.10f, 5.80f, t));
  const float lowFlightSpeedFactor =
      Smooth(-2.40f, -1.25f, t) * (1.0f - Smooth(2.15f, 2.95f, t));
  const float orbitSpeedFactor =
      Smooth(11.45f, 13.05f, t) * (1.0f - Smooth(13.25f, 13.70f, t));
  const auto integratedSmooth = [t](float begin, float end) {
    const float duration = end - begin;
    const float u = std::max((t - begin) / duration, 0.0f);
    if (u >= 1.0f) {
      return duration * (u - 0.5f);
    }
    return duration * (u * u * u - 0.5f * u * u * u * u);
  };
  const float windClock =
      m_sceneClock + 1.80f * (integratedSmooth(-2.40f, -1.25f) -
                              integratedSmooth(2.15f, 2.95f));
  for (size_t s = 0; s < m_speedLines.size(); ++s) {
    auto &line = m_speedLines[s];
    auto *renderer = ctx.world.Get<components::MeshRenderer>(line.entity);
    if (!renderer) {
      continue;
    }
    const float phaseSpeed = 0.48f + 0.035f * static_cast<float>(s % 3);
    const float phase = std::fmod(
        windClock * phaseSpeed + static_cast<float>(s) * 0.173f, 1.0f);
    const float envelope = std::max({speedEnv, approach, orbitSpeedFactor}) *
                           std::sin(phase * kPi);
    renderer->isVisible = envelope > 0.01f;
    if (!renderer->isVisible) {
      continue;
    }
    float side;
    if (s % 2 == 0) {
      side = -1.0f;
    } else {
      side = 1.0f;
    }
    const float baseLat =
        (1.8f + 0.27f * static_cast<float>(s / 2)) *
            (1.0f - lowFlightSpeedFactor) +
        (1.38f + 0.22f * static_cast<float>(s / 2)) * lowFlightSpeedFactor;
    const float lateral = side * baseLat;
    const float height = -0.65f + 0.40f * static_cast<float>(s % 4);
    const float front = 12.0f - (8.0f + 2.5f * lowFlightSpeedFactor) * phase;
    std::vector<XMFLOAT3> points;
    points.reserve(line.segmentCount + 1);
    for (size_t i = 0; i <= line.segmentCount; ++i) {
      const float u =
          static_cast<float>(i) / static_cast<float>(line.segmentCount);
      XMVECTOR point =
          XMVectorAdd(cameraPosition,
                      XMVectorScale(cameraForward,
                                    front + u * (4.0f + 5.0f * approach +
                                                 4.0f * orbitSpeedFactor +
                                                 4.5f * lowFlightSpeedFactor)));
      point = XMVectorAdd(
          point, XMVectorScale(cameraRight, lateral * (1.0f + 0.18f * u)));
      point = XMVectorAdd(point, XMVectorScale(cameraUp, height));
      XMFLOAT3 position{};
      XMStoreFloat3(&position, point);
      points.push_back(position);
    }
    UpdateRibbonGeometry(
        ctx, line, points, cameraEye, 0.018f,
        0.075f + 0.035f * approach + 0.025f * lowFlightSpeedFactor,
        {0.65f, 0.86f, 1.05f, 0.0f},
        {0.80f, 1.02f, 1.18f,
         envelope * (0.26f + 0.20f * approach + 0.13f * orbitSpeedFactor +
                     0.18f * lowFlightSpeedFactor)});
  }
}

void TitleCinematicDirector::UpdateWindRibbons(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMMATRIX &cameraBasis) {
  const XMVECTOR cameraRight = XMVector3Normalize(cameraBasis.r[0]);
  const XMVECTOR cameraUp = XMVector3Normalize(cameraBasis.r[1]);
  const float windAlpha =
      Smooth(-2.65f, -1.85f, t) * (1.0f - Smooth(3.35f, 3.75f, t));
  const float convAlpha =
      Smooth(12.08f, 12.50f, t) * (1.0f - Smooth(12.95f, 13.48f, t));
  constexpr float kLateralBase[3] = {0.56f, 1.18f, 1.95f};
  constexpr float kHeightBase[3] = {0.09f, 0.24f, 0.46f};
  constexpr float kHeightRise[3] = {0.18f, 0.28f, 0.40f};
  constexpr float kHeadWidth[3] = {0.115f, 0.090f, 0.072f};
  constexpr float kPhaseOffset[3] = {0.0f, 2.1f, 4.3f};
  for (size_t k = 0; k < m_windRibbons.size(); ++k) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_windRibbons[k].entity);
    if (!renderer) {
      continue;
    }
    const bool showLowFlightWind = windAlpha > 0.01f && t < 3.75f;
    const bool showConvergingRibbons = !showLowFlightWind && k < 3 &&
                                       convAlpha > 0.01f && t >= 10.95f &&
                                       t < 13.52f;
    renderer->isVisible = showLowFlightWind || showConvergingRibbons;
    if (showLowFlightWind) {
      const size_t layer = k / 2;
      float sideSign;
      if (k % 2 == 0) {
        sideSign = 1.0f;
      } else {
        sideSign = -1.0f;
      }
      const float phaseOffset = kPhaseOffset[layer];
      std::vector<XMFLOAT3> points;
      points.reserve(m_windRibbons[k].segmentCount + 1);
      for (size_t i = 0; i <= m_windRibbons[k].segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_windRibbons[k].segmentCount);
        const float sampleT = std::clamp(
            t + 0.55f + 0.08f * static_cast<float>(layer) - 0.50f * u, -kLeadIn,
            3.50f);
        const auto sPos = m_motion.CameraPath(sampleT);
        XMVECTOR tang = XMLoadFloat3(&sPos.tangent);
        if (XMVectorGetX(XMVector3LengthSq(tang)) < 1.0e-5f) {
          tang = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
        } else {
          tang = XMVector3Normalize(
              XMVectorSet(sPos.tangent.x, 0.0f, sPos.tangent.z, 0.0f));
        }
        const XMVECTOR rightVec = XMVector3Normalize(
            XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), tang));
        const float lateralWave =
            (0.24f + 0.04f * static_cast<float>(layer)) *
            std::sin(sampleT * 8.5f + u * 3.8f + phaseOffset +
                     static_cast<float>(k) * 1.4f);
        const float lateral = sideSign * (kLateralBase[layer] + lateralWave);
        XMFLOAT3 rightOffset{};
        XMStoreFloat3(&rightOffset, XMVectorScale(rightVec, lateral));
        const float px = sPos.position.x + rightOffset.x;
        const float pz = sPos.position.z + rightOffset.z;
        const float py =
            SampleGroundY(ctx, px, pz) + kHeightBase[layer] +
            kHeightRise[layer] * (1.0f - u) +
            0.09f * std::sin(sampleT * 8.5f + u * kPi + phaseOffset);
        const float follow = Smooth(1.10f, 2.80f, t);
        const float gather = Smooth(2.80f, 3.65f, t);
        const float angle = static_cast<float>(k) * (2.0f * kPi / 6.0f) +
                            m_sceneClock * 0.60f - u * 1.15f;
        const float radius = (1.05f + 0.50f * u) * (1.0f - gather);
        XMVECTOR towardLight = XMLoadFloat3(&m_approachLightPos);
        towardLight = XMVectorAdd(
            towardLight, XMVectorScale(cameraRight, std::cos(angle) * radius));
        towardLight = XMVectorAdd(
            towardLight, XMVectorScale(cameraUp, std::sin(angle) * radius));
        XMFLOAT3 point{};
        XMStoreFloat3(&point, XMVectorLerp(XMVectorSet(px, py, pz, 1.0f),
                                           towardLight, follow));
        points.push_back(point);
      }
      constexpr float opacity[] = {0.72f, 0.58f, 0.48f};
      XMFLOAT4 headCol{0.92f, 1.06f, 1.18f, windAlpha * opacity[layer]};
      XMFLOAT4 tailCol{0.65f, 0.92f, 1.10f, 0.0f};
      if (layer == 2) {
        headCol = {1.08f, 1.04f, 0.86f, windAlpha * opacity[layer]};
        tailCol = {0.92f, 0.98f, 0.84f, 0.0f};
      }

      UpdateRibbonGeometry(ctx, m_windRibbons[k], points, cameraEye,
                           kHeadWidth[layer], 0.012f, headCol, tailCol);
    } else if (showConvergingRibbons) {
      const auto *pageTransform =
          ctx.world.Get<components::Transform>(m_pages[k].entity);
      XMFLOAT3 pStart;
      if (pageTransform) {
        pStart = pageTransform->position;
      } else {
        pStart = XMFLOAT3{0.0f, 2.70f, 0.0f};
      }

      const XMFLOAT3 pEnd{0.0f, 2.70f, 0.0f};
      const float tightScale = 1.0f - 0.55f * Smooth(11.6f, 13.2f, t);
      std::vector<XMFLOAT3> points;
      points.reserve(m_windRibbons[k].segmentCount + 1);
      for (size_t i = 0; i <= m_windRibbons[k].segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_windRibbons[k].segmentCount);
        const float env = std::sin(u * kPi);
        const float spiralAngle = u * 2.4f * kPi + t * 3.8f +
                                  static_cast<float>(k) * (2.0f * kPi / 3.0f);
        const float spiralR = 1.15f * env * tightScale;
        const float px = pStart.x + (pEnd.x - pStart.x) * u +
                         std::cos(spiralAngle) * spiralR;
        const float py = pStart.y + (pEnd.y - pStart.y) * u +
                         std::sin(spiralAngle * 0.7f) * spiralR * 0.55f;
        const float pz = pStart.z + (pEnd.z - pStart.z) * u +
                         std::sin(spiralAngle) * spiralR;
        points.push_back({px, py, pz});
      }
      UpdateRibbonGeometry(ctx, m_windRibbons[k], points, cameraEye, 0.085f,
                           0.165f, {0.46f, 0.98f, 1.55f, convAlpha * 0.85f},
                           {1.48f, 1.22f, 0.54f, convAlpha * 0.94f});
    }
  }
}

} // namespace game::scenes::title_cinematic
