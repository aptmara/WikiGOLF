/**
 * @file GameJuiceSystemCelebration.cpp
 * @brief Game Juiceの責務別実装です。
*/

#include "GameJuiceSystem.h"
#include "GameJuiceVisualRules.h"
#include "ParticleShapes.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "../../core/GameContext.h"
#include "../../core/Logger.h"
#include "../../ecs/World.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "PhysicsFriction.h"
#include <algorithm>
#include <cmath>
#include <windows.h>

#undef min
#undef max

namespace game::systems {

using namespace DirectX;
using namespace game::components;
using namespace juice_detail;

void GameJuiceSystem::TriggerConfetti(const DirectX::XMFLOAT3 &position,
                                      float burstPower) {
  PendingEffect pending;
  pending.kind = PendingEffect::Kind::Confetti;
  pending.position = position;
  pending.power = burstPower;
  m_pendingEffects.push_back(pending);
}

void GameJuiceSystem::SpawnConfetti(core::GameContext &ctx,
                                    const DirectX::XMFLOAT3 &position,
                                    float burstPower) {
  const int startIndex = kImpactBurstCount;
  const int count = kImpactParticleCount - startIndex;

  for (int i = 0; i < count; ++i) {
    auto &p = m_impactParticles[startIndex + i];
    auto *t = ctx.world.Get<Transform>(p.entity);
    auto *mr = ctx.world.Get<MeshRenderer>(p.entity);
    if (!t || !mr)
      continue;

    float angle = Rand01() * XM_2PI;
    float ring = 0.18f + Rand01() * 0.42f;
    float radialSpeed = (2.0f + burstPower * 4.2f) * (0.7f + Rand01() * 0.65f);
    float up = 1.8f + burstPower * 3.2f;

    t->position = position;
    t->position.x += std::cos(angle) * ring;
    t->position.y += 0.25f + Rand01() * 0.45f;
    t->position.z += std::sin(angle) * ring;

    XMVECTOR rot = XMQuaternionRotationRollPitchYaw(Rand01() * XM_2PI,
                                                    Rand01() * XM_2PI,
                                                    Rand01() * XM_2PI);
    XMStoreFloat4(&t->rotation, rot);

    p.velocity.x = std::cos(angle) * radialSpeed;
    p.velocity.z = std::sin(angle) * radialSpeed;
    p.velocity.y = up * (0.55f + Rand01() * 0.8f);
    p.angularVelocity = {RandCentered() * 12.0f, RandCentered() * 16.0f,
                         RandCentered() * 14.0f};

    const int layer = i % 6;
    if (layer == 0) {
      p.kind = ImpactParticleKind::Glint;
      mr->mesh = ctx.resource.LoadMesh("builtin/quad");
      mr->blendMode = BlendMode::Add;
      mr->customFlags = {game::particle::shape::kNone, game::particle::variant::kCrossStar, 0.0f, 0.0f};
      p.maxLifetime = 0.45f + Rand01() * 0.18f;
      p.baseScale = 0.55f + burstPower * 0.28f + Rand01() * 0.18f;
      p.baseColor = {2.8f, 2.35f, 1.05f, 0.95f};
      p.velocity.x *= 0.35f;
      p.velocity.z *= 0.35f;
      p.velocity.y *= 0.25f;
    } else if (layer == 1 || layer == 2) {
      p.kind = ImpactParticleKind::Star;
      mr->mesh = ctx.resource.LoadMesh("builtin/quad");
      mr->blendMode = BlendMode::Add;
      mr->customFlags = {game::particle::shape::kNone, game::particle::variant::kCrossStar, 0.0f, 0.0f};
      p.maxLifetime = 1.05f + Rand01() * 0.75f;
      p.baseScale = 0.18f + burstPower * 0.08f + Rand01() * 0.12f;
      p.baseColor = ScaleColor(CupInSparkleColor(i), 1.65f + Rand01() * 0.75f,
                               1.0f);
      p.velocity.x *= 0.72f;
      p.velocity.z *= 0.72f;
      p.velocity.y *= 0.78f;
    } else if (layer == 3 || layer == 4) {
      p.kind = ImpactParticleKind::Sparkle;
      mr->mesh = ctx.resource.LoadMesh("builtin/quad");
      mr->blendMode = BlendMode::Add;
      mr->customFlags = {game::particle::shape::kNone, game::particle::variant::kCrossStar, 0.0f, 0.0f};
      p.maxLifetime = 0.65f + Rand01() * 0.55f;
      p.baseScale = 0.08f + burstPower * 0.035f + Rand01() * 0.055f;
      p.baseColor = {2.4f, 2.1f, 0.85f, 0.9f};
      p.velocity.x *= 1.12f;
      p.velocity.z *= 1.12f;
      p.velocity.y *= 1.05f;
    } else {
      p.kind = ImpactParticleKind::Confetti;
      mr->mesh = ctx.resource.LoadMesh("builtin/cube");
      mr->blendMode = BlendMode::Alpha;
      mr->customFlags = {game::particle::shape::kNone, game::particle::variant::kDefault, 0.0f, 0.0f};
      p.maxLifetime = 1.1f + Rand01() * 0.55f;
      p.baseScale = 0.08f + burstPower * 0.05f + Rand01() * 0.04f;
      p.baseColor = ScaleColor(CupInSparkleColor(i + 3), 1.05f, 1.0f);
    }

    p.lifetime = p.maxLifetime;
    t->scale = {p.baseScale, p.baseScale, p.baseScale};
    mr->color = p.baseColor;
    mr->isTransparent = true;
    mr->isVisible = true;
  }
}

void GameJuiceSystem::TriggerRippleEffect(const DirectX::XMFLOAT3 &position,
                                          float baseRadius, float strength,
                                          TerrainMaterial material) {
  PendingEffect pending;
  pending.kind = PendingEffect::Kind::Ripple;
  pending.position = position;
  pending.power = strength;
  pending.radius = baseRadius;
  pending.material = material;
  m_pendingEffects.push_back(pending);
}

void GameJuiceSystem::SpawnRippleEffect(core::GameContext &ctx,
                                        const DirectX::XMFLOAT3 &position,
                                        float baseRadius, float strength,
                                        TerrainMaterial material) {
  if (m_ripples.empty())
    return;

  int ringCount = 2;
  XMFLOAT4 color = {0.62f, 1.14f, 0.48f, 0.66f};
  float lifetime = 0.58f + strength * 0.42f;
  float expansion = 3.1f;
  float thickness = 0.016f;
  switch (material) {
  case TerrainMaterial::Rough:
    color = {0.34f, 0.82f, 0.22f, 0.62f};
    lifetime = 0.68f + strength * 0.44f;
    expansion = 2.55f;
    thickness = 0.024f;
    break;
  case TerrainMaterial::Green:
    color = {0.72f, 1.42f, 0.58f, 0.60f};
    lifetime = 0.52f + strength * 0.36f;
    expansion = 3.5f;
    thickness = 0.012f;
    break;
  case TerrainMaterial::Ice:
    ringCount = 3;
    color = {0.68f, 1.52f, 1.94f, 0.88f};
    lifetime = 0.72f + strength * 0.48f;
    expansion = 4.2f;
    thickness = 0.010f;
    break;
  case TerrainMaterial::Stone:
    color = {0.94f, 0.88f, 0.80f, 0.68f};
    lifetime = 0.52f + strength * 0.34f;
    expansion = 2.35f;
    thickness = 0.032f;
    break;
  case TerrainMaterial::Water:
    ringCount = 4;
    color = {0.30f, 1.08f, 1.92f, 0.90f};
    lifetime = 0.86f + strength * 0.54f;
    expansion = 4.8f;
    thickness = 0.009f;
    break;
  case TerrainMaterial::Lava:
    ringCount = 3;
    color = {2.10f, 0.42f, 0.035f, 0.94f};
    lifetime = 0.82f + strength * 0.52f;
    expansion = 3.25f;
    thickness = 0.022f;
    break;
  default:
    break;
  }

  for (int i = 0; i < ringCount; ++i) {
    auto &r = m_ripples[m_rippleWriteIndex];
    m_rippleWriteIndex = (m_rippleWriteIndex + 1) % kRippleCount;
    const float layerRatio = static_cast<float>(i) /
                             static_cast<float>(std::max(ringCount, 1));
    r.maxLifetime = lifetime * (1.0f + layerRatio * 0.34f);
    r.lifetime = r.maxLifetime;
    r.startScale = std::max(baseRadius * (0.72f + layerRatio * 0.46f), 0.1f);
    r.expansion = expansion * (1.0f - layerRatio * 0.18f);
    r.thickness = thickness * (1.0f + layerRatio * 0.45f);
    r.baseColor = color;
    r.baseColor.w *= 1.0f - layerRatio * 0.34f;

    if (auto *t = ctx.world.Get<Transform>(r.entity)) {
      const auto surface = SampleEffectSurface(FindEffectTerrain(ctx), position);
      PlaceOnEffectSurface(*t, surface, 0.004f + static_cast<float>(i) * 0.0015f);
      t->scale = {r.startScale, r.thickness, r.startScale};
    }

    if (auto *mr = ctx.world.Get<MeshRenderer>(r.entity)) {
      mr->isVisible = true;
      mr->color = r.baseColor;
      mr->customFlags = {game::particle::shape::kGroundRing, layerRatio, 0.0f, 0.0f};
    }
  }
}

void GameJuiceSystem::UpdateRipples(core::GameContext &ctx) {
  const float effectDt =
      std::min(ctx.dt, game::physics::kMaxSimulationDeltaTime);
  for (auto &r : m_ripples) {
    if (r.lifetime <= 0.0f)
      continue;

    r.lifetime -= effectDt;
    float progress = 1.0f - (r.lifetime / r.maxLifetime);
    float ease = std::pow(progress, 0.85f);

    auto *t = ctx.world.Get<Transform>(r.entity);
    auto *mr = ctx.world.Get<MeshRenderer>(r.entity);
    if (t && mr) {
      float scaleMul = 1.0f + ease * r.expansion;
      t->scale = {r.startScale * scaleMul, r.thickness,
                  r.startScale * scaleMul};
      mr->color = r.baseColor;
      mr->color.w = r.baseColor.w * std::pow(1.0f - ease, 1.25f);
      if (r.lifetime <= 0.0f) {
        mr->isVisible = false;
      }
    }
  }
}

} // namespace game::systems

