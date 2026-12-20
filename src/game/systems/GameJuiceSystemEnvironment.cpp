/**
 * @file GameJuiceSystemEnvironment.cpp
 * @brief Game Juiceの責務別実装です。
*/

#include "GameJuiceSystem.h"
#include "GameJuiceSystemEnvironmentProfiles.h"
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

namespace {

namespace shape = game::particle::shape;
namespace variant = game::particle::variant;
using env_particle::EnvBurstProfile;
using env_particle::EnvEmitProfile;
using env_particle::EnvParticleLook;
using env_particle::EnvSandBurstVariant;

/** @brief 粒の描画に使うシェーダー */
struct EnvShaders {
  resources::ShaderHandle particle; ///< 霧・粉・煙や板状の粒（Particle）
  resources::ShaderHandle basic;    ///< 立体の欠片（Basic）
};

/** @brief 設定を書き込む粒 1 個ぶんの参照 */
struct EnvParticleTarget {
  EnvironmentParticle &p;
  Transform &t;
  MeshRenderer &mr;
};

EnvShaders LoadEnvShaders(core::GameContext &ctx) {
  return {ctx.resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl",
                                  L"Assets/shaders/ParticlePS.hlsl"),
          ctx.resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                  L"Assets/shaders/BasicPS.hlsl")};
}

/** @brief 各軸 -0.5〜0.5 の乱数 × 幅の回転速度を返す（幅がすべて 0 なら乱数を引かない）*/
XMFLOAT3 RandomSpin(const XMFLOAT3 &width) {
  if (width.x == 0.0f && width.y == 0.0f && width.z == 0.0f) {
    return {0.0f, 0.0f, 0.0f};
  }
  return {RandCentered() * width.x, RandCentered() * width.y,
          RandCentered() * width.z};
}

/**
 * @brief 表の 1 種類ぶんを粒へ書き込む（種類・メッシュ・描画設定・色・大きさ・寿命）
 * @details 乱数は 色 → 大きさ → 寿命 の順に引く。
 * @param input 大きさ・寿命の「入力」（着地では strength、転がりでは speed01）
 * @param variantFlag customFlags.y に入れる形ごとの値
*/
void ApplyEnvParticleLook(core::GameContext &ctx, const EnvShaders &shaders,
                          const EnvParticleLook &look, float input,
                          float variantFlag, EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;

  const float colorRand =
      look.colorRandWidth > 0.0f ? Rand01() * look.colorRandWidth : 0.0f;

  p.kind = look.kind;
  mr.mesh = ctx.resource.LoadMesh(look.meshName);
  mr.shader = look.usesParticleShader ? shaders.particle : shaders.basic;
  mr.isTransparent = look.blendMode != BlendMode::Opaque;
  mr.blendMode = look.blendMode;
  mr.customFlags = {look.shapeId, variantFlag, 0.0f, 0.0f};
  p.baseColor = {look.color.x + look.colorRandWeight.x * colorRand,
                 look.color.y + look.colorRandWeight.y * colorRand,
                 look.color.z + look.colorRandWeight.z * colorRand,
                 look.color.w};
  p.baseScale = look.scale.Eval(input);
  p.lifetime = look.lifetime.Eval(input);
  target.t.scale = {p.baseScale * look.scaleRatio.x,
                    p.baseScale * look.scaleRatio.y,
                    p.baseScale * look.scaleRatio.z};
  p.maxLifetime = p.lifetime;
  mr.color = p.baseColor;
}

// ---------------------------------------------------------------------------
// 着地（TriggerMaterialEffect）
// ---------------------------------------------------------------------------

/** @brief 材質ごとの粒の数（衝撃の強さに応じて増え、上限は 60）*/
int ComputeBurstCount(TerrainMaterial material, float strength) {
  int base = 34;
  switch (material) {
  case TerrainMaterial::Bunker:
  case TerrainMaterial::Rough:
  case TerrainMaterial::Ice:
  case TerrainMaterial::Stone:
    base = 36;
    break;
  case TerrainMaterial::Water:
  case TerrainMaterial::Lava:
    base = 38;
    break;
  case TerrainMaterial::None:
    return 0;
  default:
    break;
  }
  return std::clamp(base + static_cast<int>(strength * 24.0f), 0, 60);
}

/** @brief 着地跡の大きさ・寿命・色 */
struct SurfaceMarkStyle {
  float scale;
  float lifetime;
  XMFLOAT4 color;
};

SurfaceMarkStyle ComputeSurfaceMarkStyle(TerrainMaterial material,
                                         float strength) {
  float markScale = 0.20f + strength * 0.24f;
  float markLifetime = 1.35f + strength * 0.95f;
  XMFLOAT4 markColor = {0.12f, 0.42f, 0.07f, 0.38f};
  switch (material) {
  case TerrainMaterial::Rough:
    markScale *= 1.24f;
    markLifetime += 0.40f;
    markColor = {0.06f, 0.24f, 0.035f, 0.46f};
    break;
  case TerrainMaterial::Bunker:
    markScale = 0.17f + strength * 0.18f;
    markLifetime = 1.15f + strength * 0.80f;
    markColor = {1.02f, 0.89f, 0.62f, 0.24f};
    break;
  case TerrainMaterial::Green:
    markScale *= 0.92f;
    markColor = {0.18f, 0.64f, 0.11f, 0.34f};
    break;
  case TerrainMaterial::Ice:
    markScale *= 1.35f;
    markLifetime += 0.55f;
    markColor = {0.56f, 1.30f, 1.72f, 0.72f};
    break;
  case TerrainMaterial::Stone:
    markScale *= 1.18f;
    markLifetime += 0.70f;
    markColor = {0.28f, 0.26f, 0.24f, 0.48f};
    break;
  case TerrainMaterial::Water:
    markScale *= 1.62f;
    markLifetime *= 0.72f;
    markColor = {0.22f, 0.90f, 1.62f, 0.76f};
    break;
  case TerrainMaterial::Lava:
    markScale *= 1.48f;
    markLifetime += 1.10f;
    markColor = {1.72f, 0.28f, 0.018f, 0.78f};
    break;
  default:
    break;
  }
  return {markScale, markLifetime, markColor};
}

/** @brief 着地で起こすカメラの揺れ（強さが 0 なら揺らさない）*/
struct MaterialShake {
  float intensity;
  float duration;
};

MaterialShake ComputeMaterialShake(TerrainMaterial material, float strength) {
  if (material == TerrainMaterial::Bunker) {
    return {0.035f + strength * 0.065f, 0.12f + strength * 0.12f};
  }
  float shakeIntensity = 0.035f + strength * 0.060f;
  float shakeDuration = 0.12f + strength * 0.12f;
  switch (material) {
  case TerrainMaterial::Rough:
    shakeIntensity = 0.045f + strength * 0.075f;
    break;
  case TerrainMaterial::Ice:
    shakeIntensity = 0.060f + strength * 0.090f;
    shakeDuration += 0.04f;
    break;
  case TerrainMaterial::Stone:
    shakeIntensity = 0.075f + strength * 0.115f;
    shakeDuration += 0.05f;
    break;
  case TerrainMaterial::Water:
    shakeIntensity = 0.050f + strength * 0.080f;
    shakeDuration += 0.03f;
    break;
  case TerrainMaterial::Lava:
    shakeIntensity = 0.070f + strength * 0.105f;
    shakeDuration += 0.06f;
    break;
  case TerrainMaterial::None:
    shakeIntensity = 0.0f;
    break;
  default:
    break;
  }
  return {shakeIntensity, shakeDuration};
}

/** @brief 氷・石・水・溶岩の粒（表の soft / hard を k の周期で振り分ける）*/
void SetupBurstFromProfile(core::GameContext &ctx, const EnvShaders &shaders,
                           const EnvBurstProfile &profile, int k,
                           float strength, float angle,
                           EnvParticleTarget &target) {
  const bool soft = (k % profile.softEvery) == 0;
  const EnvParticleLook &look = soft ? profile.soft : profile.hard;
  ApplyEnvParticleLook(ctx, shaders, look, strength, variant::kDefault, target);

  const float radial = profile.radial.Eval(strength);
  target.p.velocity = {std::cos(angle) * radial, look.velocityY.Eval(strength),
                       std::sin(angle) * radial};
  target.p.angularVelocity = RandomSpin(profile.spin);
}

/** @brief バンカーの砂（砂煙・塊・砂粒）*/
void SetupSandBurst(core::GameContext &ctx, const EnvShaders &shaders, int k,
                    float strength, float angle, EnvParticleTarget &target) {
  const bool makeDust = (k % 4) == 0;
  const bool makeClump = !makeDust && (k % 5) == 0;
  const float radialSpeed =
      (1.2f + strength * 4.8f) * (0.55f + Rand01() * 0.75f);

  const EnvSandBurstVariant &sand =
      makeDust ? env_particle::kBurstSandDust
               : (makeClump ? env_particle::kBurstSandClump
                            : env_particle::kBurstSandGrain);
  // 最初の砂煙だけ芯を濃くする
  const float variantFlag =
      (makeDust && k == 0) ? variant::kDenseCore : variant::kDefault;
  ApplyEnvParticleLook(ctx, shaders, sand.look, strength, variantFlag, target);

  EnvironmentParticle &p = target.p;
  p.velocity = {std::cos(angle) * radialSpeed * sand.horizontalSpeedRatio,
                sand.look.velocityY.Eval(strength),
                std::sin(angle) * radialSpeed * sand.horizontalSpeedRatio};
  p.angularVelocity = RandomSpin(sand.spin);
  if (sand.look.kind == EnvironmentParticleKind::SandGrain) {
    // 砂粒だけは軸ごとに大きさをばらつかせる
    target.t.scale = {p.baseScale * (0.65f + Rand01()),
                      p.baseScale * (0.45f + Rand01() * 0.8f),
                      p.baseScale * (0.65f + Rand01())};
  }
}

/** @brief 芝（ラフ・フェアウェイ・グリーン）の葉。材質ごとに色と大きさの式が違う */
void SetupGrassBurst(core::GameContext &ctx, const EnvShaders &shaders,
                     TerrainMaterial material, float strength,
                     EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;

  p.kind = EnvironmentParticleKind::GrassClip;
  mr.mesh = ctx.resource.LoadMesh("builtin/quad");
  mr.shader = shaders.particle;
  mr.isTransparent = true;
  mr.blendMode = BlendMode::Alpha;
  mr.customFlags.x = shape::kGrassBlade;
  mr.customFlags.y = variant::kDefault;

  if (material == TerrainMaterial::Rough) {
    const float leafTone = Rand01() * 0.10f;
    p.baseColor = {0.08f + leafTone * 0.25f, 0.28f + leafTone, 0.055f, 1.0f};
    p.baseScale = (0.075f + strength * 0.105f) * (0.72f + Rand01() * 0.65f);
    p.lifetime = 0.72f + Rand01() * 0.48f;
  } else if (material == TerrainMaterial::Green) {
    p.baseColor = {0.22f, 0.72f + Rand01() * 0.12f, 0.19f, 0.88f};
    p.baseScale = 0.026f + strength * 0.038f;
    p.lifetime = 0.38f + Rand01() * 0.25f;
  } else {
    p.baseColor = {0.18f + Rand01() * 0.08f, 0.50f + Rand01() * 0.12f, 0.11f,
                   0.96f};
    p.baseScale = 0.048f + strength * 0.072f;
    p.lifetime = 0.50f + Rand01() * 0.34f;
  }
  p.maxLifetime = p.lifetime;
  mr.color = p.baseColor;

  const float bladeLength = material == TerrainMaterial::Rough ? 2.8f : 1.8f;
  target.t.scale = {p.baseScale * bladeLength, p.baseScale * 0.10f,
                    p.baseScale * (0.72f + Rand01() * 0.52f)};

  constexpr float kSpinScale = 45.0f;
  p.angularVelocity.x = RandCentered() * kSpinScale;
  p.angularVelocity.y = RandCentered() * kSpinScale;
  p.angularVelocity.z = RandCentered() * kSpinScale;
}

/** @brief 材質なし・未対応の材質の粒（灰色の小さな立方体）*/
void SetupDebrisBurst(core::GameContext &ctx, const EnvShaders &shaders,
                      float strength, EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;

  p.kind = EnvironmentParticleKind::GenericDebris;
  mr.mesh = ctx.resource.LoadMesh("builtin/cube");
  mr.shader = shaders.basic;
  mr.isTransparent = false;
  mr.blendMode = BlendMode::Opaque;
  p.baseColor = {0.5f, 0.5f, 0.5f, 1.0f};
  mr.color = p.baseColor;
  mr.customFlags.x = shape::kNone;
  mr.customFlags.y = variant::kDefault;
  p.baseScale = 0.05f + strength * 0.1f;
  target.t.scale = {p.baseScale, p.baseScale, p.baseScale};
  p.maxLifetime = p.lifetime;
}

/** @brief 材質に応じた粒の設定を振り分ける */
void SetupBurstParticle(core::GameContext &ctx, const EnvShaders &shaders,
                        TerrainMaterial material, int k, float strength,
                        float angle, EnvParticleTarget &target) {
  switch (material) {
  case TerrainMaterial::Bunker:
    SetupSandBurst(ctx, shaders, k, strength, angle, target);
    break;
  case TerrainMaterial::Rough:
  case TerrainMaterial::Fairway:
  case TerrainMaterial::Green:
    SetupGrassBurst(ctx, shaders, material, strength, target);
    break;
  case TerrainMaterial::Ice:
    SetupBurstFromProfile(ctx, shaders, env_particle::kBurstIce, k, strength,
                          angle, target);
    break;
  case TerrainMaterial::Stone:
    SetupBurstFromProfile(ctx, shaders, env_particle::kBurstStone, k, strength,
                          angle, target);
    break;
  case TerrainMaterial::Water:
    SetupBurstFromProfile(ctx, shaders, env_particle::kBurstWater, k, strength,
                          angle, target);
    break;
  case TerrainMaterial::Lava:
    SetupBurstFromProfile(ctx, shaders, env_particle::kBurstLava, k, strength,
                          angle, target);
    break;
  case TerrainMaterial::None:
  default:
    SetupDebrisBurst(ctx, shaders, strength, target);
    break;
  }
}

/** @brief バンカー以外の着地粒を、大きく・速く・長く・明るくする */
void BoostBurstParticle(EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  target.t.scale.x *= 1.30f;
  target.t.scale.y *= 1.30f;
  target.t.scale.z *= 1.30f;
  p.baseScale *= 1.30f;
  p.velocity.x *= 1.16f;
  p.velocity.y *= 1.24f;
  p.velocity.z *= 1.16f;
  p.lifetime *= 1.18f;
  p.maxLifetime = p.lifetime;
  p.baseColor.x *= 1.12f;
  p.baseColor.y *= 1.12f;
  p.baseColor.z *= 1.12f;
  target.mr.color = p.baseColor;
}

// ---------------------------------------------------------------------------
// 転がり（EmitEnvironmentParticles）
// ---------------------------------------------------------------------------

/** @brief 材質ごとの 1 回の放出数 */
int ComputeEmitCount(TerrainMaterial material, float ballSpeed,
                     float speed01) {
  switch (material) {
  case TerrainMaterial::Bunker:
  case TerrainMaterial::Ice:
    return 6 + static_cast<int>(speed01 * 8.0f);
  case TerrainMaterial::Rough:
  case TerrainMaterial::Fairway:
    return 5 + static_cast<int>(speed01 * 8.0f);
  case TerrainMaterial::Green:
  case TerrainMaterial::Stone:
    return ballSpeed > 0.75f ? 5 + static_cast<int>(speed01 * 7.0f) : 0;
  case TerrainMaterial::Water:
  case TerrainMaterial::Lava:
    return 7 + static_cast<int>(speed01 * 8.0f);
  default:
    return 0;
  }
}

/** @brief 氷・石・水・溶岩の粒（表の soft / hard のどちらかを使う）*/
void SetupEmitFromProfile(core::GameContext &ctx, const EnvShaders &shaders,
                          const EnvEmitProfile &profile, bool useSoft,
                          float speed01, const RigidBody *body,
                          EnvParticleTarget &target) {
  const EnvParticleLook &look = useSoft ? profile.soft : profile.hard;
  ApplyEnvParticleLook(ctx, shaders, look, speed01, variant::kDefault, target);

  const float side = RandCentered() * profile.side.Eval(speed01);
  const float sideZ = profile.sideZSign * side;
  const float velocityY = look.velocityY.Eval(speed01);
  // ボールの進行方向の後ろへ引きずる
  const float velocityX =
      body ? -body->velocity.x * profile.bodyDrag + side : side;
  const float velocityZ =
      body ? -body->velocity.z * profile.bodyDrag + sideZ : sideZ;
  target.p.velocity = {velocityX, velocityY, velocityZ};
  target.p.angularVelocity = RandomSpin(profile.spin);
}

/** @brief ラフ・フェアウェイの芝片。進行方向の後方へ巻き上げる */
void SetupGrassEmit(core::GameContext &ctx, const EnvShaders &shaders,
                    TerrainMaterial material, float speed01,
                    const RigidBody *body, EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;
  Transform &t = target.t;

  p.kind = EnvironmentParticleKind::GrassClip;
  mr.mesh = ctx.resource.LoadMesh("builtin/quad");
  mr.shader = shaders.particle;
  mr.customFlags.x = shape::kGrassBlade;
  mr.customFlags.y = variant::kDefault;
  if (material == TerrainMaterial::Rough) {
    p.baseColor = {0.08f, 0.34f + Rand01() * 0.08f, 0.08f, 1.0f};
  } else {
    p.baseColor = {0.22f, 0.56f + Rand01() * 0.14f, 0.14f, 1.0f};
  }
  mr.color = p.baseColor;
  p.baseScale = 0.055f + Rand01() * 0.055f + speed01 * 0.025f;
  const float sizeJitter = 0.65f + Rand01() * 0.75f;
  p.baseScale *= sizeJitter;
  // 板状にする
  t.scale = {p.baseScale * (2.2f + Rand01() * 0.7f), p.baseScale * 0.16f,
             p.baseScale * (1.3f + Rand01() * 0.5f)};

  const float angle = Rand01() * XM_2PI;
  const float speed = 1.1f + Rand01() * 2.0f + speed01 * 1.4f;
  const float trailX =
      body ? -body->velocity.x * (0.06f + speed01 * 0.05f) : 0.0f;
  const float trailZ =
      body ? -body->velocity.z * (0.06f + speed01 * 0.05f) : 0.0f;
  p.velocity.x = trailX + std::cos(angle) * speed;
  p.velocity.y = 0.8f + Rand01() * 1.6f + speed01 * 0.6f;
  p.velocity.z = trailZ + std::sin(angle) * speed;

  const float angScale = 38.0f + speed01 * 18.0f;
  p.angularVelocity.x = RandCentered() * angScale;
  p.angularVelocity.y = RandCentered() * angScale;
  p.angularVelocity.z = RandCentered() * angScale;
}

/** @brief グリーンの削れ粉。細かい葉を控えめに出す */
void SetupGreenEmit(core::GameContext &ctx, const EnvShaders &shaders,
                    float speed01, EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;
  Transform &t = target.t;

  p.kind = EnvironmentParticleKind::GrassClip;
  mr.mesh = ctx.resource.LoadMesh("builtin/quad");
  mr.shader = shaders.particle;
  p.baseColor = {0.28f, 0.72f, 0.26f, 0.95f};
  mr.color = p.baseColor;
  mr.customFlags.x = shape::kGrassBlade;
  mr.customFlags.y = variant::kDefault;
  p.baseScale = 0.035f + Rand01() * 0.025f;
  t.scale = {p.baseScale * 2.0f, p.baseScale * 0.12f, p.baseScale * 1.4f};

  const float angle = Rand01() * XM_2PI;
  const float speed = 1.2f + Rand01() * 1.5f + speed01;
  p.velocity.x = std::cos(angle) * speed;
  p.velocity.y = 0.35f + Rand01() * 0.55f;
  p.velocity.z = std::sin(angle) * speed;

  constexpr float kSpinScale = 24.0f;
  p.angularVelocity.x = RandCentered() * kSpinScale;
  p.angularVelocity.y = RandCentered() * kSpinScale;
  p.angularVelocity.z = RandCentered() * kSpinScale;
}

/** @brief バンカーの砂煙。ボールの進行方向の後ろへ流れる */
void SetupSandDustEmit(core::GameContext &ctx, const EnvShaders &shaders,
                       float speed01, const RigidBody *body,
                       EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;

  p.kind = EnvironmentParticleKind::SandDust;
  mr.mesh = ctx.resource.LoadMesh("builtin/quad");
  mr.shader = shaders.particle;
  mr.isTransparent = true;
  mr.blendMode = BlendMode::Alpha;
  mr.customFlags = {shape::kSoftCloud, variant::kDenseCore, 0.0f, 0.0f};
  const float warmth = Rand01() * 0.08f;
  p.baseColor = {1.02f + warmth, 0.81f + warmth * 0.7f,
                 0.46f + warmth * 0.4f, 0.92f};
  p.baseScale = 0.14f + Rand01() * 0.12f + speed01 * 0.10f;
  target.t.scale = {p.baseScale, p.baseScale * 0.7f, p.baseScale};
  p.lifetime = 0.72f + Rand01() * 0.45f + speed01 * 0.45f;

  XMVECTOR v = XMVectorZero();
  if (body) {
    v = XMLoadFloat3(&body->velocity);
  }
  v = XMVectorScale(v, -0.10f - speed01 * 0.10f);
  XMStoreFloat3(&p.velocity, v);
  p.velocity.x += RandCentered() * (0.5f + speed01 * 0.5f);
  p.velocity.y = 0.28f + Rand01() * 0.55f + speed01 * 0.35f;
  p.velocity.z += RandCentered() * (0.5f + speed01 * 0.5f);
  p.angularVelocity = {0, 0, 0};
}

/** @brief バンカーの砂粒・砂の塊。四方へ弾ける */
void SetupSandGrainEmit(core::GameContext &ctx, const EnvShaders &shaders,
                        bool makeClump, float speed01,
                        EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  MeshRenderer &mr = target.mr;

  p.kind = makeClump ? EnvironmentParticleKind::SandClump
                     : EnvironmentParticleKind::SandGrain;
  mr.mesh = ctx.resource.LoadMesh(makeClump ? "builtin/rock" : "builtin/cube");
  mr.shader = shaders.basic;
  mr.isTransparent = false;
  mr.blendMode = BlendMode::Opaque;
  mr.customFlags = {shape::kNone, variant::kDefault, 0.0f, 0.0f};
  p.baseColor = {1.02f, 0.79f, 0.44f, 1.0f};
  p.baseScale = 0.014f + speed01 * 0.016f;
  float scaleX = 0.7f;
  float scaleY = 0.5f;
  if (makeClump) {
    p.baseColor = {0.86f, 0.64f, 0.35f, 1.0f};
    p.baseScale = 0.040f + speed01 * 0.035f;
    scaleX = 1.4f;
    scaleY = 0.8f;
  }
  target.t.scale = {p.baseScale * scaleX, p.baseScale * scaleY, p.baseScale};
  const float angle = Rand01() * XM_2PI;
  const float scatter = 0.8f + speed01 * 3.4f;
  p.velocity = {std::cos(angle) * scatter,
                0.55f + Rand01() * 1.25f + speed01 * 1.4f,
                std::sin(angle) * scatter};
  p.angularVelocity = {RandCentered() * 32.0f, RandCentered() * 40.0f,
                       RandCentered() * 32.0f};
  p.lifetime = 0.42f + Rand01() * 0.38f;
}

/** @brief バンカーの粒（砂煙・砂の塊・砂粒）*/
void SetupSandEmit(core::GameContext &ctx, const EnvShaders &shaders, int k,
                   float speed01, const RigidBody *body,
                   EnvParticleTarget &target) {
  const bool makeDust = (k % 3) == 0;
  const bool makeClump = !makeDust && speed01 > 0.35f && (k % 5) == 0;
  if (makeDust) {
    SetupSandDustEmit(ctx, shaders, speed01, body, target);
  } else {
    SetupSandGrainEmit(ctx, shaders, makeClump, speed01, target);
  }
  target.p.maxLifetime = target.p.lifetime;
  target.mr.color = target.p.baseColor;
}

/** @brief 材質に応じた転がりの粒の設定を振り分ける。未対応の材質は粒を消す */
void SetupEmitParticle(core::GameContext &ctx, const EnvShaders &shaders,
                       TerrainMaterial material, int k, float speed01,
                       const RigidBody *body, EnvParticleTarget &target) {
  switch (material) {
  case TerrainMaterial::Bunker:
    SetupSandEmit(ctx, shaders, k, speed01, body, target);
    break;
  case TerrainMaterial::Rough:
  case TerrainMaterial::Fairway:
    SetupGrassEmit(ctx, shaders, material, speed01, body, target);
    break;
  case TerrainMaterial::Green:
    SetupGreenEmit(ctx, shaders, speed01, target);
    break;
  case TerrainMaterial::Ice:
    SetupEmitFromProfile(ctx, shaders, env_particle::kEmitIce, (k % 3) == 0,
                         speed01, body, target);
    break;
  case TerrainMaterial::Stone:
    SetupEmitFromProfile(ctx, shaders, env_particle::kEmitStone,
                         speed01 < 0.45f || (k % 3) == 0, speed01, body,
                         target);
    break;
  case TerrainMaterial::Water:
    SetupEmitFromProfile(ctx, shaders, env_particle::kEmitWater, (k % 3) == 0,
                         speed01, body, target);
    break;
  case TerrainMaterial::Lava:
    SetupEmitFromProfile(ctx, shaders, env_particle::kEmitLava, (k % 3) == 0,
                         speed01, body, target);
    break;
  default:
    target.mr.isVisible = false;
    target.p.lifetime = 0;
    break;
  }
}

/** @brief バンカー以外の転がり粒を、大きく・速く・長く・明るくする */
void BoostEmitParticle(EnvParticleTarget &target) {
  EnvironmentParticle &p = target.p;
  target.t.scale.x *= 1.22f;
  target.t.scale.y *= 1.22f;
  target.t.scale.z *= 1.22f;
  p.baseScale *= 1.22f;
  p.velocity.x *= 1.12f;
  p.velocity.y *= 1.16f;
  p.velocity.z *= 1.12f;
  p.lifetime *= 1.15f;
  p.maxLifetime = p.lifetime;
  p.baseColor.x *= 1.10f;
  p.baseColor.y *= 1.10f;
  p.baseColor.z *= 1.10f;
  target.mr.color = p.baseColor;
}

} // namespace

void GameJuiceSystem::TriggerMaterialEffect(
    const DirectX::XMFLOAT3 &position,
    game::components::TerrainMaterial material, float strength) {
  // シェイクはその場で効かせる（接地跡と粒子の配置は次の Update の頭）
  const MaterialShake shake = ComputeMaterialShake(material, strength);
  if (shake.intensity > 0.0f) {
    TriggerCameraShake(shake.intensity, shake.duration);
  }

  PendingEffect pending;
  pending.kind = PendingEffect::Kind::Material;
  pending.position = position;
  pending.power = strength;
  pending.material = material;
  m_pendingEffects.push_back(pending);
}

void GameJuiceSystem::SpawnMaterialEffect(
    core::GameContext &ctx, const DirectX::XMFLOAT3 &position,
    game::components::TerrainMaterial material, float strength) {
  const auto surface = SampleEffectSurface(FindEffectTerrain(ctx), position);
  const auto surfaceRotation = SurfaceRotation(surface.normal);
  const bool isBunker = material == TerrainMaterial::Bunker;
  const int count = ComputeBurstCount(material, strength);
  const EnvShaders shaders = LoadEnvShaders(ctx);

  if (material != TerrainMaterial::None) {
    const SurfaceMarkStyle mark = ComputeSurfaceMarkStyle(material, strength);
    SpawnSurfaceMark(ctx, position, material, mark.scale, mark.lifetime,
                     mark.color);
  }

  for (int k = 0; k < count; ++k) {
    auto &p = m_envParticles[m_envWriteIndex];
    m_envWriteIndex = (m_envWriteIndex + 1) % kEnvParticleCount;

    p.lifetime = 0.5f + Rand01() * 0.5f;
    p.maxLifetime = p.lifetime;
    p.groundHeight = surface.position.y;

    auto *t = ctx.world.Get<Transform>(p.entity);
    auto *mr = ctx.world.Get<MeshRenderer>(p.entity);
    if (!t || !mr) {
      continue;
    }

    t->position = surface.position;
    t->position.y += isBunker ? 0.012f : 0.01f;

    mr->isVisible = true;
    mr->customFlags = {shape::kNone, variant::kDefault, 0.0f, 0.0f};

    // 材質別の設定が上書きしない粒（芝）はこの初速のまま飛ぶ
    const float speed = strength * 5.0f * (0.8f + Rand01() * 0.4f);
    const float angle = Rand01() * XM_2PI;
    const float upBias = 0.5f + Rand01() * 0.5f;

    p.velocity.x = std::cos(angle) * speed * 0.5f;
    p.velocity.y = speed * upBias;
    p.velocity.z = std::sin(angle) * speed * 0.5f;

    EnvParticleTarget target{p, *t, *mr};
    SetupBurstParticle(ctx, shaders, material, k, strength, angle, target);

    XMStoreFloat3(&p.velocity, XMVector3Rotate(
        XMLoadFloat3(&p.velocity), XMLoadFloat4(&surfaceRotation)));

    if (!isBunker && material != TerrainMaterial::None) {
      BoostBurstParticle(target);
    }
  }
}

void GameJuiceSystem::CreateEnvironmentParticleEntities(
    core::GameContext &ctx) {
  m_envParticles.clear();
  m_envParticles.resize(kEnvParticleCount);

  for (int i = 0; i < kEnvParticleCount; ++i) {
    auto e = m_entityOwner.Create(ctx.world);

    auto &t = ctx.world.Add<Transform>(e);
    t.position = {0, -100, 0};
    t.scale = {0.1f, 0.1f, 0.1f};

    auto &mr = ctx.world.Add<MeshRenderer>(e);
    // 初期は全てcube、Emit時にmeshを切り替える（リソースロード済み前提）
    mr.mesh = ctx.resource.LoadMesh("builtin/cube");
    mr.shader = ctx.resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl",
                                        L"Assets/shaders/ParticlePS.hlsl");
    mr.isVisible = false;
    mr.isTransparent = true;

    m_envParticles[i].entity = e;
    m_envParticles[i].lifetime = 0.0f;
  }
  m_envWriteIndex = 0;
}

void GameJuiceSystem::EmitEnvironmentParticles(core::GameContext &ctx,
                                               ecs::Entity targetEntity) {
  auto *state = ctx.world.GetGlobal<GolfGameState>();
  if (!state || !state->isBallGrounded || state->currentBallSpeed < 0.5f) {
    return;
  }

  const float effectDt =
      std::min(ctx.dt, game::physics::kMaxSimulationDeltaTime);
  m_envEmitTimer += effectDt;
  // 速度が速いほどたくさん出す
  const float speed01 =
      std::clamp(state->currentBallSpeed / 28.0f, 0.0f, 1.0f);
  const float interval =
      0.07f / (std::max<float>(1.0f, state->currentBallSpeed * 0.2f));

  if (m_envEmitTimer < interval) {
    return;
  }
  m_envEmitTimer = 0.0f;

  auto *targetT = ctx.world.Get<Transform>(targetEntity);
  if (!targetT) {
    return;
  }

  const TerrainMaterial material = state->currentMaterial;
  const int count = ComputeEmitCount(material, state->currentBallSpeed, speed01);
  const EnvShaders shaders = LoadEnvShaders(ctx);

  // ボールの足元の高さ（バンカーでは沈んだぶん下げる）
  const auto *collider = ctx.world.Get<Collider>(targetEntity);
  const auto *body = ctx.world.Get<RigidBody>(targetEntity);
  float sink = 0.0f;
  if (collider && material == TerrainMaterial::Bunker) {
    float verticalImpact = 0.0f;
    if (body) {
      verticalImpact = std::max(0.0f, -body->velocity.y);
    }
    sink = ComputeSurfaceSinkDepth(TerrainMaterial::Bunker, verticalImpact,
                                   state->currentBallSpeed, collider->radius);
  }
  float radius = game::physics::kBallRadius;
  if (collider) {
    radius = collider->radius;
  }
  const float groundHeight = targetT->position.y - radius + sink;

  for (int k = 0; k < count; ++k) {
    auto &p = m_envParticles[m_envWriteIndex];
    m_envWriteIndex = (m_envWriteIndex + 1) % kEnvParticleCount;

    p.lifetime = 0.75f + Rand01() * 0.45f;
    p.maxLifetime = p.lifetime;

    auto *t = ctx.world.Get<Transform>(p.entity);
    auto *mr = ctx.world.Get<MeshRenderer>(p.entity);
    if (!t || !mr) {
      continue;
    }

    p.groundHeight = groundHeight;
    t->position = {targetT->position.x, p.groundHeight + 0.01f,
                   targetT->position.z};

    mr->isVisible = true;
    mr->isTransparent = true;
    mr->blendMode = BlendMode::Alpha;
    mr->customFlags = {shape::kNone, variant::kDefault, 0.0f, 0.0f};

    EnvParticleTarget target{p, *t, *mr};
    SetupEmitParticle(ctx, shaders, material, k, speed01, body, target);

    if (material != TerrainMaterial::Bunker &&
        material != TerrainMaterial::None && p.lifetime > 0.0f) {
      BoostEmitParticle(target);
    }
  }
}
} // namespace game::systems
