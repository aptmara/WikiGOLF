/**
 * @file GameJuiceSystem.cpp
 * @brief ゲームの演出効果（Game Juice）システム実装
*/

#include "GameJuiceSystem.h"
#include "GameJuiceVisualRules.h"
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

// Windowsマクロ対策
#include <windows.h> // 必要なら
#undef min
#undef max

namespace game::systems {

using namespace DirectX;
using namespace game::components;
using namespace juice_detail;

resources::MeshHandle JuiceAssets::MeshByName(std::string_view name) const {
  if (name == "builtin/quad")
    return quad;
  if (name == "builtin/cube")
    return cube;
  if (name == "builtin/rock")
    return rock;
  if (name == "builtin/cylinder")
    return cylinder;
  if (name == "builtin/sand_crater")
    return sandCrater;
  LOG_ERROR("GameJuice", "Mesh not loaded in JuiceAssets: {}", name);
  return {};
}

void GameJuiceSystem::Initialize(ecs::World &world,
                                 resources::ResourceManager &resource) {
  LOG_INFO("GameJuice", "Initializing Game Juice System...");

  // 実行時に使うメッシュとシェーダーを先に読み込んでおく
  m_assets.quad = resource.LoadMesh("builtin/quad");
  m_assets.cube = resource.LoadMesh("builtin/cube");
  m_assets.rock = resource.LoadMesh("builtin/rock");
  m_assets.cylinder = resource.LoadMesh("builtin/cylinder");
  m_assets.sandCrater = resource.LoadMesh("builtin/sand_crater");
  m_assets.particle = resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl",
                                          L"Assets/shaders/ParticlePS.hlsl");
  m_assets.basic = resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                       L"Assets/shaders/BasicPS.hlsl");

  // トレイルエンティティ作成
  CreateTrailEntities(world, resource);

  // インパクトパーティクルエンティティ作成
  CreateImpactParticleEntities(world, resource);

  // 環境パーティクルエンティティ作成
  CreateEnvironmentParticleEntities(world, resource);

  // マテリアル別の接地跡とボール周囲の表面反応
  CreateSurfaceEffectEntities(world, resource);

  // リップルエフェクト
  CreateRippleEntities(world, resource);

  m_pendingEffects.clear();

  // FOV初期化
  m_baseFov = 60.0f;
  m_currentFov = m_baseFov;
  m_targetFov = m_baseFov;

  LOG_INFO("GameJuice", "Game Juice System initialized.");
}

void GameJuiceSystem::Shutdown(ecs::World &world) {
  m_entityOwner.DestroyAll(world);
  m_trailEntities.clear();
  m_trailCoreEntities.clear();
  m_trailPositions.clear();
  m_trailBaseColors.clear();
  m_impactParticles.clear();
  m_envParticles.clear();
  m_surfaceMarks.clear();
  m_ripples.clear();
  m_pendingEffects.clear();
  m_surfaceCollarEntity = UINT32_MAX;
  m_hasLastTrailTargetPosition = false;
}

void GameJuiceSystem::Update(float dt, ecs::Entity cameraEntity,
                             ecs::Entity targetEntity, JuiceCameras cameras,
                             JuiceParticles particles, JuiceBall ball,
                             JuiceTerrains terrains,
                             const components::GolfGameState *state) {
  // 前フレーム以降に予約された演出の粒子を出す
  SpawnPendingEffects(particles, terrains);

  // カメラシェイク更新
  UpdateCameraShake(dt, cameraEntity, cameras);

  // FOV更新
  UpdateFov(dt, cameraEntity, cameras);

  // トレイル更新
  UpdateTrail(dt, targetEntity, particles, ball, state);

  // インパクトパーティクル更新
  UpdateImpactParticles(dt, particles);

  // 環境パーティクル更新
  EmitEnvironmentParticles(dt, targetEntity, particles, ball, state);
  UpdateEnvironmentParticles(dt, particles, terrains);
  UpdateSurfaceEffects(dt, targetEntity, particles, ball, terrains, state);

  // リップル更新
  UpdateRipples(dt, particles);
}

void UpdateEffects(GameJuiceSystem &juice, float dt, ecs::Entity cameraEntity,
                   ecs::Entity targetEntity, JuiceCameras cameras,
                   JuiceParticles particles, JuiceBall ball,
                   JuiceTerrains terrains,
                   const components::GolfGameState *state) {
  juice.Update(dt, cameraEntity, targetEntity, cameras, particles, ball,
               terrains, state);
}

void SpawnPendingEffects(GameJuiceSystem &juice, JuiceParticles particles,
                         JuiceTerrains terrains) {
  juice.SpawnPendingEffects(particles, terrains);
}

void GameJuiceSystem::SpawnPendingEffects(JuiceParticles particles,
                                          JuiceTerrains terrains) {
  // 出している最中に Trigger* が呼ばれても壊れないよう、取り出してから回す
  std::vector<PendingEffect> pending;
  pending.swap(m_pendingEffects);
  for (const auto &e : pending) {
    switch (e.kind) {
    case PendingEffect::Kind::Impact:
      SpawnImpactEffect(particles, e.position, e.power, e.judge);
      break;
    case PendingEffect::Kind::Material:
      SpawnMaterialEffect(particles, terrains, e.position, e.material, e.power);
      break;
    case PendingEffect::Kind::Ripple:
      SpawnRippleEffect(particles, terrains, e.position, e.radius, e.power, e.material);
      break;
    case PendingEffect::Kind::Confetti:
      SpawnConfetti(particles, e.position, e.power);
      break;
    }
  }
}

// =============================================================================
// タイムコントロール
// =============================================================================

void GameJuiceSystem::TriggerHitStop(float duration, float timeScale) {
  m_hitStopDuration = std::max(0.0f, duration);
  m_hitStopTimer = m_hitStopDuration;
  m_hitStopScale = std::clamp(timeScale, 0.0f, 1.0f);
}

void GameJuiceSystem::TriggerSlowMotion(float duration, float scale) {
  m_slowMoDuration = std::max(0.0f, duration);
  m_slowMoTimer = std::max(m_slowMoTimer, m_slowMoDuration);
  m_slowMoScale = std::clamp(scale, 0.05f, 1.0f);
}

float GameJuiceSystem::ConsumeTimeScale(float unscaledDt) {
  // ヒットストップ優先
  float activeScale = 1.0f;
  if (m_hitStopTimer > 0.0f) {
    m_hitStopTimer = std::max(0.0f, m_hitStopTimer - unscaledDt);
    activeScale = m_hitStopScale;
  }

  if (m_slowMoTimer > 0.0f && m_slowMoDuration > 0.0f) {
    m_slowMoTimer = std::max(0.0f, m_slowMoTimer - unscaledDt);
    float progress = 1.0f - (m_slowMoTimer / m_slowMoDuration);
    float easeOut = 1.0f - std::pow(std::clamp(progress, 0.0f, 1.0f), 2.0f);
    float slowScale = m_slowMoScale + (1.0f - m_slowMoScale) * easeOut;
    activeScale = std::min(activeScale, slowScale);
  }

  m_timeScale = std::clamp(activeScale, 0.0f, 1.0f);
  return m_timeScale;
}

// =============================================================================
// カメラシェイク
// =============================================================================

void GameJuiceSystem::TriggerCameraShake(float intensity, float duration) {
  m_shakeIntensity = intensity;
  m_shakeDuration = duration;
  m_shakeTimer = 0.0f;
  LOG_DEBUG("GameJuice",
            "Camera shake triggered: intensity={:.2f}, duration={:.2f}",
            intensity, duration);
}

void GameJuiceSystem::UpdateCameraShake(float dt, ecs::Entity cameraEntity,
                                        JuiceCameras cameras) {
  if (m_shakeDuration <= 0.0f)
    return;

  auto *camT = cameras.Get<Transform>(cameraEntity);
  if (!camT)
    return;

  m_shakeTimer += dt;
  m_shakeDuration -= dt;

  if (m_shakeDuration <= 0.0f) {
    m_shakeDuration = 0.0f;
    m_shakeIntensity = 0.0f;
    return;
  }

  // 減衰計算（時間とともに弱くなる）
  float decay = m_shakeDuration / (m_shakeDuration + dt * 2.0f);
  float currentIntensity = m_shakeIntensity * decay;

  // Perlinノイズ風に複数周波数を重ね合わせ
  float t = m_shakeTimer;
  float offsetX = std::sin(t * m_shakeFrequency) * 0.5f +
                  std::sin(t * m_shakeFrequency * 2.3f) * 0.3f +
                  std::sin(t * m_shakeFrequency * 5.7f) * 0.2f;
  float offsetY = std::cos(t * m_shakeFrequency * 1.1f) * 0.5f +
                  std::cos(t * m_shakeFrequency * 3.1f) * 0.3f +
                  std::cos(t * m_shakeFrequency * 4.3f) * 0.2f;

  // カメラ位置にオフセット適用（一時的）
  camT->position.x += offsetX * currentIntensity;
  camT->position.y += offsetY * currentIntensity * 0.5f; // Y方向は控えめ
}

// =============================================================================
// FOV変化
// =============================================================================

void GameJuiceSystem::SetTargetFov(float fov) {
  m_targetFov = std::clamp(fov, 30.0f, 120.0f);
}

void GameJuiceSystem::ResetFov() { m_targetFov = m_baseFov; }

void GameJuiceSystem::UpdateFov(float dt, ecs::Entity cameraEntity,
                                JuiceCameras cameras) {
  // 滑らかに補間
  float speed = 8.0f;
  float punchOffset = UpdateFovPunch(dt);
  float desiredFov = m_targetFov - punchOffset;
  m_currentFov += (desiredFov - m_currentFov) * speed * dt;

  auto *cam = cameras.Get<Camera>(cameraEntity);
  if (cam) {
    cam->fov = XMConvertToRadians(m_currentFov);
  }
}

float GameJuiceSystem::UpdateFovPunch(float dt) {
  if (m_fovPunchTimer <= 0.0f || m_fovPunchDuration <= 0.0f ||
      m_fovPunchStrength <= 0.0f) {
    m_fovPunchTimer = 0.0f;
    return 0.0f;
  }

  m_fovPunchTimer = std::max(0.0f, m_fovPunchTimer - dt);
  float progress = 1.0f - (m_fovPunchTimer / m_fovPunchDuration);
  float eased = std::sin(std::clamp(progress, 0.0f, 1.0f) * XM_PI);
  return m_fovPunchStrength * eased;
}

// =============================================================================
// トレイル
// =============================================================================



} // namespace game::systems
