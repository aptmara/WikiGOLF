#include "TitleCinematicBiomes.h"
#include "../../../core/GameContext.h"
#include "../../../ecs/EntityOwner.h"
#include "../../../ecs/World.h"
#include "../../components/MeshRenderer.h"
#include "../../components/GrassField.h"
#include "../../systems/GrassFieldBuilder.h"
#include "../../components/Skybox.h"
#include "../../components/Transform.h"
#include "../../systems/ParticleShapes.h"
#include <algorithm>
#include <cmath>

namespace game::scenes::title_cinematic {
namespace {
float Smooth(float a, float b, float x) {
  const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return u * u * (3.0f - 2.0f * u);
}
float Fract(float x) { return x - std::floor(x); }
}

void TitleCinematicBiomes::Initialize(core::GameContext &ctx,
                                      ecs::EntityOwner &owner,
                                      ecs::Entity skybox,
                                      const std::vector<ecs::Entity> &foliage,
                                      const TitleTerrainLayout &layout,
                                      ecs::Entity terrain) {
  m_skybox = skybox;
  m_layout = layout;
  m_terrain = terrain;
  if (const auto *sky = ctx.world.Get<components::Skybox>(skybox)) {
    m_skyBrightness = sky->brightness;
    m_skySaturation = sky->saturation;
    m_skyTint = sky->tintColor;
  }
  m_foliage.clear();
  for (const auto entity : foliage) {
    if (const auto *mr = ctx.world.Get<components::MeshRenderer>(entity)) {
      m_foliage.emplace_back(entity, mr->color);
    }
  }
  const auto mesh = ctx.resource.LoadMesh("builtin/quad");
  const auto shader = ctx.resource.LoadShader(
      "Particle", L"Assets/shaders/ParticleVS.hlsl", L"Assets/shaders/ParticlePS.hlsl");
  for (auto &entity : m_particles) {
    entity = owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(entity);
    auto &mr = ctx.world.Add<components::MeshRenderer>(entity);
    mr.mesh = mesh;
    mr.shader = shader;
    mr.customFlags = {game::particle::shape::kWaterDrop, 0.0f, 0.0f, 0.0f};
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Add;
    mr.castShadow = false;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
  }
  const auto ringMesh = ctx.resource.LoadMesh("builtin/cylinder");
  for (auto &entity : m_rainImpacts) {
    entity = owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(entity);
    auto &mr = ctx.world.Add<components::MeshRenderer>(entity);
    mr.mesh = ringMesh;
    mr.shader = shader;
    mr.customFlags = {game::particle::shape::kGroundRing, 0.8f, 0.0f, 0.0f};
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Alpha;
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isVisible = false;
  }
}

void TitleCinematicBiomes::Update(core::GameContext &ctx, float t,
                                  const DirectX::XMFLOAT3 &camera,
                                  const DirectX::XMFLOAT4 &rotation) {
  using namespace DirectX;
  const float mist = Smooth(-4.85f, -4.35f, t) *
                     (1.0f - Smooth(-3.40f, -2.70f, t));
  const float rain = Smooth(5.80f, 6.60f, t) * (1.0f - Smooth(8.40f, 9.15f, t));
  const float pollen = Smooth(8.65f, 9.35f, t) * (1.0f - Smooth(10.40f, 11.10f, t));
  const float wetness = Smooth(5.80f, 6.80f, t) *
                        (1.0f - Smooth(9.30f, 10.50f, t));
  if (auto *terrain = ctx.world.Get<components::MeshRenderer>(m_terrain))
    terrain->customFlags.y = wetness;
  if (auto *sky = ctx.world.Get<components::Skybox>(m_skybox)) {
    sky->brightness = m_skyBrightness * (1.0f - 0.45f * rain + 0.06f * pollen);
    sky->saturation = m_skySaturation * (1.0f - 0.38f * rain);
    sky->tintColor = {m_skyTint.x * (1.0f - 0.24f * rain),
                      m_skyTint.y * (1.0f - 0.12f * rain),
                      m_skyTint.z, m_skyTint.w};
  }
  for (const auto &[entity, color] : m_foliage) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(entity)) {
      mr->color = {color.x * (1.0f - 0.16f * rain + 0.75f * pollen),
                   color.y * (1.0f - 0.12f * rain - 0.22f * pollen),
                   color.z * (1.0f - 0.08f * rain - 0.36f * pollen),
                   color.w * (1.0f - 0.2f * wetness)};
    }
  }
  const XMMATRIX basis = XMMatrixRotationQuaternion(XMLoadFloat4(&rotation));
  for (size_t i = 0; i < m_particles.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_particles[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_particles[i]);
    if (!mr || !tr) continue;
    const bool isRain = i < 100;
    size_t local = i;
    float strength = rain;
    const bool isMist = !isRain && mist > 0.01f;
    if (!isRain) {
      local -= 100;
      strength = pollen;
      if (isMist) {
        strength = mist;
      }
    }
    const bool isLeaf = !isRain && !isMist && local < 48;

    mr->isVisible = strength > 0.01f;
    if (!mr->isVisible) {
      if (isRain) {
        if (auto *impact = ctx.world.Get<components::MeshRenderer>(m_rainImpacts[local]))
          impact->isVisible = false;
      }
      continue;
    }
    const float seed = static_cast<float>(local);
    float width = 12.0f, nearDepth = 2.5f, rate = 0.18f, height = 6.0f;
    if (isRain) {
      rate = 1.8f;
      height = 9.0f;
    } else if (isMist) {
      width = 24.0f;
      nearDepth = 6.0f;
      height = 10.0f;
    } else if (isLeaf) {
      rate = 0.23f + 0.04f * Fract(seed * 0.27f);
    }
    const float x = (Fract(seed * 0.618034f + 0.13f) - 0.5f) * width;
    const float depth = nearDepth + 15.0f * Fract(seed * 0.754878f + 0.23f);
    const float phase = Fract(seed * 0.381966f + t * rate);
    float y = (phase - 0.5f) * height;
    if (isRain || isLeaf) {
      y = (0.5f - phase) * height;
    }
    float drift;
    if (isRain) {
      drift = phase * 0.7f;
    } else if (isLeaf) {
      drift = 1.4f * phase + 0.60f * std::sin(t * 2.2f + seed * 1.7f);
    } else {
      drift = std::sin(t + seed) * 0.35f;
    }
    XMVECTOR pos = XMLoadFloat3(&camera);

    pos = XMVectorAdd(pos, XMVectorScale(basis.r[0], x + drift));
    pos = XMVectorAdd(pos, XMVectorScale(basis.r[1], y));
    pos = XMVectorAdd(pos, XMVectorScale(basis.r[2], depth));
    XMStoreFloat3(&tr->position, pos);
    tr->rotation = rotation;
    const float fade = Smooth(0.0f, 0.12f, phase) * (1.0f - Smooth(0.82f, 1.0f, phase));
    if (isRain) {
      XMVECTOR flatForward = XMVectorSet(XMVectorGetX(basis.r[2]), 0.0f,
                                         XMVectorGetZ(basis.r[2]), 0.0f);
      if (XMVectorGetX(XMVector3LengthSq(flatForward)) < 1.0e-6f)
        flatForward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
      flatForward = XMVector3Normalize(flatForward);
      const XMVECTOR flatRight = XMVector3Normalize(
          XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), flatForward));
      const XMVECTOR rainXZ = XMVectorAdd(XMLoadFloat3(&camera),
          XMVectorAdd(XMVectorScale(flatRight, x + drift),
                      XMVectorScale(flatForward, depth)));
      tr->position.x = XMVectorGetX(rainXZ);
      tr->position.z = XMVectorGetZ(rainXZ);
      const auto *source = ctx.world.GetGlobal<components::GrassFieldSource>();
      float ground = m_layout.terrainOffsetY;
      if (source && source->data) {
        ground = game::systems::SampleGrassFieldHeight(
            *source->data, tr->position.x, tr->position.z);
      }

      const float dx = (tr->position.x - m_layout.pondCenterXZ.x) / m_layout.pondRadiusX;
      const float dz = (tr->position.z - m_layout.pondCenterXZ.y) / m_layout.pondRadiusZ;
      const float angle = std::atan2(dz, dx);
      const float shore = 1.0f + 0.11f * std::sin(angle * 3.0f + 0.6f) +
                          0.06f * std::cos(angle * 5.0f - 1.1f);
      const bool hitsWater = dx * dx + dz * dz < shore * shore * 0.94f * 0.94f;
      float surface = ground;
      if (hitsWater) {
        surface = m_layout.pondWaterLevelY;
      }
      constexpr float kHitPhase = 0.78f;
      const float impactAge = (phase - kHitPhase) / (1.0f - kHitPhase);
      tr->position.y = surface + std::max(0.0f, (kHitPhase - phase) / kHitPhase) * 8.0f;
      mr->isVisible = phase < kHitPhase;
      mr->blendMode = components::BlendMode::Add;
      tr->scale = {0.022f, 0.42f + 0.13f * Fract(seed * 0.23f), 0.02f};
      mr->customFlags.x = game::particle::shape::kWaterDrop;
      mr->color = {0.68f, 0.86f, 1.05f, strength * Smooth(0.0f, 0.08f, phase) * 0.65f};
      auto *impactMr = ctx.world.Get<components::MeshRenderer>(m_rainImpacts[local]);
      auto *impactTr = ctx.world.Get<components::Transform>(m_rainImpacts[local]);
      if (impactMr && impactTr) {
        const float life = std::clamp(impactAge, 0.0f, 1.0f);
        impactMr->isVisible = impactAge >= 0.0f && strength > 0.01f;
        impactTr->position = {tr->position.x, surface + 0.035f, tr->position.z};
        impactTr->rotation = {0.0f, 0.0f, 0.0f, 1.0f};
        float radius = 0.05f + life * 0.14f;
        float opacity = 0.35f;
        if (hitsWater) {
          radius = 0.10f + life * 0.42f;
          opacity = 0.70f;
        }

        impactTr->scale = {radius, 0.01f, radius};
        impactMr->color = {0.78f, 0.89f, 0.96f,
                           strength * (1.0f - life) * opacity};
      }
    } else if (isMist) {
      const float size = 1.8f + 2.0f * Fract(seed * 0.31f);
      tr->scale = {size * 1.8f, size, size};
      mr->customFlags = {game::particle::shape::kSoftCloud, 0.0f, 0.0f, 0.0f};
      mr->blendMode = components::BlendMode::Alpha;
      mr->color = {0.85f, 0.92f, 1.0f, strength * fade * 0.12f};
    } else if (isLeaf) {
      constexpr XMFLOAT4 colors[] = {{0.90f, 0.38f, 0.08f, 1.0f},
                                     {0.95f, 0.66f, 0.16f, 1.0f},
                                     {0.65f, 0.18f, 0.07f, 1.0f}};
      const float size = 0.16f + 0.12f * Fract(seed * 0.31f);
      tr->scale = {size * 1.35f, size, size};
      const XMVECTOR flutter = XMQuaternionRotationRollPitchYaw(
          0.65f * std::sin(t * 4.0f + seed), 0.0f,
          t * (1.4f + 0.35f * Fract(seed * 0.19f)) + seed * 1.7f);
      XMStoreFloat4(&tr->rotation, XMQuaternionMultiply(flutter, XMLoadFloat4(&rotation)));
      mr->customFlags = {game::particle::shape::kGrassBlade, 0.0f, 0.0f, 0.0f};
      mr->blendMode = components::BlendMode::Alpha;
      mr->twoSided = true;
      mr->color = colors[local % 3];
      mr->color.w = strength * fade * 0.90f;
    } else {
      mr->blendMode = components::BlendMode::Add;
      const float size = 0.035f + 0.035f * Fract(seed * 0.31f);
      tr->scale = {size, size, size};
      mr->customFlags = {game::particle::shape::kNone, game::particle::variant::kCrossStar, 0.0f, 0.0f};
      mr->color = {1.1f, 0.85f, 0.42f, strength * fade * 0.68f};
    }
  }
}

void TitleCinematicBiomes::Reset(core::GameContext &ctx) {
  if (auto *terrain = ctx.world.Get<components::MeshRenderer>(m_terrain))
    terrain->customFlags.y = 0.0f;
  for (const auto &[entity, color] : m_foliage) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(entity)) mr->color = color;
  }
  if (auto *sky = ctx.world.Get<components::Skybox>(m_skybox)) {
    sky->brightness = m_skyBrightness;
    sky->saturation = m_skySaturation;
    sky->tintColor = m_skyTint;
  }
  for (const auto entity : m_particles) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(entity)) mr->isVisible = false;
  }
  for (const auto entity : m_rainImpacts) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(entity)) mr->isVisible = false;
  }
}

} // namespace game::scenes::title_cinematic
