/**
 * @file TitleCinematicParticles.cpp
 * @brief 打球、芝、記事、光の粒子の位置と表示状態を更新する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../systems/ParticleShapes.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::UpdateParticles(core::GameContext &ctx,
                                             float previousTime, float t,
                                             float dt,
                                             const DirectX::XMFLOAT3 &cameraEye,
                                             const ShotState &shot) {
  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 cameraRotation = CameraRotation(cameraTransform);
  UpdateGuideGlow(ctx, t, cameraEye, cameraRotation);
  UpdateImpactSparks(ctx, t, cameraRotation);
  const float gather = Smooth(11.15f, 13.50f, t);
  IntegrateShards(previousTime, t, dt, shot);
  if (dt > 0.0f && gather < 0.75f) {
    ResolveShardCollisions(shot);
  }
  DrawShards(ctx, t, cameraEye, gather);
  UpdateGrassParticles(ctx, t, cameraEye, cameraRotation);
  UpdateMotes(ctx, t, cameraEye, cameraRotation);
  UpdateWaterParticles(ctx, t, cameraRotation);
  UpdateBursts(ctx, t, cameraEye, cameraRotation);
  UpdateDivots(ctx, t, cameraRotation);
  UpdateArchPulses(ctx, t, cameraRotation);
  UpdateCupRings(ctx, t);
  UpdateLensFlares(ctx, cameraEye, cameraRotation, t, false);
  if (auto *glintRenderer =
          ctx.world.Get<components::MeshRenderer>(m_ballGlintEntity)) {
    const bool glintActive = shot.active && t >= kShotImpactTime && t <= 13.15f;
    glintRenderer->isVisible = glintActive;
    if (glintActive) {
      glintRenderer->color.w = 0.36f * (1.0f - Smooth(12.60f, 13.15f, t));
      if (auto *glintTransform =
              ctx.world.Get<components::Transform>(m_ballGlintEntity)) {
        glintTransform->position = shot.position;
        glintTransform->rotation = cameraRotation;
        const float sz = 0.22f + 0.06f * std::sin(t * 14.0f);
        glintTransform->scale = {sz, sz, sz};
      }
    }
  }
}

void TitleCinematicDirector::UpdateGuideGlow(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMFLOAT4 &cameraRotation) {
  const XMMATRIX mistBasis =
      XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
  const float mistEnvelope =
      Smooth(-4.85f, -4.25f, t) * (1.0f - Smooth(-1.80f, -0.80f, t));
  for (size_t i = 0; i < m_flyoverMist.size(); ++i) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_flyoverMist[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_flyoverMist[i]);
    if (!renderer || !transform) {
      continue;
    }
    const float index = static_cast<float>(i);
    const float phase = std::fmod(index * 2.31f + (t + 5.0f) * 4.2f, 25.0f);
    const float depth = 4.0f + phase;
    const float x = std::sin(index * 7.13f) * (4.5f + depth * 0.26f);
    const float y = std::cos(index * 3.41f) * 3.2f - 0.8f;
    const XMVECTOR offset =
        XMVectorAdd(XMVectorScale(mistBasis.r[2], depth),
                    XMVectorAdd(XMVectorScale(mistBasis.r[0], x),
                                XMVectorScale(mistBasis.r[1], y)));
    XMStoreFloat3(&transform->position,
                  XMVectorAdd(XMLoadFloat3(&cameraEye), offset));
    transform->rotation = cameraRotation;
    const float scale = 4.0f + 0.35f * depth;
    transform->scale = {scale, scale * 0.50f, 1.0f};
    const float distanceFade =
        Smooth(4.0f, 9.0f, depth) * (1.0f - Smooth(22.0f, 29.0f, depth));
    renderer->color = {0.88f, 0.94f, 0.91f,
                       mistEnvelope * distanceFade * 0.12f};
    renderer->isVisible = renderer->color.w > 0.002f;
  }

  const float guidingLight =
      Smooth(-4.90f, -4.20f, t) * (1.0f - Smooth(3.25f, 3.75f, t));
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_approachGlow)) {
    renderer->isVisible = guidingLight > 0.01f;
    renderer->color.w = guidingLight * 0.90f;
  }
  if (auto *transform = ctx.world.Get<components::Transform>(m_approachGlow)) {
    transform->position = m_approachLightPos;
    transform->rotation = cameraRotation;
    const float size = 0.44f + 0.18f * Smooth(-4.0f, -1.0f, t) -
                       0.36f * Smooth(2.35f, 3.25f, t);
    transform->scale = {size, size, size};
  }

  const float birthGlow =
      Smooth(3.35f, 3.65f, t) * (1.0f - Smooth(3.75f, 4.10f, t));
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_ballBirthHalo)) {
    renderer->isVisible = birthGlow > 0.01f;
    renderer->color.w = birthGlow * 0.35f;
  }
  if (auto *transform = ctx.world.Get<components::Transform>(m_ballBirthHalo)) {
    transform->position = m_approachLightPos;
    transform->rotation = cameraRotation;
    const float size = 0.22f + 0.42f * Smooth(2.55f, 3.25f, t);
    transform->scale = {size, size, size};
  }
}

void TitleCinematicDirector::UpdateImpactSparks(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT4 &cameraRotation) {
  const float shotAge = t - kShotImpactTime;
  const bool showImpact = shotAge >= 0.0f && shotAge < 0.75f;
  const XMFLOAT3 impact = m_motion.BaseShot(kShotImpactTime).position;
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_shotImpactFlash)) {
    renderer->isVisible = showImpact;
    if (showImpact) {
      renderer->color.w = (1.0f - Smooth(0.03f, 0.22f, shotAge));
    } else {
      renderer->color.w = 0.0f;
    }
  }
  if (auto *transform =
          ctx.world.Get<components::Transform>(m_shotImpactFlash)) {
    transform->position = impact;
    transform->rotation = cameraRotation;
    const float size = 0.45f + 1.65f * Smooth(0.0f, 0.18f, shotAge);
    transform->scale = {size, size, size};
  }
  for (size_t i = 0; i < m_shotImpactStreaks.size(); ++i) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_shotImpactStreaks[i]);
    auto *transform =
        ctx.world.Get<components::Transform>(m_shotImpactStreaks[i]);
    if (!renderer || !transform) {
      continue;
    }
    renderer->isVisible = showImpact;
    if (!showImpact) {
      continue;
    }
    const float angle = static_cast<float>(i) * 2.399963f;
    const float speed = 3.0f + static_cast<float>(i % 6) * 0.65f;
    const float vx = std::cos(angle) * speed * 0.55f;
    const float vy = std::sin(angle) * speed * 0.45f + 1.1f;
    const float vz = speed * (0.85f + 0.10f * static_cast<float>(i % 4));
    const float travel = (1.0f - std::exp(-shotAge * 2.2f)) / 2.2f;
    transform->position = {impact.x + vx * travel,
                           impact.y + vy * travel - 1.9f * shotAge * shotAge,
                           impact.z + vz * travel};
    const XMMATRIX basis =
        XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
    const XMVECTOR velocity = XMVectorSet(vx, vy - 3.8f * shotAge, vz, 0.0f);
    const float vxCam = XMVectorGetX(XMVector3Dot(velocity, basis.r[0]));
    const float vyCam = XMVectorGetX(XMVector3Dot(velocity, basis.r[1]));
    const XMVECTOR roll = XMQuaternionRotationAxis(
        XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), std::atan2(-vxCam, vyCam));
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionMultiply(roll, XMLoadFloat4(&cameraRotation)));
    const float fade = 1.0f - Smooth(0.12f, 0.75f, shotAge);
    const float width = (0.07f + 0.02f * (i % 3)) * fade;
    transform->scale = {
        width, width * (3.0f + 1.5f * std::exp(-shotAge * 4.0f)), width};
    renderer->color.w = fade * 0.85f;
  }
}

void TitleCinematicDirector::UpdateGrassParticles(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMFLOAT4 &cameraRotation) {
  const float grassClearance =
      cameraEye.y - SampleGroundY(ctx, cameraEye.x, cameraEye.z);
  const float grassActive = Smooth(-2.90f, -1.90f, t) *
                            (1.0f - Smooth(0.45f, 4.0f, grassClearance)) *
                            (1.0f - Smooth(2.5f, 3.3f, t));
  const XMMATRIX grassCamRotation =
      XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
  const XMVECTOR flatForward = XMVector3Normalize(
      XMVectorSet(XMVectorGetX(grassCamRotation.r[2]), 0.0f,
                  XMVectorGetZ(grassCamRotation.r[2]), 0.0f));
  const XMVECTOR flatRight = XMVector3Normalize(
      XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), flatForward));
  for (size_t i = 0; i < m_grassParticles.size(); ++i) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_grassParticles[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_grassParticles[i]);
    if (!renderer || !transform) {
      continue;
    }
    if (grassActive <= 0.01f) {
      renderer->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float hashA = std::fmod(seed * 0.6180339f, 1.0f);
    const float hashB = std::fmod(seed * 0.3819660f + 0.27f, 1.0f);
    const float phase =
        std::fmod(m_sceneClock * (1.25f + 0.18f * (i % 5)) + hashA, 1.0f);
    renderer->isVisible = true;
    renderer->color.w = grassActive * std::sin(phase * kPi) * 0.78f;
    float sideSign;
    if (i % 2 == 0) {
      sideSign = 1.0f;
    } else {
      sideSign = -1.0f;
    }
    const float lateral = sideSign * (0.22f + 1.05f * hashB + 0.95f * phase);
    const float forward = 1.15f + 4.45f * hashA - phase * 0.85f;
    const float px = cameraEye.x + XMVectorGetX(flatRight) * lateral +
                     XMVectorGetX(flatForward) * forward;
    const float pz = cameraEye.z + XMVectorGetZ(flatRight) * lateral +
                     XMVectorGetZ(flatForward) * forward;
    const float py = SampleGroundY(ctx, px, pz) + 0.04f +
                     std::sin(phase * kPi) * (0.24f + 0.32f * hashB);
    transform->position = {px, py, pz};
    const XMVECTOR rollRot = XMQuaternionRotationRollPitchYaw(
        t * (4.0f + (i % 3)) + seed, t * 2.5f + hashB * 6.0f, seed * 0.9f);
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionMultiply(XMLoadFloat4(&cameraRotation), rollRot));
    const float size = 0.026f + 0.011f * (i % 4);
    transform->scale = {size * 0.30f, size * 1.45f, size};
  }
}

void TitleCinematicDirector::UpdateMotes(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMFLOAT4 &cameraRotation) {
  const float moteEnv =
      Smooth(-4.50f, -3.45f, t) * (1.0f - Smooth(14.5f, 16.5f, t));
  const float stardustEnv =
      Smooth(12.80f, 13.55f, t) * (1.0f - Smooth(14.95f, 16.45f, t));
  for (size_t i = 0; i < m_motes.size(); ++i) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_motes[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_motes[i]);
    if (!renderer || !transform) {
      continue;
    }
    const float seed = static_cast<float>(i);
    if (i < 80) {
      const float phase = std::fmod(
          m_sceneClock * (0.14f + 0.02f * (i % 5)) + seed * 0.37f, 1.0f);
      const float moteStrength = 0.22f + 0.30f * Smooth(-3.20f, 0.20f, t);
      const float gatherStart = -1.45f + 0.12f * static_cast<float>(i % 9);
      const float gatherEnd = 3.10f + 0.08f * static_cast<float>(i % 7);
      float gather;
      if (t < 4.0f) {
        gather = Smooth(gatherStart, gatherEnd, t);
      } else {
        gather = 0.0f;
      }
      const float arrivalFade = 1.0f - Smooth(3.35f, 4.0f, t);
      const float laterFade = Smooth(5.0f, 5.8f, t);
      const float alpha = moteEnv * std::sin(phase * kPi) * moteStrength *
                          std::max(arrivalFade, laterFade);
      renderer->isVisible = alpha > 0.01f;
      renderer->color.w = alpha;
      if (renderer->isVisible) {
        const float xOff = (static_cast<float>(i % 16) - 7.5f) * 0.85f +
                           0.45f * std::sin(t * 1.4f + seed);
        const float zOff = 1.8f + static_cast<float>(i % 8) * 2.1f;
        const XMFLOAT3 driftPos{
            cameraEye.x + xOff,
            std::max(0.2f, cameraEye.y - 0.5f + phase * 3.2f),
            cameraEye.z + zOff};
        const XMFLOAT3 target = m_approachLightPos;
        const float spiral = std::sin(gather * kPi) * 0.35f;
        const float angle = seed * 2.399963f + t * 1.5f;
        transform->position = {driftPos.x + (target.x - driftPos.x) * gather +
                                   std::cos(angle) * spiral,
                               driftPos.y + (target.y - driftPos.y) * gather +
                                   0.25f * spiral,
                               driftPos.z + (target.z - driftPos.z) * gather +
                                   std::sin(angle) * spiral};
        transform->rotation = cameraRotation;
        const float sz = 0.028f + 0.016f * (i % 3);
        transform->scale = {sz, sz, sz};
      }
    } else {
      const size_t local = i - 80;
      const float life =
          std::fmod(std::max(0.0f, t - 12.80f) * (0.28f + 0.03f * (local % 4)) +
                        static_cast<float>(local) * 0.19f,
                    1.0f);
      const float twinkle = 0.55f + 0.45f * std::sin(t * 7.5f + seed * 1.7f);
      const float alpha = stardustEnv * std::sin(life * kPi) * twinkle * 0.88f;
      renderer->isVisible = alpha > 0.01f && t >= 12.80f;
      renderer->color.w = alpha;
      if (renderer->isVisible) {
        const float orbitAngle =
            seed * 2.4f + t * (1.20f + 0.15f * static_cast<float>(local % 4));
        const float orbitRadius = 1.95f + 1.65f * life;
        transform->position = {std::cos(orbitAngle) * orbitRadius,
                               2.70f - 0.85f + 3.10f * life,
                               std::sin(orbitAngle) * orbitRadius};
        transform->rotation = cameraRotation;
        const float sz = (0.048f + 0.016f * (local % 3)) * std::sin(life * kPi);
        transform->scale = {sz, sz, sz};
      }
    }
  }
}

void TitleCinematicDirector::UpdateBursts(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &cameraEye,
    const DirectX::XMFLOAT4 &cameraRotation) {
  for (size_t b = 0; b < m_bursts.size(); ++b) {
    const auto &burst = m_bursts[b];
    const bool isFinale = (b == 4);
    const bool isFirstArticle = (b == 1);
    const float age = t - burst.triggerTime;
    float duration = 1.15f, opacity = 0.46f;
    float haloRadius = 0.35f, expansion = 2.25f;
    float sparkSpeed = 2.4f, baseR = 0.0f, depthOffset = 0.0f,
          depthSpread = 1.4f * age;
    float baseSz = 0.14f, sizeStep = 0.05f;
    if (isFinale) {
      duration = 1.35f;
      opacity = 0.78f;
      haloRadius = 2.10f;
      expansion = 4.40f;
      sparkSpeed = 3.6f;
      baseR = 1.82f;
      depthOffset = 1.35f;
      depthSpread = 0.6f;
      baseSz = 0.19f;
    } else if (isFirstArticle) {
      opacity = 0.72f;
      haloRadius = 0.60f;
      expansion = 3.10f;
    } else if (b == 0) {
      baseSz = 0.085f;
      sizeStep = 0.028f;
    }
    const bool active = age >= 0.0f && age < duration;
    float fade = 0.0f;
    if (active) {
      fade = 1.0f - Smooth(0.20f, duration, age);
    }

    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(burst.halo)) {
      renderer->isVisible = active;
      renderer->color = {burst.color.x, burst.color.y, burst.color.z,
                         fade * opacity};
    }
    if (auto *transform = ctx.world.Get<components::Transform>(burst.halo)) {
      XMFLOAT3 haloCenter = burst.center;
      if (isFinale) {
        XMVECTOR toCam = XMVectorSubtract(XMLoadFloat3(&cameraEye),
                                          XMLoadFloat3(&burst.center));
        if (XMVectorGetX(XMVector3LengthSq(toCam)) > 1.0e-4f) {
          toCam = XMVector3Normalize(toCam);
          XMStoreFloat3(&haloCenter, XMVectorAdd(XMLoadFloat3(&burst.center),
                                                 XMVectorScale(toCam, 1.80f)));
        }
      }
      transform->position = haloCenter;
      transform->rotation = cameraRotation;
      const float r = haloRadius + std::max(age, 0.0f) * expansion;

      transform->scale = {r, r, r};
    }
    for (size_t s = 0; s < burst.sparks.size(); ++s) {
      auto *renderer = ctx.world.Get<components::MeshRenderer>(burst.sparks[s]);
      auto *transform = ctx.world.Get<components::Transform>(burst.sparks[s]);
      if (!renderer || !transform) {
        continue;
      }
      renderer->isVisible = active;
      renderer->color = {burst.color.x, burst.color.y, burst.color.z,
                         fade * 0.88f};
      if (active) {
        const float a = static_cast<float>(s) * 2.399963f;
        const float v = sparkSpeed + static_cast<float>(s % 5) * 0.85f;

        transform->position = {
            burst.center.x + std::cos(a) * (baseR + v * age),
            burst.center.y + std::sin(a) * (baseR * 0.75f + v * age) -
                1.4f * age * age,
            burst.center.z - depthOffset + std::sin(a * 1.7f) * depthSpread};

        transform->rotation = cameraRotation;
        const float varSz = sizeStep * static_cast<float>(s % 3);

        const float sz = (baseSz + varSz) * fade;
        transform->scale = {sz, sz, sz};
      }
    }
  }
}

void TitleCinematicDirector::UpdateDivots(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT4 &cameraRotation) {
  const float divotAge = t - kShotImpactTime;
  const bool divotActive = divotAge >= 0.0f && divotAge < 1.10f;
  const float divotTeeX = m_refs.terrainLayout.teePositionXZ.x;
  const float divotTeeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float divotBaseY = SampleGroundY(ctx, divotTeeX, divotTeeZ) + 0.08f;
  for (size_t i = 0; i < m_divotParticles.size(); ++i) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_divotParticles[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_divotParticles[i]);
    if (!renderer || !transform) {
      continue;
    }
    renderer->isVisible = divotActive;
    if (!divotActive) {
      continue;
    }
    const bool isMist = (i >= 22);
    const float dTime = divotAge + 0.045f;
    const float divotFade = 1.0f - Smooth(0.25f, 1.10f, divotAge);
    float opacity = 0.92f, baseSpeed = 3.3f, lift = 4.3f, spinRate = 8.5f;
    if (isMist) {
      opacity = 0.42f;
      baseSpeed = 1.9f;
      lift = 2.4f;
      spinRate = 1.2f;
    }
    renderer->color.w = divotFade * opacity;
    const float spreadAngle =
        ((static_cast<float>(i % 7) - 3.0f) / 3.0f) * 0.72f + 0.20f;
    const float speed = baseSpeed + static_cast<float>(i % 5) * 0.75f;
    const float vy = lift + static_cast<float>(i % 4) * 0.65f;
    transform->position = {divotTeeX + std::sin(spreadAngle) * speed * dTime,
                           divotBaseY + vy * dTime -
                               6.2f * dTime * dTime * 0.5f,
                           divotTeeZ + std::cos(spreadAngle) * speed * dTime};
    const XMVECTOR roll =
        XMQuaternionRotationAxis(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
                                 dTime * spinRate + static_cast<float>(i));
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionMultiply(XMLoadFloat4(&cameraRotation), roll));
    if (isMist) {
      const float sz = 0.16f + Smooth(0.0f, 1.10f, divotAge) * 0.26f;
      transform->scale = {sz, sz, sz};
    } else {
      const float sz = (0.06f + 0.02f * (i % 3)) * (0.5f + 0.5f * divotFade);
      transform->scale = {sz, sz * 0.48f, sz};
    }
  }
}

void TitleCinematicDirector::UpdateArchPulses(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT4 &cameraRotation) {
  for (size_t i = 0; i < m_archPulses.size(); ++i) {
    const size_t a = i / 4;
    const size_t j = i % 4;
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_archPulses[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_archPulses[i]);
    if (!renderer || !transform || a >= 2) {
      continue;
    }
    const float startT = m_pages[a].hitTime;
    const float nextHit = m_pages[a + 1].hitTime;
    const float archGrow =
        std::clamp((t - startT) / (nextHit - startT), 0.0f, 1.0f);
    const float archFade = 1.0f - Smooth(m_pages[a + 1].hitTime + 0.15f,
                                         m_pages[a + 1].hitTime + 0.75f, t);
    const float rawPhase = archGrow - static_cast<float>(j) * 0.045f;
    const bool pulseVisible = (t >= startT && archFade > 0.01f &&
                               rawPhase >= 0.0f && rawPhase <= 1.0f);
    renderer->isVisible = pulseVisible;
    if (pulseVisible) {
      const float u = std::clamp(rawPhase, 0.0f, 1.0f);
      transform->position =
          m_motion.EvaluateShot(startT + (nextHit - startT) * u).position;
      transform->rotation = cameraRotation;
      const float sz = 0.20f + 0.16f * std::sin(u * kPi);
      transform->scale = {sz, sz, sz};
      const float mixGold = u;
      renderer->color = {0.48f + 0.85f * mixGold, 0.96f + 0.18f * mixGold,
                         1.45f - 0.85f * mixGold,
                         archFade * std::sin(u * kPi) * 0.95f};
    }
  }
}

void TitleCinematicDirector::UpdateCupRings(core::GameContext &ctx, float t) {
  const float cupGroundY = SampleGroundY(ctx, 0.0f, 0.0f) + 0.18f;
  for (size_t r = 0; r < m_cupRings.size(); ++r) {
    const float cupAge = t - kGlobeAppearTime - static_cast<float>(r) * 0.25f;
    const bool cupActive = cupAge >= 0.0f && cupAge < 1.60f;
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_cupRings[r]);
    auto *transform = ctx.world.Get<components::Transform>(m_cupRings[r]);
    if (!renderer || !transform) {
      continue;
    }
    renderer->isVisible = cupActive;
    if (cupActive) {
      const float cupFade = 1.0f - Smooth(0.30f, 1.60f, cupAge);
      const float dia = 1.0f + Smooth(0.0f, 1.60f, cupAge) * 2.6f;
      constexpr float opacity[] = {0.88f, 0.72f};
      renderer->color.w = cupFade * opacity[r];
      transform->position = {0.0f, cupGroundY, 0.0f};
      transform->rotation = {0.0f, 0.0f, 0.0f, 1.0f};
      transform->scale = {dia, 0.02f, dia};
    }
  }
}

} // namespace game::scenes::title_cinematic
