/**
 * @file GameJuiceSystemImpact.cpp
 * @brief Game Juiceの責務別実装です。
*/

#include "GameJuiceSystem.h"
#include "GameJuiceVisualRules.h"
#include "ParticleShapes.h"
#include "../utils/GameplayPhysicsConstants.h"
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

void GameJuiceSystem::CreateImpactParticleEntities(
    ecs::World &world, resources::ResourceManager &resource) {
  m_impactParticles.clear();
  m_impactParticles.reserve(kImpactParticleCount);

  for (int i = 0; i < kImpactParticleCount; ++i) {
    auto e = m_entityOwner.Create(world);

    auto &t = world.Add<Transform>(e);
    t.position = {0, -100, 0}; // 画面外
    t.scale = {0.1f, 0.1f, 0.1f};

    auto &mr = world.Add<MeshRenderer>(e);
    mr.mesh = resource.LoadMesh("builtin/quad");
    mr.shader = resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl",
                                    L"Assets/shaders/ParticlePS.hlsl");
    mr.color = {1.0f, 0.8f, 0.2f, 1.0f}; // 黄金色
    mr.isVisible = false;
    mr.isTransparent = true;
    mr.blendMode = BlendMode::Alpha;
    mr.customFlags = {game::particle::shape::kNone, game::particle::variant::kDefault, 0.0f, 0.0f};

    ImpactParticle particle;
    particle.entity = e;
    particle.lifetime = 0.0f;
    particle.kind = ImpactParticleKind::Burst;
    m_impactParticles.push_back(particle);
  }
}

void GameJuiceSystem::TriggerImpactEffect(const DirectX::XMFLOAT3 &position,
                                          float power, JudgeType judge) {
  LOG_DEBUG("GameJuice",
            "Impact effect triggered at ({:.2f}, {:.2f}, {:.2f}) power={:.2f} "
            "judge={}",
            position.x, position.y, position.z, power, static_cast<int>(judge));

  // 演出テンポ: ヒットストップ + FOVパンチ
  TriggerHitStop(0.06f + power * 0.04f);
  m_fovPunchStrength = 8.0f + power * 6.0f;
  m_fovPunchDuration = 0.18f;
  m_fovPunchTimer = m_fovPunchDuration;

  // 粒子の配置は world に触れるので、次の Update の頭で出す
  PendingEffect pending;
  pending.kind = PendingEffect::Kind::Impact;
  pending.position = position;
  pending.power = power;
  pending.judge = judge;
  m_pendingEffects.push_back(pending);
}

void GameJuiceSystem::SpawnImpactEffect(JuiceParticles particles,
                                        const DirectX::XMFLOAT3 &position,
                                        float power, JudgeType judge) {
  // 判定によって派手さを調整
  float speedMultiplier = 1.0f;
  float sizeMultiplier = 1.0f;
  float lifetimeMultiplier = 1.0f;

  switch (judge) {
  case JudgeType::Great:
    speedMultiplier = 1.8f;    // より高速に飛び散る
    sizeMultiplier = 1.6f;     // 大きめ
    lifetimeMultiplier = 1.35f; // 長寿命
    break;
  case JudgeType::Special:
    speedMultiplier = 2.0f;
    sizeMultiplier = 1.8f;
    lifetimeMultiplier = 1.45f;
    break;
  case JudgeType::Nice:
    speedMultiplier = 1.2f;
    sizeMultiplier = 1.2f;
    lifetimeMultiplier = 1.1f;
    break;
  case JudgeType::Miss:
    speedMultiplier = 0.7f; // 弱め
    sizeMultiplier = 0.8f;
    lifetimeMultiplier = 0.8f;
    break;
  default:
    break;
  }

  float baseSpeed = (8.0f + power * 15.0f) * speedMultiplier;
  float spreadFactor = 1.0f + power * 0.5f;

  for (int i = 0; i < kImpactBurstCount; ++i) {
    auto &p = m_impactParticles[i];

    // === 多層構造の爆発エフェクト ===
    int layer = i % 4; // 4層構造
    float layerOffset = layer * 0.25f;
    float layerSpeed = baseSpeed * (1.0f - layerOffset * 0.3f);

    // 放射状に速度を設定（スパイラル風）
    float baseAngle = static_cast<float>(i) / static_cast<float>(kImpactBurstCount) * XM_2PI;
    float spiralOffset = static_cast<float>(layer) * 0.3f;
    float angle = baseAngle + spiralOffset;

    // 上向きのばらつき（花火風に上に多く）
    float upAngle =
        XM_PIDIV4 * (1.0f + Rand01() * 1.5f);
    if (layer == 0)
      upAngle *= 1.3f;

    p.velocity.x =
        std::cos(angle) * std::cos(upAngle) * layerSpeed * spreadFactor;
    p.velocity.y = std::sin(upAngle) * layerSpeed * 1.2f;
    p.velocity.z =
        std::sin(angle) * std::cos(upAngle) * layerSpeed * spreadFactor;

    // ランダムなばらつき
    p.velocity.x += RandCentered() * 5.0f;
    p.velocity.y += Rand01() * 3.0f;
    p.velocity.z += RandCentered() * 5.0f;

    // 寿命
    p.lifetime =
        (0.6f + Rand01() * 0.5f + layer * 0.15f) *
        lifetimeMultiplier;
    p.maxLifetime = p.lifetime;

    // 初期位置設定
    auto *t = particles.Get<Transform>(p.entity);
    if (t) {
      t->position = position;
      t->position.x += RandCentered() * 0.3f;
      t->position.y += 0.1f + Rand01() * 0.2f;
      t->position.z += RandCentered() * 0.3f;

      float baseScale = (0.15f + power * 0.1f) * sizeMultiplier;
      float scaleVar = 0.8f + Rand01() * 0.4f;
      float scale = baseScale * scaleVar;
      t->scale = {scale, scale, scale};
      p.baseScale = scale;
    }

    auto *mr = particles.Get<MeshRenderer>(p.entity);
    if (mr) {
      mr->isVisible = true;
      mr->mesh = m_assets.quad;
      mr->blendMode = BlendMode::Alpha;
      mr->customFlags = {game::particle::shape::kNone, game::particle::variant::kDefault, 0.0f, 0.0f};
      p.kind = ImpactParticleKind::Burst;
      p.angularVelocity = {0, 0, 0};

      float r, g, b;

      // === 判定ごとの色設定 ===
      switch (judge) {
      case JudgeType::Great:
        // 金色～白の豪華な爆発
        {
          float goldShift = Rand01() * 0.3f;
          r = 1.0f;
          g = 0.8f + goldShift;
          b = 0.2f + goldShift * 0.5f;
          if (layer == 0) {
            r = 1.0f;
            g = 1.0f;
            b = 0.9f;
          }
        }
        break;
      case JudgeType::Special:
        // 虹色に近い強調
        {
          float hue = static_cast<float>(rand() % 360) * (XM_PI / 180.0f);
          r = 0.6f + std::sin(hue) * 0.4f;
          g = 0.6f + std::sin(hue + 2.094f) * 0.4f;
          b = 0.6f + std::sin(hue + 4.188f) * 0.4f;
        }
        break;
      case JudgeType::Nice:
        // 青白い
        {
          r = 0.4f;
          g = 0.7f;
          b = 1.0f;
        }
        break;
      case JudgeType::Miss:
        // 赤
        {
          r = 1.0f;
          g = 0.3f;
          b = 0.1f;
        }
        break;
      default:
        r = 1.0f;
        g = 0.8f;
        b = 0.4f;
        break;
      }

      // 発光感
      float brightness = 2.0f + (1.0f - layerOffset) * 1.5f;
      p.baseColor = {r * brightness, g * brightness, b * brightness, 1.0f};
      mr->color = p.baseColor;
    }
  }
}

void GameJuiceSystem::UpdateImpactParticles(float dt,
                                            JuiceParticles particles) {
  const float gravity = 15.0f;
  const float effectDt =
      std::min(dt, game::physics::kMaxSimulationDeltaTime);

  for (auto &p : m_impactParticles) {
    if (p.lifetime <= 0.0f)
      continue;

    p.lifetime -= effectDt;

    float particleGravity = gravity;
    float drag = 0.98f;
    if (p.kind == ImpactParticleKind::Star) {
      particleGravity = 4.0f;
      drag = 0.985f;
    } else if (p.kind == ImpactParticleKind::Sparkle) {
      particleGravity = 2.0f;
      drag = 0.975f;
    } else if (p.kind == ImpactParticleKind::Glint) {
      particleGravity = 0.0f;
      drag = 0.965f;
    } else if (p.kind == ImpactParticleKind::Confetti) {
      particleGravity = 7.5f;
      drag = 0.99f;
    } else if (p.kind == ImpactParticleKind::ShotSpark) {
      particleGravity = 6.0f;
      drag = 0.965f;
    } else if (p.kind == ImpactParticleKind::ShotDust) {
      particleGravity = 3.2f;
      drag = 0.94f;
    } else if (p.kind == ImpactParticleKind::ShotRing) {
      particleGravity = 0.0f;
      drag = 0.955f;
    }

    // 物理更新
    p.velocity.y -= particleGravity * effectDt;
    const float frameDrag = std::pow(drag, effectDt * 60.0f);
    p.velocity.x *= frameDrag; // 空気抵抗
    p.velocity.z *= frameDrag;

    auto *t = particles.Get<Transform>(p.entity);
    auto *mr = particles.Get<MeshRenderer>(p.entity);

    if (t) {
      t->position.x += p.velocity.x * effectDt;
      t->position.y += p.velocity.y * effectDt;
      t->position.z += p.velocity.z * effectDt;

      // 縮小しながらフェードアウト
      float lifeRatio = std::max(0.0f, p.lifetime / p.maxLifetime);
      float progress = 1.0f - lifeRatio;
      if (p.kind == ImpactParticleKind::Star) {
        float pulse = 0.86f + std::sin(progress * XM_2PI * 3.0f) * 0.14f;
        float scale = p.baseScale * pulse * (0.35f + lifeRatio * 0.85f);
        t->scale = {scale, scale, scale * 0.18f};
      } else if (p.kind == ImpactParticleKind::Sparkle) {
        float scale = p.baseScale * (0.15f + lifeRatio * 1.15f);
        t->scale = {scale * 0.35f, scale * 2.2f, scale * 0.35f};
      } else if (p.kind == ImpactParticleKind::Glint) {
        float pulse = std::sin(std::clamp(progress * 1.4f, 0.0f, 1.0f) * XM_PI);
        float scale = p.baseScale * (0.4f + pulse * 1.25f);
        t->scale = {scale * 2.8f, scale * 0.18f, scale * 2.8f};
      } else if (p.kind == ImpactParticleKind::Confetti) {
        float scale = p.baseScale * std::pow(lifeRatio, 0.35f);
        t->scale = {scale * 1.55f, scale * 0.22f, scale * 0.95f};
      } else if (p.kind == ImpactParticleKind::ShotSpark) {
        float scale = p.baseScale * (0.25f + lifeRatio * 1.05f);
        t->scale = {scale * 0.32f, scale * 1.9f, scale * 0.32f};
      } else if (p.kind == ImpactParticleKind::ShotDust) {
        float scale = p.baseScale * (1.0f + progress * 2.35f);
        t->scale = {scale * 1.2f, scale * 0.5f, scale * 1.2f};
      } else if (p.kind == ImpactParticleKind::ShotRing) {
        float pulse = std::sin(std::clamp(progress * 1.35f, 0.0f, 1.0f) * XM_PI);
        float scale = p.baseScale * (0.45f + progress * 3.2f + pulse * 0.45f);
        t->scale = {scale, scale, scale};
      } else {
        float scale = p.baseScale * std::pow(lifeRatio, 0.5f);
        t->scale = {scale, scale, scale};
      }

      XMVECTOR rot = XMLoadFloat4(&t->rotation);
      XMVECTOR angVel = XMLoadFloat3(&p.angularVelocity);
      XMVECTOR deltaRot = XMQuaternionRotationRollPitchYaw(
          angVel.m128_f32[0] * effectDt, angVel.m128_f32[1] * effectDt,
          angVel.m128_f32[2] * effectDt);
      rot = XMQuaternionMultiply(rot, deltaRot);
      XMStoreFloat4(&t->rotation, rot);
    }

    if (mr) {
      float lifeRatio = std::max(0.0f, p.lifetime / p.maxLifetime);
      float progress = 1.0f - lifeRatio;
      mr->color = p.baseColor;
      if (p.kind == ImpactParticleKind::Star) {
        float twinkle = 0.78f + std::sin(progress * XM_2PI * 5.0f) * 0.22f;
        mr->color.w = p.baseColor.w * std::pow(lifeRatio, 0.45f) * twinkle;
      } else if (p.kind == ImpactParticleKind::Sparkle) {
        mr->color.w = p.baseColor.w * std::pow(lifeRatio, 0.85f);
      } else if (p.kind == ImpactParticleKind::Glint) {
        float pulse = std::sin(std::clamp(progress * 1.4f, 0.0f, 1.0f) * XM_PI);
        mr->color.w = p.baseColor.w * pulse * std::pow(lifeRatio, 0.35f);
      } else if (p.kind == ImpactParticleKind::Confetti) {
        mr->color.w = p.baseColor.w * std::pow(lifeRatio, 0.7f);
      } else if (p.kind == ImpactParticleKind::ShotSpark) {
        float twinkle = 0.78f + std::sin(progress * XM_2PI * 6.0f) * 0.22f;
        mr->color.w = p.baseColor.w * std::pow(lifeRatio, 0.72f) * twinkle;
      } else if (p.kind == ImpactParticleKind::ShotDust) {
        float hold = 1.0f - SmoothFade(progress, 0.5f, 1.0f);
        mr->color.w = p.baseColor.w * std::clamp(hold, 0.0f, 1.0f);
      } else if (p.kind == ImpactParticleKind::ShotRing) {
        float pulse = std::sin(std::clamp(progress * 1.35f, 0.0f, 1.0f) * XM_PI);
        mr->color.w = p.baseColor.w * pulse * std::pow(lifeRatio, 0.45f);
      } else {
        mr->color.w = lifeRatio; // アルファ減衰
      }

      if (p.lifetime <= 0.0f) {
        mr->isVisible = false;
      }
    }
  }
}

// =============================================================================
// マテリアルエフェクト
// =============================================================================

} // namespace game::systems
