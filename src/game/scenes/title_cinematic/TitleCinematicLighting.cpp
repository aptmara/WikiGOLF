/**
 * @file TitleCinematicLighting.cpp
 * @brief 光芒、レンズフレアと画面の色調補正。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../systems/PostProcessSystem.h"
#include "../../systems/ParticleShapes.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::CreateSunburst(
    core::GameContext &ctx, resources::ShaderHandle ribbonShader) {
  std::vector<graphics::Vertex> rayVerts;
  std::vector<uint32_t> rayIndices;
  rayVerts.reserve(72);
  rayIndices.reserve(144);
  for (int k = 0; k < 12; ++k) {
    const float ang = static_cast<float>(k) * (2.0f * kPi / 12.0f) +
                      0.14f * std::sin(static_cast<float>(k) * 2.3f);
    const float ca = std::cos(ang);
    const float sa = std::sin(ang);
    const float tx = -sa;
    const float ty = ca;

    const float rIn = 1.56f;
    const float rMid = 2.15f;
    const float wIn = 0.045f;
    float rOut = 5.0f, wMid = 0.082f, wOut = 0.120f;
    XMFLOAT3 col{0.40f, 0.90f, 1.40f};
    if (k % 2 == 0) {
      rOut = 6.9f;
      wMid = 0.105f;
      wOut = 0.165f;
      col = {1.28f, 0.98f, 0.36f};
    }

    const auto makeRayVert = [&](float x, float y, float u, float v, float a) {
      graphics::Vertex vert{};
      vert.position = {x, y, 0.0f};
      vert.normal = {0.0f, 0.0f, -1.0f};
      vert.texCoord = {u, v};
      vert.color = {col.x, col.y, col.z, a};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, -1.0f, 0.0f};
      rayVerts.push_back(vert);
    };

    const uint32_t base = static_cast<uint32_t>(rayVerts.size());
    makeRayVert(ca * rIn - tx * wIn, sa * rIn - ty * wIn, 0.0f, 0.0f, 0.0f);
    makeRayVert(ca * rIn + tx * wIn, sa * rIn + ty * wIn, 1.0f, 0.0f, 0.0f);
    makeRayVert(ca * rMid - tx * wMid, sa * rMid - ty * wMid, 0.0f, 0.25f,
                0.36f);
    makeRayVert(ca * rMid + tx * wMid, sa * rMid + ty * wMid, 1.0f, 0.25f,
                0.36f);
    makeRayVert(ca * rOut - tx * wOut, sa * rOut - ty * wOut, 0.0f, 1.0f, 0.0f);
    makeRayVert(ca * rOut + tx * wOut, sa * rOut + ty * wOut, 1.0f, 1.0f, 0.0f);
    rayIndices.insert(rayIndices.end(),
                      {base + 0, base + 2, base + 3, base + 0, base + 3,
                       base + 1, base + 2, base + 4, base + 5, base + 2,
                       base + 5, base + 3});
  }
  m_birthSunburstMesh = ctx.resource.CreateDynamicMesh("TitleBirthSunburst",
                                                       rayVerts, rayIndices);
  m_dynamicMeshes.push_back(m_birthSunburstMesh);
  m_birthSunburstEntity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(m_birthSunburstEntity);
  auto &rayRenderer =
      ctx.world.Add<components::MeshRenderer>(m_birthSunburstEntity);
  rayRenderer.mesh = m_birthSunburstMesh;
  rayRenderer.shader = ribbonShader;
  rayRenderer.color = {1.0f, 1.0f, 1.0f, 0.0f};
  rayRenderer.isTransparent = true;
  rayRenderer.blendMode = components::BlendMode::Add;
  rayRenderer.twoSided = true;
  rayRenderer.castShadow = false;
  rayRenderer.boundsScale = 12.0f;
  rayRenderer.keepsVisibleAtDistance = true;
  rayRenderer.isVisible = false;
}

void TitleCinematicDirector::CreateSunShafts(
    core::GameContext &ctx, resources::ShaderHandle ribbonShader) {
  std::vector<graphics::Vertex> shaftVerts;
  std::vector<uint32_t> shaftIndices;
  constexpr float kShaftX[4] = {-2.80f, -0.85f, 0.85f, 2.80f};
  constexpr float kShaftU[4] = {0.0f, 0.35f, 0.65f, 1.0f};
  constexpr float kShaftHorizA[4] = {0.0f, 1.0f, 1.0f, 0.0f};
  constexpr float kShaftY[4] = {7.2f, 2.2f, -2.2f, -5.6f};
  constexpr float kShaftVertA[4] = {0.0f, 0.36f, 0.32f, 0.0f};
  shaftVerts.reserve(16);
  shaftIndices.reserve(54);
  for (int row = 0; row < 4; ++row) {
    for (int col = 0; col < 4; ++col) {
      graphics::Vertex v{};
      v.position = {kShaftX[col], kShaftY[row], 0.0f};
      v.normal = {0.0f, 0.0f, -1.0f};
      v.texCoord = {kShaftU[col], 0.25f};
      v.color = {1.0f, 1.0f, 1.0f, kShaftVertA[row] * kShaftHorizA[col]};
      v.tangent = {1.0f, 0.0f, 0.0f};
      v.bitangent = {0.0f, 1.0f, 0.0f};
      shaftVerts.push_back(v);
    }
  }
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      const uint32_t topL = static_cast<uint32_t>(row * 4 + col);
      const uint32_t topR = topL + 1u;
      const uint32_t botL = topL + 4u;
      const uint32_t botR = botL + 1u;
      shaftIndices.insert(shaftIndices.end(),
                          {topL, topR, botR, topL, botR, botL});
    }
  }
  m_sunShaftMesh = ctx.resource.CreateDynamicMesh("TitleMorningSunShaft",
                                                  shaftVerts, shaftIndices);
  m_dynamicMeshes.push_back(m_sunShaftMesh);
  for (size_t s = 0; s < m_sunShafts.size(); ++s) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = m_sunShaftMesh;
    renderer.shader = ribbonShader;
    renderer.color = {1.18f, 1.02f, 0.68f, 0.0f};
    renderer.isTransparent = true;
    renderer.blendMode = components::BlendMode::Add;
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.boundsScale = 14.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
    m_sunShafts[s] = e;
  }
}

void TitleCinematicDirector::UpdateSunShafts(core::GameContext &ctx, float t,
                                             const XMFLOAT3 &cameraEye,
                                             bool isMenuIdle) {
  constexpr XMFLOAT3 kShaftCenters[8] = {
      {-4.8f, 4.4f, -45.0f}, {3.8f, 4.9f, -40.5f}, {-1.2f, 5.2f, -34.5f},
      {-7.5f, 5.8f, -25.0f}, {8.0f, 6.2f, -21.0f}, {-9.2f, 6.5f, 14.5f},
      {9.5f, 7.0f, 18.0f},   {0.8f, 7.4f, 24.0f},
  };
  const XMVECTOR sunAxis =
      XMVector3Normalize(XMVectorSet(0.42f, 0.56f, 0.71f, 0.0f));
  for (size_t s = 0; s < m_sunShafts.size(); ++s) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_sunShafts[s]);
    auto *transform = ctx.world.Get<components::Transform>(m_sunShafts[s]);
    if (!renderer || !transform) {
      continue;
    }
    float shaftEnv = 0.0f;
    if (isMenuIdle) {
      if (s >= 5) {
        shaftEnv = 0.68f;
      } else {
        shaftEnv = 0.0f;
      }
    } else if (s < 3) {
      shaftEnv = Smooth(-4.65f, -3.55f, t) * (1.0f - Smooth(2.75f, 3.95f, t));
    } else if (s < 5) {
      shaftEnv =
          Smooth(5.2f, 6.4f, t) * (1.0f - Smooth(9.4f, 10.8f, t)) * 0.95f;
    } else {
      shaftEnv =
          Smooth(11.6f, 13.5f, t) * (1.0f - Smooth(15.2f, 17.0f, t) * 0.32f);
    }
    renderer->isVisible = shaftEnv > 0.01f;
    if (!renderer->isVisible) {
      continue;
    }
    const XMFLOAT3 center = kShaftCenters[s];
    XMVECTOR toCam =
        XMVectorSubtract(XMLoadFloat3(&cameraEye), XMLoadFloat3(&center));
    if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1.0e-4f) {
      toCam = XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
    } else {
      toCam = XMVector3Normalize(toCam);
    }
    XMVECTOR rightVec = XMVector3Cross(sunAxis, toCam);
    if (XMVectorGetX(XMVector3LengthSq(rightVec)) < 1.0e-5f) {
      rightVec = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    } else {
      rightVec = XMVector3Normalize(rightVec);
    }
    const XMVECTOR fwdVec =
        XMVector3Normalize(XMVector3Cross(rightVec, sunAxis));
    XMMATRIX rot = XMMatrixIdentity();
    rot.r[0] = rightVec;
    rot.r[1] = sunAxis;
    rot.r[2] = fwdVec;
    transform->position = center;
    float wScale = 1.0f;
    if (s >= 5) {
      wScale = 1.30f;
    }
    wScale += 0.14f * static_cast<float>(s % 3);
    transform->scale = {wScale, 1.0f, 1.0f};
    XMStoreFloat4(&transform->rotation, XMQuaternionRotationMatrix(rot));
    const float pulse = 0.42f + 0.09f * std::sin(m_sceneClock * 1.05f +
                                                 static_cast<float>(s) * 2.1f);
    renderer->color = {1.34f, 1.06f, 0.62f, shaftEnv * pulse};
  }
}

void TitleCinematicDirector::UpdateLensFlares(core::GameContext &ctx,
                                              const XMFLOAT3 &cameraEye,
                                              const XMFLOAT4 &cameraRotation,
                                              float t, bool isMenuIdle) {
  const XMMATRIX camRotMat =
      XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
  const XMVECTOR camFwdVec = XMVector3Normalize(camRotMat.r[2]);
  const XMVECTOR sunDir =
      XMVector3Normalize(XMVectorSet(0.42f, 0.56f, 0.71f, 0.0f));
  const float sunCos = XMVectorGetX(XMVector3Dot(camFwdVec, sunDir));
  const float angleEnv = Smooth(0.32f, 0.80f, sunCos);
  float timeEnv = 0.36f;
  if (!isMenuIdle) {
    timeEnv = 1.0f - Smooth(15.2f, 17.0f, t) * 0.64f;
  }

  const float clearSky =
      1.0f - Smooth(5.20f, 6.15f, t) * (1.0f - Smooth(9.05f, 9.90f, t));
  const float flareEnv = angleEnv * timeEnv * clearSky * 0.70f;

  constexpr float kGhostT[10] = {0.0f,  0.0f,  0.20f, 0.42f, 0.65f,
                                 0.86f, 1.12f, 1.38f, 1.65f, 1.94f};
  constexpr float kFlareScales[10] = {0.72f,  0.24f,  0.16f,  0.075f, 0.36f,
                                      0.095f, 0.145f, 0.068f, 0.105f, 0.18f};
  constexpr float kFlareAlphas[10] = {0.38f, 0.52f, 0.32f, 0.30f, 0.24f,
                                      0.34f, 0.28f, 0.24f, 0.28f, 0.22f};
  if (flareEnv <= 0.01f) {
    for (const auto e : m_lensFlares) {
      if (auto *renderer = ctx.world.Get<components::MeshRenderer>(e)) {
        renderer->isVisible = false;
      }
    }
    return;
  }

  constexpr float kPlaneDist = 0.90f;
  const XMVECTOR eyeVec = XMLoadFloat3(&cameraEye);
  const XMVECTOR pSun = XMVectorAdd(
      eyeVec, XMVectorScale(sunDir, kPlaneDist / std::max(sunCos, 0.25f)));
  const XMVECTOR pCenter =
      XMVectorAdd(eyeVec, XMVectorScale(camFwdVec, kPlaneDist));
  const XMVECTOR streakRot = XMQuaternionMultiply(
      XMQuaternionRotationAxis(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), kPi * 0.5f),
      XMLoadFloat4(&cameraRotation));
  for (size_t f = 0; f < m_lensFlares.size(); ++f) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_lensFlares[f]);
    auto *transform = ctx.world.Get<components::Transform>(m_lensFlares[f]);
    if (!renderer || !transform) {
      continue;
    }
    renderer->isVisible = true;
    const float shimmer =
        0.82f +
        0.18f * std::sin(m_sceneClock * 2.4f + static_cast<float>(f) * 1.1f);
    float centerGhost = 1.0f;
    if (!isMenuIdle && f == 6) {
      centerGhost = 0.25f + 0.75f * Smooth(2.35f, 3.10f, t);
    }

    renderer->color.w = flareEnv * kFlareAlphas[f] * shimmer * centerGhost;
    const XMVECTOR ghostPos = XMVectorLerp(pSun, pCenter, kGhostT[f]);
    XMStoreFloat3(&transform->position, ghostPos);
    if (f == 0 || f == 4) {
      XMStoreFloat4(&transform->rotation, streakRot);
      float h;
      if (f == 0) {
        h = 0.022f;
      } else {
        h = 0.015f;
      }
      transform->scale = {h, kFlareScales[f], h};
    } else {
      transform->rotation = cameraRotation;
      const float sz = kFlareScales[f];
      transform->scale = {sz, sz, sz};
    }
  }
}

void TitleCinematicDirector::UpdatePostProcess(core::GameContext &ctx,
                                               float t) {
  if (!ctx.postProcess) {
    return;
  }
  const float dawnMix = 1.0f - Smooth(2.2f, 4.2f, t);
  const float endMix = Smooth(13.8f, 15.6f, t);
  const float globeTintAndBloom =
      Smooth(12.20f, 13.35f, t) * (1.0f - Smooth(14.35f, 15.95f, t));

  const float skyR = 1.055f - 0.012f * (1.0f - dawnMix);
  const float skyG = 1.008f;
  const float skyB = 0.905f + 0.032f * (1.0f - dawnMix);
  const XMFLOAT3 endWarmTint{1.038f, 1.005f, 0.942f};
  const XMFLOAT3 baseTint{skyR + (endWarmTint.x - skyR) * endMix,
                          skyG + (endWarmTint.y - skyG) * endMix,
                          skyB + (endWarmTint.z - skyB) * endMix};
  const float rainWorld =
      Smooth(5.80f, 6.60f, t) * (1.0f - Smooth(8.40f, 9.15f, t));
  const float goldenWorld =
      Smooth(8.65f, 9.35f, t) * (1.0f - Smooth(10.40f, 11.10f, t));
  const XMFLOAT3 tint{baseTint.x + 0.045f * globeTintAndBloom -
                          0.18f * rainWorld + 0.06f * goldenWorld,
                      baseTint.y + 0.018f * globeTintAndBloom -
                          0.09f * rainWorld + 0.025f * goldenWorld,
                      baseTint.z - 0.032f * globeTintAndBloom +
                          0.035f * rainWorld - 0.07f * goldenWorld};

  const float sat =
      ((1.12f - 0.02f * (1.0f - dawnMix)) * (1.0f - endMix) + 1.07f * endMix) *
      (1.0f - 0.22f * rainWorld);
  const float contrast = 1.05f * (1.0f - endMix) + 1.03f * endMix;
  const float anticipation =
      Smooth(3.30f, 4.02f, t) * (1.0f - Smooth(4.12f, 4.40f, t));
  const float vignette = (0.28f - 0.06f * (1.0f - dawnMix)) * (1.0f - endMix) +
                         0.18f * endMix + 0.06f * anticipation;

  const auto cuePulse = [t](float start, float rate) {
    if (t < start) {
      return 0.0f;
    }
    const float age = t - start;
    return std::min(age / 0.05f, 1.0f) * std::exp(-age * rate);
  };
  const float impactPulse =
      std::max({cuePulse(kShotImpactTime, 3.2f), cuePulse(5.80f, 3.4f),
                cuePulse(kWaterSkip1Time, 3.6f),
                cuePulse(kWaterSkip2Time, 3.6f), cuePulse(8.65f, 3.4f),
                cuePulse(10.60f, 3.2f), cuePulse(kGlobeAppearTime, 2.2f)});
  const float glideBlur =
      0.34f * Smooth(-3.35f, -1.55f, t) * (1.0f - Smooth(2.15f, 3.05f, t));
  const float sprintChroma =
      0.0015f * Smooth(-0.50f, 0.30f, t) * (1.0f - Smooth(1.90f, 2.75f, t));
  const float flightBlur =
      0.09f * Smooth(4.25f, 4.80f, t) * (1.0f - Smooth(11.80f, 13.10f, t));
  const float globeRevealPulse =
      Smooth(13.20f, 13.40f, t) * (1.0f - Smooth(13.75f, 14.75f, t));
  const float orbitSpeedFactor =
      Smooth(11.50f, 13.05f, t) * (1.0f - Smooth(13.20f, 13.55f, t));
  float approach = 0.0f;
  for (const auto &page : m_pages) {
    const float surge =
        Smooth(page.hitTime - 0.85f, page.hitTime - 0.08f, t) *
        (1.0f - Smooth(page.hitTime + 0.18f, page.hitTime + 0.75f, t));
    approach = std::max(approach, surge);
  }
  const float radialBlur =
      std::clamp((glideBlur + flightBlur + 0.16f * approach +
                  0.09f * orbitSpeedFactor + 0.18f * impactPulse) *
                         (1.0f - endMix) +
                     0.10f * globeRevealPulse,
                 0.0f, 0.75f);
  const float chroma = std::clamp(
      0.0018f * impactPulse * (1.0f - endMix) + sprintChroma, 0.0f, 0.012f);

  const float baseBloom = (0.25f * (1.0f - endMix) + 0.22f * endMix) *
                          (1.0f - 0.18f * anticipation);
  const float bloom = baseBloom + 0.13f * impactPulse * (1.0f - endMix) +
                      0.08f * globeTintAndBloom + 0.075f * globeRevealPulse;
  const float bloomThresh = 0.88f * (1.0f - endMix) + 0.90f * endMix;
  const float bloomSpread =
      (1.40f + 0.35f * impactPulse) * (1.0f - endMix) + 1.25f * endMix;

  ctx.postProcess->SetColorGrading(tint, 1.0f, sat, contrast);
  ctx.postProcess->SetVignette(vignette, 0.74f, 0.48f);
  ctx.postProcess->SetBloom(bloom, bloomThresh, bloomSpread);
  ctx.postProcess->SetCinematicEffects(radialBlur, chroma);
}

void TitleCinematicDirector::ResetTitlePostProcess(core::GameContext &ctx) {
  if (!ctx.postProcess) {
    return;
  }
  ctx.postProcess->SetColorGrading({1.038f, 1.005f, 0.942f}, 1.0f, 1.07f,
                                   1.03f);
  ctx.postProcess->SetVignette(0.18f, 0.75f, 0.48f);
  ctx.postProcess->SetBloom(0.22f, 0.90f, 1.25f);
  ctx.postProcess->SetCinematicEffects(0.0f, 0.0f);
}

} // namespace game::scenes::title_cinematic
