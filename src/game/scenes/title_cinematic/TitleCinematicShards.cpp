/**
 * @file TitleCinematicShards.cpp
 * @brief 紙片の位置と速度を積分し、衝突後の速度と描画用の姿勢を更新する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::CreatePaperShards(
    core::GameContext &ctx, resources::ShaderHandle pageShader,
    resources::MeshHandle quadMesh) {
  m_shards.clear();
  for (int p = 0; p < 3; ++p) {
    const auto &page = m_pages[p];
    XMFLOAT3 hitDir{0.0f, 0.0f, 1.0f};
    const auto hitSample = m_motion.BaseShot(page.hitTime);
    const XMVECTOR hitVec = XMLoadFloat3(&hitSample.tangent);
    if (XMVectorGetX(XMVector3LengthSq(hitVec)) > 1.0e-6f) {
      XMStoreFloat3(&hitDir, XMVector3Normalize(hitVec));
    }
    for (int j = 0; j < 32; ++j) {
      const float angle = static_cast<float>(j) * 2.399963f;
      const float radial = 0.45f + 0.28f * static_cast<float>(j % 4);
      float fwdPush;
      if (j % 2 == 0) {
        fwdPush = (-0.28f + 0.10f * static_cast<float>(j % 3));
      } else {
        fwdPush = (0.30f + 0.14f * static_cast<float>(j % 3));
      }

      const XMFLOAT3 offset{std::cos(angle) * radial, std::sin(angle) * radial,
                            fwdPush};
      const XMFLOAT3 cardPos{page.hitWorldPos.x + offset.x,
                             page.hitWorldPos.y + offset.y,
                             page.hitWorldPos.z + offset.z};
      XMFLOAT3 outBallVel{}, outShardVel{};
      SolveMomentumCollision(
          page.hitWorldPos,
          {hitDir.x * 22.0f, hitDir.y * 22.0f, hitDir.z * 22.0f}, 1.0f, cardPos,
          {0.0f, 0.5f, 0.0f}, 0.22f, 0.85f, outBallVel, outShardVel);

      const float du =
          0.16f + 0.12f * std::fmod(static_cast<float>(j) * 0.381966f, 1.0f);
      const float dv =
          0.14f +
          0.10f * std::fmod(static_cast<float>(j) * 0.723606f + 0.19f, 1.0f);
      const float u0 =
          (1.0f - du) *
          std::fmod(static_cast<float>(j + p * 7) * 0.6180339f, 1.0f);
      const float v0 =
          (1.0f - dv) *
          std::fmod(static_cast<float>(j * 3 + p * 5) * 0.4142135f, 1.0f);

      PaperShard shard;
      shard.pageIndex = p;
      shard.spawnTime = page.hitTime;
      shard.origin = cardPos;
      shard.position = cardPos;
      const float radialSpeed = 4.0f + static_cast<float>(j % 6) * 0.82f;
      shard.initialVelocity = {
          outShardVel.x * 0.28f + std::cos(angle) * radialSpeed,
          outShardVel.y * 0.28f + 2.4f + (j % 4) * 0.70f,
          outShardVel.z * 0.24f + 2.4f + std::sin(angle) * 1.50f};
      shard.velocity = shard.initialVelocity;
      shard.spinAxis = {std::sin(angle), std::cos(angle * 0.7f),
                        std::cos(angle * 1.3f)};
      shard.uvRect = {u0, v0, du, dv};
      shard.spinSpeed = 5.4f + static_cast<float>(j % 5) * 1.9f;
      shard.angle = 0.0f;
      shard.mass = 0.22f;
      shard.scale = 0.24f + 0.05f * static_cast<float>(j % 4);
      shard.radius = shard.scale * 0.65f;
      shard.active = false;
      shard.entity = m_owner.Create(ctx.world);
      ctx.world.Add<components::Transform>(shard.entity);
      auto &renderer = ctx.world.Add<components::MeshRenderer>(shard.entity);
      renderer.mesh = quadMesh;
      renderer.shader = pageShader;
      renderer.textureSRV = page.texture.srv;
      renderer.hasTexture = static_cast<bool>(page.texture.srv);
      renderer.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
      renderer.articleOverlayUv = shard.uvRect;
      renderer.twoSided = true;
      renderer.castShadow = false;
      renderer.isTransparent = false;
      renderer.boundsScale = 6.0f;
      renderer.isVisible = false;
      m_shards.push_back(shard);
    }
  }
}

void TitleCinematicDirector::IntegrateShards(float previousTime, float t,
                                             float dt, const ShotState &shot) {
  const float dragFactor = std::exp(-1.15f * std::max(dt, 0.0f));

  for (size_t i = 0; i < m_shards.size(); ++i) {
    auto &shard = m_shards[i];
    if (t < shard.spawnTime || t >= 13.85f) {
      shard.active = false;
      continue;
    }
    if (!shard.active && previousTime < shard.spawnTime &&
        t >= shard.spawnTime) {
      shard.active = true;
      shard.position = shard.origin;
      shard.velocity = shard.initialVelocity;
      shard.angle = 0.0f;
    } else if (!shard.active) {
      shard.active = true;
      const float age = t - shard.spawnTime;
      const float drag = (1.0f - std::exp(-age * 1.15f)) / 1.15f;
      shard.position = {shard.origin.x + shard.initialVelocity.x * drag,
                        shard.origin.y + shard.initialVelocity.y * drag -
                            0.32f * age * age,
                        shard.origin.z + shard.initialVelocity.z * drag};
      shard.velocity = {shard.initialVelocity.x * std::exp(-age * 1.15f),
                        shard.initialVelocity.y * std::exp(-age * 1.15f) -
                            1.2f * age,
                        shard.initialVelocity.z * std::exp(-age * 1.15f)};
      shard.angle = age * shard.spinSpeed;
      continue;
    }

    if (dt > 0.0f) {
      const float flutter = 0.65f * std::sin(t * 4.2f + static_cast<float>(i));
      shard.velocity.x *= dragFactor;
      shard.velocity.y =
          shard.velocity.y * dragFactor - 1.45f * dt + flutter * dt;
      shard.velocity.z *= dragFactor;

      if (shot.active) {
        const XMVECTOR velocity = XMLoadFloat3(&shot.velocity);
        const float speed = XMVectorGetX(XMVector3Length(velocity));
        if (speed > 0.01f) {
          const XMVECTOR forward = XMVectorScale(velocity, 1.0f / speed);
          const XMVECTOR offset = XMVectorSubtract(
              XMLoadFloat3(&shard.position), XMLoadFloat3(&shot.position));
          const float along = XMVectorGetX(XMVector3Dot(offset, forward));
          const XMVECTOR radial =
              XMVectorSubtract(offset, XMVectorScale(forward, along));
          const float radius = XMVectorGetX(XMVector3Length(radial));
          if (radius > 0.01f && radius < 4.0f && std::abs(along) < 5.0f) {
            const XMVECTOR radialDir = XMVectorScale(radial, 1.0f / radius);
            const XMVECTOR swirl = XMVector3Cross(forward, radialDir);
            const float influence =
                (1.0f - Smooth(0.6f, 4.0f, radius)) *
                (1.0f - Smooth(1.5f, 5.0f, std::abs(along)));
            const float strength = std::min(speed, 18.0f) * influence;
            const XMVECTOR acceleration = XMVectorScale(
                XMVectorAdd(XMVectorScale(forward, 0.65f),
                            XMVectorAdd(XMVectorScale(swirl, 0.9f),
                                        XMVectorScale(radialDir, -0.18f))),
                strength * dt);
            XMVECTOR shardVelocity = XMLoadFloat3(&shard.velocity);
            XMStoreFloat3(&shard.velocity,
                          XMVectorAdd(shardVelocity, acceleration));
          }
        }
      }
      shard.position.x += shard.velocity.x * dt;
      shard.position.y += shard.velocity.y * dt;
      shard.position.z += shard.velocity.z * dt;
      shard.angle += shard.spinSpeed * dt;
    }
  }
}

void TitleCinematicDirector::ResolveShardCollisions(const ShotState &shot) {
  for (size_t i = 0; i < m_shards.size(); ++i) {
    auto &a = m_shards[i];
    if (!a.active) {
      continue;
    }
    for (size_t j = i + 1; j < m_shards.size(); ++j) {
      auto &b = m_shards[j];
      if (!b.active) {
        continue;
      }
      const float dx = b.position.x - a.position.x;
      const float dy = b.position.y - a.position.y;
      const float dz = b.position.z - a.position.z;
      const float minDist = (a.radius + b.radius) * 1.45f;
      if (dx * dx + dy * dy + dz * dz < minDist * minDist) {
        XMFLOAT3 outVa{}, outVb{};
        SolveMomentumCollision(a.position, a.velocity, a.mass, b.position,
                               b.velocity, b.mass, 0.78f, outVa, outVb);
        a.velocity = outVa;
        b.velocity = outVb;
      }
    }
  }

  if (shot.active) {
    for (auto &shard : m_shards) {
      if (!shard.active) {
        continue;
      }
      const float dx = shard.position.x - shot.position.x;
      const float dy = shard.position.y - shot.position.y;
      const float dz = shard.position.z - shot.position.z;
      if (dx * dx + dy * dy + dz * dz < 1.55f * 1.55f) {
        XMFLOAT3 outBall{}, outShard{};
        SolveMomentumCollision(shot.position, shot.velocity, 1.0f,
                               shard.position, shard.velocity, shard.mass,
                               0.85f, outBall, outShard);
        shard.velocity = {
            shard.velocity.x + (outShard.x - shard.velocity.x) * 0.45f,
            shard.velocity.y + (outShard.y - shard.velocity.y) * 0.45f,
            shard.velocity.z + (outShard.z - shard.velocity.z) * 0.45f};
      }
    }
  }
}

void TitleCinematicDirector::DrawShards(core::GameContext &ctx, float t,
                                        const DirectX::XMFLOAT3 &cameraEye,
                                        float gather) {
  const float puzzleMorph = Smooth(9.80f, 12.60f, t);
  for (size_t i = 0; i < m_shards.size(); ++i) {
    const auto &shard = m_shards[i];
    const bool visible = shard.active && t >= shard.spawnTime && t < 13.85f;
    auto *renderer = ctx.world.Get<components::MeshRenderer>(shard.entity);
    auto *transform = ctx.world.Get<components::Transform>(shard.entity);
    if (!renderer || !transform) {
      continue;
    }
    renderer->isVisible = visible;
    if (!visible) {
      continue;
    }
    float helixDir;
    if (i % 2 == 0) {
      helixDir = 1.0f;
    } else {
      helixDir = -1.0f;
    }
    const float swirlAngle =
        static_cast<float>(i) * 2.399963f + helixDir * gather * 11.5f;
    const float swirlR =
        (1.0f - gather) * 3.8f + 0.35f * std::sin(gather * kPi);
    const XMFLOAT3 gatherPos{
        std::cos(swirlAngle) * swirlR,
        2.70f + std::sin(gather * kPi + static_cast<float>(i) * 0.4f) *
                    (1.0f - gather) * 1.8f,
        std::sin(swirlAngle) * swirlR};
    transform->position = {
        shard.position.x + (gatherPos.x - shard.position.x) * gather,
        shard.position.y + (gatherPos.y - shard.position.y) * gather,
        shard.position.z + (gatherPos.z - shard.position.z) * gather};
    const float cdx = transform->position.x - cameraEye.x;
    const float cdy = transform->position.y - cameraEye.y;
    const float cdz = transform->position.z - cameraEye.z;
    const float distToCam = std::sqrt(cdx * cdx + cdy * cdy + cdz * cdz);
    const bool strictPondSafe =
        (shard.pageIndex == 0 && t >= 6.50f && t < 10.60f);
    float minCamDist;
    if (strictPondSafe) {
      minCamDist = 4.80f;
    } else {
      minCamDist = 3.65f;
    }
    float fadeCamDist;
    if (strictPondSafe) {
      fadeCamDist = 6.20f;
    } else {
      fadeCamDist = 5.20f;
    }
    if (distToCam < minCamDist) {
      renderer->isVisible = false;
      continue;
    }
    const float camSafeScale = Smooth(minCamDist, fadeCamDist, distToCam);
    float pondShardVis;
    if (shard.pageIndex == 0) {
      pondShardVis =
          (1.0f - Smooth(6.40f, 6.80f, t) * (1.0f - Smooth(10.50f, 11.05f, t)));
    } else {
      pondShardVis = 1.0f;
    }

    if (pondShardVis <= 0.02f) {
      renderer->isVisible = false;
      continue;
    }
    const float s = shard.scale * (1.0f - 0.65f * gather) * camSafeScale;
    transform->scale = {s, s * 1.28f, 1.0f};
    const XMVECTOR axis = XMVector3Normalize(XMLoadFloat3(&shard.spinAxis));
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationAxis(axis, shard.angle));
    renderer->customFlags = {1.0f, puzzleMorph, 0.0f, 0.0f};
    renderer->articleOverlayUv = shard.uvRect;
    renderer->color = {1.0f, 1.0f, 1.0f,
                       (1.0f - Smooth(13.35f, 13.85f, t)) * pondShardVis};
  }
}

} // namespace game::scenes::title_cinematic
