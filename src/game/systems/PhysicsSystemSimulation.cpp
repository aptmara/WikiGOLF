/**
 * @file PhysicsSystemSimulation.cpp
 * @brief 物理サブステップの実行
*/

#include "PhysicsSystemInternals.h"
#include "AchievementEvent.h"
#include "AchievementEventBus.h"
#include "CollisionDebugInfo.h"
#include "GameJuiceSystem.h"
#include "../../audio/AudioSystem.h"
#include "../../core/Logger.h"
#include "../../core/Profiler.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "PhysicsFriction.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace game::systems {

using namespace DirectX;
using namespace game::components;

namespace {

// ---- OB・速度制限 ----
/// OB 地形（水・溶岩など）でこの速さ [m/s] 未満になったら OB 扱いにする
constexpr float kOutOfBoundsStopSpeed = 0.5f;
/// 速度クランプの上限 [m/s]（ドライバーの飛距離に合わせて拡張）
constexpr float kMaxBodySpeed = 300.0f;

// ---- 地形との衝突 ----
/// めり込み解消の押し出し量の上限（球の半径に対する倍率）
constexpr float kMaxPushOutRadiusRatio = 2.0f;

// ---- 着地の演出・効果音 ----
/// 地面への法線方向の衝突速度 [m/s] がこれを超えたら着地演出と効果音を出す
constexpr float kImpactEffectMinSpeed = 2.0f;
/// 着地演出の強さ（0..1）が最大になるまでの衝突速度の幅 [m/s]
constexpr float kImpactStrengthSpeedRange = 10.0f;
/// 衝突速度 [m/s] がこれを超えたら波紋を出す（バンカーを除く）
constexpr float kRippleMinImpactSpeed = 3.0f;
/// 波紋の半径 = 球の半径 * この倍率
constexpr float kRippleRadiusScale = 8.0f;
/// ラフに落ちたときの効果音の音量倍率
constexpr float kRoughImpactVolumeScale = 0.8f;
/// グリーンに落ちたときの効果音のピッチ（硬い地面らしく高めにする）
constexpr float kGreenImpactPitch = 1.1f;

// ---- カップへの吸い込みとスロー演出 ----
/// 吸い込みの対象にするカップとの高さの差の上限 [m]
constexpr float kHoleSuctionMaxHeightDiff = 1.0f;
/// 吸い込みの対象にするカップとの水平距離の二乗の下限 [m^2]（真上では無効）
constexpr float kHoleSuctionMinDistanceSq = 0.001f;
/// 吸い込みの向きを常にわずかに下へ傾けるための下向き成分 [m]
constexpr float kHoleSuctionDownwardBias = 0.05f;
/// 吸い込みの強さの指数項の減衰率（距離比の二乗にかかる）
constexpr float kHoleSuctionExpFalloff = 4.5f;
/// 吸い込みの強さの指数項の重み
constexpr float kHoleSuctionExpWeight = 0.65f;
/// 吸い込みの強さの緩和項のべき指数
constexpr float kHoleSuctionEaseExponent = 2.2f;
/// 吸い込みの強さの緩和項の重み
constexpr float kHoleSuctionEaseWeight = 0.75f;
/// 吸い込みの強さの係数の上限
constexpr float kHoleSuctionMaxFactor = 1.1f;
/// スローモーションの速度倍率の基準値（カップの中心で最小）
constexpr float kHoleSlowScaleBase = 0.35f;
/// スローモーションの速度倍率が、カップの縁に向かって増える幅
constexpr float kHoleSlowScaleRange = 0.25f;
/// スローモーションの継続時間の基準値 [s]
constexpr float kHoleSlowDurationBase = 0.5f;
/// スローモーションの継続時間が、カップの中心に近いほど延びる幅 [s]
constexpr float kHoleSlowDurationRange = 0.4f;
/// スローモーションを再び起動できるまでの間隔 [s]
constexpr float kHoleSlowMotionCooldownSeconds = 0.25f;

// ---- 斜面での動き出しと静止摩擦 ----
/// 斜面方向の重力加速度 [m/s^2] がこれを超え、かつほぼ止まっていれば動き出させる
constexpr float kBreakawaySlopeAccel = 0.15f;
/// 動き出しの判定に使う速さ [m/s]（これ未満でほぼ停止とみなす）
constexpr float kBreakawaySpeedThreshold = 0.1f;
/// 動き出させるときに斜面方向へ加える加速度 [m/s^2]
constexpr float kBreakawayAcceleration = 0.05f;

// ---- 回転 ----
/// 転がり回転を積算する水平速度の下限 [m/s]
constexpr float kRollMinHorizontalSpeed = 0.001f;

// ---- 落下 ----
/// この高さ [m] より下に落ちたら位置をリセットする
constexpr float kFallLimitY = -50.0f;

/**
 * @brief 球の中心が開口部の真上にあるカップを探します（無ければ nullptr）。
*/
const HoleInfo *FindCupUnderSphere(const HoleSpatialGrid &holeGrid, float x,
                                   float y, float z) {
  const HoleInfo *found = nullptr;
  float nearestDistance = std::numeric_limits<float>::max();
  holeGrid.Query(x, z, game::physics::kGolfCupRadius,
                 [&](const HoleInfo &hole) {
    if (!game::physics::IsOverCupOpening(hole.cup, x, y, z)) {
      return;
    }
    const float distance =
        game::physics::HorizontalDistanceToCup(hole.cup, x, z);
    if (distance < nearestDistance) {
      nearestDistance = distance;
      found = &hole;
    }
  });
  return found;
}

/**
 * @brief カップ内部の接触（底・内壁・縁・ピン）を解決します。
 * @param isGrounded 底に接している場合 true にします
 * @param groundNormal 接地時の法線
 * @return 何らかの接触を解決したら true
*/
bool ResolveCupContacts(const game::physics::GolfCupShape &cup, XMVECTOR &pos,
                        XMVECTOR &vel, float radius, bool &isGrounded,
                        XMVECTOR &groundNormal) {
  using game::physics::GolfCupContactKind;
  XMFLOAT3 center;
  XMStoreFloat3(&center, pos);
  game::physics::GolfCupContact contacts[4];
  const int count =
      game::physics::ComputeCupInteriorContacts(cup, center, radius, contacts);

  for (int i = 0; i < count; ++i) {
    const auto &contact = contacts[i];
    const XMVECTOR normal = XMLoadFloat3(&contact.normal);
    pos = XMVectorAdd(pos, XMVectorScale(normal, contact.penetration));

    const float vn = XMVectorGetX(XMVector3Dot(vel, normal));
    if (vn < 0.0f) {
      if (contact.kind == GolfCupContactKind::Floor) {
        vel = XMVectorSubtract(
            vel, XMVectorScale(normal,
                               vn * (1.0f + game::physics::kGolfCupFloorRestitution)));
      } else {
        // 壁・縁・ピンは反射させつつ接線方向の勢いも削り、跳ね出しを防ぐ。
        const XMVECTOR normalVelocity = XMVectorScale(normal, vn);
        const XMVECTOR tangentialVelocity =
            XMVectorSubtract(vel, normalVelocity);
        vel = XMVectorAdd(
            XMVectorScale(normalVelocity,
                          -game::physics::kGolfCupWallRestitution),
            XMVectorScale(tangentialVelocity,
                          game::physics::kGolfCupWallTangentialRetention));
      }
    }
  }

  XMStoreFloat3(&center, pos);
  if (game::physics::IsRestingOnCupFloor(cup, center, radius)) {
    isGrounded = true;
    groundNormal = XMVectorSet(0, 1, 0, 0);
  }
  return count > 0;
}

} // namespace

void SimulatePhysicsSubsteps(PhysicsUpdateContext &frame) {
  auto &ctx = frame.gameContext;
  const float subDt = frame.subDt;
  const int subSteps = frame.subSteps;
  const XMVECTOR gravity = frame.gravity;
  TerrainData *terrainData = frame.terrainData;
  const ecs::Entity terrainEntity = frame.terrainEntity;
  GolfGameState *golfState = frame.golfState;
  const ecs::Entity ballEntity = frame.ballEntity;
  const HoleSpatialGrid &holeGrid = frame.holeGrid;
  const float maxHoleQueryRange = frame.maxHoleQueryRange;
  auto &dynamicBodies = frame.dynamicBodies;
  auto &perfStats = frame.perfStats;
  auto &jitterCursor = frame.jitterCursor;
  auto &rollingAudioTimer = frame.rollingAudioTimer;
  auto &holeSlowMotionCooldown = frame.holeSlowMotionCooldown;

  // サブステップループ
  for (int step = 0; step < subSteps; ++step) {
    // 動的オブジェクトの更新
    for (auto &body : dynamicBodies) {
      Transform &t = *body.t;
      RigidBody &rb = *body.rb;
      Collider &col = *body.c;

      XMVECTOR pos = XMLoadFloat3(&t.position);
      XMVECTOR vel = XMLoadFloat3(&rb.velocity);

      float posX = XMVectorGetX(pos);
      float posY = XMVectorGetY(pos);
      float posZ = XMVectorGetZ(pos);

      // マテリアル・地形高さ・法線をまとめて取得します。
      TerrainSample terrainSample;
      if (terrainData) {
        terrainSample = SampleTerrainAt(*terrainData, posX, posZ);
        ++perfStats.terrainSamples;
      }
      uint8_t mat = terrainSample.material; // フェアウェイ（デフォルト値）

      // 水・溶岩などOB地形に静止したらOBフラグを立てる（通過時はセーフ）
      const TerrainMaterial currentMaterial = static_cast<TerrainMaterial>(mat);
      if (IsOutOfBoundsTerrainMaterial(currentMaterial)) {
        if (golfState && body.entity == ballEntity) {
          float speed = SafeLength(vel);
          // 速度が十分低い(静止状態)ときのみOB
          if (speed < kOutOfBoundsStopSpeed) {
            golfState->isOB = true;
            LOG_INFO("Physics", "Ball stopped in OB terrain. material={}",
                     static_cast<int>(currentMaterial));
            if (ctx.achievementEvents) {
              AchievementEvent hazardEntered;
              hazardEntered.type = AchievementEventType::HazardEntered;
              hazardEntered.material = currentMaterial;
              ctx.achievementEvents->Publish(hazardEntered);
            }
          }
        }
      }

      // NaNチェック - 異常値なら位置リセット
      if (IsVectorNaN(pos) || IsVectorNaN(vel)) {
        LOG_DEBUG("Physics", "NaN detected, resetting position");
        pos = XMVectorSet(0, 2, 0, 0);
        vel = XMVectorZero();
        XMStoreFloat3(&t.position, pos);
        XMStoreFloat3(&rb.velocity, vel);
        continue;
      }

      // 速度クランプ（ドライバー飛距離3倍化に伴い上限を拡張。）
      float speed = SafeLength(vel);
      if (speed > kMaxBodySpeed) {
        vel = XMVectorScale(SafeNormalize(vel), kMaxBodySpeed);
      }

      // 加速度計算
      XMVECTOR acc = gravity;

      // 地形衝突判定
      bool isGrounded = false;
      XMVECTOR groundNormal = XMVectorSet(0, 1, 0, 0);
      const HoleInfo *cupUnderBall = nullptr;

      if (terrainData && col.type == ColliderType::Sphere) {
        float terrainH = 0.0f;
        XMVECTOR terrainN;

        // 開口部の真上では地形の支えが無い。カップの底・壁・縁で受け止める。
        cupUnderBall = FindCupUnderSphere(holeGrid, posX, posY, posZ);

        if (cupUnderBall) {
          ResolveCupContacts(cupUnderBall->cup, pos, vel, col.radius,
                             isGrounded, groundNormal);
        } else if (terrainSample.valid) {
          terrainH = game::physics::ToVisualSurfaceHeight(terrainSample.height);
          const float visualSurfaceHeight = terrainH;
          terrainN = terrainSample.normal;
          {
            const float verticalImpactSpeed =
                std::max(0.0f, -XMVectorGetY(vel));
            terrainH -= ComputeSurfaceSinkDepth(
                static_cast<TerrainMaterial>(mat), verticalImpactSpeed,
                SafeLength(vel), col.radius);
          }

          float ballBottom = posY - col.radius;
          float penetration = terrainH - ballBottom;

          if (penetration > 0.0f) {
            if (step == subSteps - 1 &&
                terrainEntity != ecs::NULL_ENTITY) {
              XMFLOAT3 centerValue;
              XMFLOAT3 normalValue;
              XMStoreFloat3(&centerValue, pos);
              XMStoreFloat3(&normalValue, terrainN);
              frame.events.events.push_back(MakeSphereCollisionEvent(
                  body.entity, terrainEntity, centerValue, col.radius,
                  normalValue, penetration));
            }
            // めり込み解消（法線方向に押し出し）
            float ny = std::max(XMVectorGetY(terrainN), game::physics::kMinGroundNormalY);
            float pushAmount = penetration / ny;
            pushAmount =
                std::min(pushAmount, col.radius * kMaxPushOutRadiusRatio); // 過度な押し出し防止

            pos = XMVectorAdd(pos, XMVectorScale(terrainN, pushAmount));

            // 速度の法線成分を処理
            float vn = XMVectorGetX(XMVector3Dot(vel, terrainN));
            if (vn < 0.0f) {
              const TerrainMaterial surfaceMaterial =
                  static_cast<TerrainMaterial>(mat);
              const float impactSpeed = std::abs(vn);
              const float incomingSpeed = SafeLength(vel);
              // 衝突による反射ベクトルを計算し、僅かなランダム挙動を加算
              float jitter = GetJitterFromTable(jitterCursor, 0.18f);
              float bounce = std::max(0.0f, rb.restitution * game::physics::kBounceRestitutionScale * jitter);
              if (surfaceMaterial == TerrainMaterial::Bunker) {
                bounce = 0.0f;
              }
              vel = XMVectorSubtract(
                  vel, XMVectorScale(terrainN, vn * (1.0f + bounce)));

              if (surfaceMaterial == TerrainMaterial::Bunker) {
                const float retention =
                    ComputeSurfaceImpactTangentialRetention(
                        surfaceMaterial, impactSpeed, incomingSpeed);
                const float remainingNormalSpeed =
                    XMVectorGetX(XMVector3Dot(vel, terrainN));
                const XMVECTOR normalVelocity =
                    XMVectorScale(terrainN, remainingNormalSpeed);
                const XMVECTOR tangentialVelocity =
                    XMVectorSubtract(vel, normalVelocity);
                vel = XMVectorAdd(
                    normalVelocity,
                    XMVectorScale(tangentialVelocity, retention));
              }

              // 一定の速度以上で衝突した際にバウンド演出および効果音を再生
              if (impactSpeed > kImpactEffectMinSpeed) {
                float strength = std::clamp(
                    (impactSpeed - kImpactEffectMinSpeed) /
                        kImpactStrengthSpeedRange,
                    0.0f, 1.0f);

                // マテリアルエフェクト
                auto **juiceSlot =
                    ctx.world.GetGlobal<GameJuiceSystem *>();
                if (juiceSlot && *juiceSlot) {
                  XMFLOAT3 impactPosition = {XMVectorGetX(pos),
                                             visualSurfaceHeight,
                                             XMVectorGetZ(pos)};
                  (*juiceSlot)->TriggerMaterialEffect(
                      ctx, impactPosition, static_cast<TerrainMaterial>(mat),
                      strength);
                  if (impactSpeed > kRippleMinImpactSpeed &&
                      static_cast<TerrainMaterial>(mat) !=
                          TerrainMaterial::Bunker) {
                    float rippleRadius = col.radius * kRippleRadiusScale;
                    (*juiceSlot)->TriggerRippleEffect(
                        ctx, impactPosition, rippleRadius, strength,
                        static_cast<TerrainMaterial>(mat));
                  }
                }

                // SE再生
                std::string seName = "se_shot_soft";
                float volume = strength;
                float pitch = 1.0f;

                switch (static_cast<TerrainMaterial>(mat)) {
                case TerrainMaterial::Bunker:
                  seName = "se_Bunker";
                  break;
                case TerrainMaterial::Rough:
                  seName = "se_Rough";
                  volume *= kRoughImpactVolumeScale;
                  break;
                case TerrainMaterial::Green:
                  seName = "se_Fairway";
                  pitch = kGreenImpactPitch; // グリーンは硬め
                  break;
                default: // Fairway
                  seName = "se_Fairway";
                  break;
                }

                if (ctx.audio) {
                  ctx.audio->PlaySE(ctx, seName, volume, pitch);
                }
                // なければ volumeのみ。
              }
            }

            isGrounded = true;
            groundNormal = terrainN;
          } else if (penetration >
                     -std::max(
                         game::physics::kGroundContactMarginMin,
                         col.radius *
                             game::physics::kGroundContactMarginRadiusRatio)) {
            // 接地マージン
            isGrounded = true;
            groundNormal = terrainN;
          }
        }
      } else {
        // フォールバック: 平面コリジョン (y=0)
        float posY = XMVectorGetY(pos);
        float bottom = posY - col.radius;

        if (bottom < 0.0f) {
          pos = XMVectorSetY(pos, col.radius);
          float vy = XMVectorGetY(vel);
          if (vy < 0.0f) {
            vel = XMVectorSetY(vel, -vy * rb.restitution);
          }
          isGrounded = true;
        }
      }

      // ホール吸引（ボールのみ対象）
      if (body.entity == ballEntity && col.type == ColliderType::Sphere) {
        float ballY = XMVectorGetY(pos);
        holeGrid.Query(posX, posZ, maxHoleQueryRange,
                       [&](const HoleInfo &hole) {
          ++perfStats.holeCandidates;
          if (hole.gravity <= 0.0f) {
            return;
          }
          float holeY = XMVectorGetY(hole.position);
          if (std::abs(ballY - holeY) > kHoleSuctionMaxHeightDiff)
            return;

          XMVECTOR toHole = XMVectorSubtract(hole.position, pos);
          float distSq = XMVectorGetX(
              XMVector3LengthSq(XMVectorSetY(toHole, 0.0f))); // XZ距離
          float range = hole.suctionRange;

          if (distSq < range * range && distSq > kHoleSuctionMinDistanceSq) {
            float verticalBias =
                XMVectorGetY(toHole) - kHoleSuctionDownwardBias; // 常にわずかに下向きに引く
            verticalBias = std::min(verticalBias, -kHoleSuctionDownwardBias);
            XMVECTOR pullVec = XMVectorSetY(toHole, verticalBias);

            float dirLen = SafeLength(pullVec);
            XMVECTOR dir = XMVectorZero();
            if (dirLen > game::physics::kLengthEpsilon) {
              dir = XMVectorScale(pullVec, 1.0f / dirLen);
            }
            float dist = std::sqrt(distSq);
            float normalized = std::clamp(dist / range, 0.0f, 1.0f);
            float expo = std::exp(-normalized * normalized * kHoleSuctionExpFalloff);
            float ease = std::pow(std::max(0.0f, 1.0f - normalized), kHoleSuctionEaseExponent);
            float factor =
                std::clamp((expo * kHoleSuctionExpWeight +
                                     ease * kHoleSuctionEaseWeight),
                                    0.0f, kHoleSuctionMaxFactor);
            if (holeSlowMotionCooldown <= 0.0f) {
              auto **juiceSlot =
                  ctx.world.GetGlobal<GameJuiceSystem *>();
              if (juiceSlot && *juiceSlot) {
                float slowScale = kHoleSlowScaleBase + normalized * kHoleSlowScaleRange;
                float slowDuration = kHoleSlowDurationBase +
                    (1.0f - normalized) * kHoleSlowDurationRange;
                (*juiceSlot)->TriggerSlowMotion(slowDuration, slowScale);
                holeSlowMotionCooldown = kHoleSlowMotionCooldownSeconds;
              }
            }
            acc = XMVectorAdd(acc, XMVectorScale(dir, hole.gravity * factor));
          }
        });
      }

      // 接地時は法線方向の加速度を除去し、斜面方向の重力のみを残す
      if (isGrounded) {
        XMVECTOR normalComponent = XMVectorScale(
            groundNormal, XMVectorGetX(XMVector3Dot(acc, groundNormal)));
        acc = XMVectorSubtract(acc, normalComponent);
      }

      // 接地時の摩擦と斜面処理
      if (isGrounded) {
        // 接地時における斜面に沿った摩擦力と重力加速度の減衰処理
        float vn = XMVectorGetX(XMVector3Dot(vel, groundNormal));
        if (vn < 0.0f) {
          vel = XMVectorSubtract(vel, XMVectorScale(groundNormal, vn));
        }

        XMVECTOR slopeAccel = XMVectorSubtract(
            gravity,
            XMVectorScale(groundNormal,
                          XMVectorGetX(XMVector3Dot(gravity, groundNormal))));
        float slopeMag = SafeLength(slopeAccel);
        XMVECTOR slopeDir = XMVectorZero();
        if (slopeMag > game::physics::kLengthEpsilon) {
          slopeDir = XMVectorScale(slopeAccel, 1.0f / slopeMag);
        }

        // ゼロ速になっても斜面なら滑り出すための微小ブレークアウェイ
        float breakaway = 0.0f;
        if (slopeMag > kBreakawaySlopeAccel &&
            SafeLength(vel) < kBreakawaySpeedThreshold) {
          breakaway = kBreakawayAcceleration;
        }
        if (breakaway > 0.0f) {
          vel = XMVectorAdd(vel, XMVectorScale(slopeDir, breakaway * subDt));
        }

        float currentSpeed = SafeLength(vel);
        float terrainScale = 1.0f;
        if (terrainData) {
          terrainScale = terrainData->config.friction;
        }
        float ny = std::clamp(XMVectorGetY(groundNormal), 0.0f, 1.0f);
        float frictionAccel = ComputeGrassRollingAcceleration(
            currentSpeed, ny, static_cast<TerrainMaterial>(mat), terrainScale);
        if (golfState && body.entity == ballEntity) {
          float scale = golfState->rollingFrictionScale;
          if (!std::isfinite(scale) || scale < game::physics::kMinRollingFrictionScale) {
            scale = 1.0f;
          }
          frictionAccel *= scale;
        }

        // 接線方向の重力成分に対する静止摩擦チェック
        float tangentialAcc = SafeLength(acc);
        float staticLimit = frictionAccel * game::physics::kStaticFrictionMargin;

        if (currentSpeed < game::physics::kStaticHoldSpeed && tangentialAcc < staticLimit) {
          // ほぼ停止 & 重力に勝てる摩擦がある -> 完全停止
          vel = XMVectorZero();
          acc = XMVectorZero();
        } else if (currentSpeed > game::physics::kLengthEpsilon) {
          // 高速域の指数減衰と低速域の線形減衰をブレンドして自然な手触りで停止させる
          float t = std::clamp((currentSpeed - game::physics::kFrictionBlendStartSpeed) /
                   game::physics::kFrictionBlendSpeedRange, 0.0f, 1.0f);

          float k = frictionAccel;
          float expRatio = std::exp(-k * subDt);

          float linearDrop = frictionAccel * subDt;
          float linearRatio = 0.0f;
          if (currentSpeed > linearDrop) {
            linearRatio = (currentSpeed - linearDrop) / currentSpeed;
          }
          float finalRatio = t * expRatio + (1.0f - t) * linearRatio;
          vel = XMVectorScale(vel, finalRatio);

          // 極低速時の停止判定
          if (SafeLength(vel) < game::physics::kCreepStopSpeed) {
            vel = XMVectorZero();
          }
        }

        // 極低速時の微細振動カット (Green上などでのピク付き防止)
        float speedAfter = SafeLength(vel);
        float slopeFlatness = XMVectorGetY(groundNormal);
        if (speedAfter < game::physics::kSettleSpeed &&
            slopeFlatness > game::physics::kSettleFlatness) {
          vel = XMVectorZero();
        }
      }

      // 速度の二乗に比例する簡易的な空気抵抗をボールに対して常時適用
      speed = SafeLength(vel);
      if (speed > game::physics::kDragMinSpeed) {
        float K = game::physics::kAirDragCoefficient;
        float dragForce = K * rb.drag * speed * speed;
        float dragAccMagnitude = dragForce / std::max(rb.mass, game::physics::kMinBodyMass);

        XMVECTOR dragDir = XMVectorScale(vel, -1.0f / speed);
        XMVECTOR dragAcc = XMVectorScale(dragDir, dragAccMagnitude);

        acc = XMVectorAdd(acc, dragAcc);
      }

      // 風をボールにのみ適用する。予測線(TrajectorySimulation.h)の式と
      // 同じ計算式に揃え、狙い線と実際の飛球のズレを解消する。
      if (golfState && body.entity == ballEntity && golfState->windSpeed > 0.0f) {
        float windForce = golfState->windSpeed * game::physics::kWindForceScale;
        XMVECTOR windVec = XMVectorSet(golfState->windDirection.x, 0,
                                        golfState->windDirection.y, 0);
        acc = XMVectorAdd(acc, XMVectorScale(windVec, windForce));
      }

      // オイラー積分 (復活)
      vel = XMVectorAdd(vel, XMVectorScale(acc, subDt));
      pos = XMVectorAdd(pos, XMVectorScale(vel, subDt));

      // カップ内にいた球は積分後にも壁・底を解決し、1サブステップで
      // 壁をすり抜けて地表へ押し上げられる（勢いを保ったまま出てくる）のを防ぐ。
      if (cupUnderBall) {
        bool unusedGrounded = false;
        XMVECTOR unusedNormal = groundNormal;
        ResolveCupContacts(cupUnderBall->cup, pos, vel, col.radius,
                           unusedGrounded, unusedNormal);
      }
      // 最終NaNチェック
      if (IsVectorNaN(pos) || IsVectorNaN(vel)) {
        LOG_DEBUG("Physics", "Post-integration NaN detected, resetting");
        pos = XMVectorSet(0, 2, 0, 0);
        vel = XMVectorZero();
      }

      // 停止判定（平坦時のみ）。
      float speedFinal = SafeLength(vel);
      float slopeFlatnessFinal = XMVectorGetY(groundNormal);
      if (speedFinal < game::physics::kRestSpeed && isGrounded &&
          slopeFlatnessFinal > game::physics::kRestFlatness) {
        vel = XMVectorZero();
      }

      // 落下限界
      if (XMVectorGetY(pos) < kFallLimitY) {
        pos = XMVectorSet(0, 5, 0, 0);
        vel = XMVectorZero();
      }

      // 値を書き戻す
      XMStoreFloat3(&t.position, pos);
      XMStoreFloat3(&rb.velocity, vel);

      // ボールが実際に転がって見えるよう、水平方向の移動速度に応じて
      // 見た目の半径(kBallVisualScale基準)で転がり回転を積算する。
      // 当たり判定の半径(Collider::radius)は見た目より小さいため、
      // そちらを使うと接地点が滑っているように見えてしまう。
      if (body.entity == ballEntity) {
        XMVECTOR horizVel = XMVectorSetY(vel, 0.0f);
        float horizSpeed = XMVectorGetX(XMVector3Length(horizVel));
        if (horizSpeed > kRollMinHorizontalSpeed) {
          const float renderRadius = game::physics::kBallVisualScale * 0.5f;
          XMVECTOR axis = XMVector3Normalize(XMVector3Cross(
              XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), horizVel));
          float angle = (horizSpeed * subDt) / renderRadius;
          XMVECTOR deltaRot = XMQuaternionRotationAxis(axis, angle);
          XMVECTOR curRot = XMLoadFloat4(&t.rotation);
          XMVECTOR newRot =
              XMQuaternionNormalize(XMQuaternionMultiply(curRot, deltaRot));
          XMStoreFloat4(&t.rotation, newRot);
        }
      }

      if (golfState && body.entity == ballEntity && step == subSteps - 1) {
        golfState->isBallGrounded = isGrounded;
        golfState->currentBallSpeed = speedFinal;
        if (isGrounded) {
          golfState->currentMaterial = static_cast<TerrainMaterial>(mat);
        }
      }

      UpdateRollingAudio(frame, body, isGrounded, speedFinal, mat, step);
    }

    if (step == subSteps - 1 && rollingAudioTimer >= (1.0f / 30.0f)) {
      rollingAudioTimer = 0.0f;
    }

    ResolveStaticCollisions(frame);

  }

}

} // namespace game::systems
