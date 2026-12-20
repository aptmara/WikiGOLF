#pragma once
/**
 * @file GameJuiceSystem.h
 * @brief ゲームの演出効果（Game Juice）を管理するシステム
 *
 * カメラシェイク、FOV変化、トレイル、インパクトエフェクトなど
 * プレイヤーのアクションに対するフィードバック演出を提供する。
*/

#include "../../ecs/Entity.h"
#include "../../ecs/EntitiesWith.h"
#include "../../ecs/EntityOwner.h"
#include "../../resources/ResourceManager.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include <DirectXMath.h>
#include <string_view>
#include <vector>

namespace game::systems {

/** @brief カメラの位置と視野角（シェイクと FOV の適用先） */
using JuiceCameras =
    ecs::EntitiesWith<game::components::Transform, game::components::Camera>;
/** @brief 演出の粒・跡・リップルの位置と見た目 */
using JuiceParticles = ecs::EntitiesWith<game::components::Transform,
                                         game::components::MeshRenderer>;
/** @brief 演出が追うボール（読むだけ） */
using JuiceBall = ecs::EntitiesWith<const game::components::Transform,
                                    const game::components::RigidBody,
                                    const game::components::Collider>;
/** @brief 粒を置く地形（読むだけ） */
using JuiceTerrains = ecs::EntitiesWith<const game::components::TerrainCollider>;

/** @brief 演出が実行時に使うメッシュとシェーダー（Initialize で読み込む） */
struct JuiceAssets {
  resources::MeshHandle quad;
  resources::MeshHandle cube;
  resources::MeshHandle rock;
  resources::MeshHandle cylinder;
  resources::MeshHandle sandCrater;
  resources::ShaderHandle particle; ///< 霧・粉・煙や板状の粒（Particle）
  resources::ShaderHandle basic;    ///< 立体の欠片や接地跡（Basic）

  /** @brief 粒の設定表にあるメッシュ名からハンドルを引く。読み込んでいない名前なら無効ハンドル */
  resources::MeshHandle MeshByName(std::string_view name) const;
};

/** @brief 環境粒子（転がり・着地の砂煙や欠片）の種類 */
enum class EnvironmentParticleKind {
  GrassClip,
  SandDust,
  SandGrain,
  SandClump,
  IceShard,
  IceMist,
  StoneChip,
  StoneDust,
  WaterDrop,
  WaterMist,
  Ember,
  LavaSmoke,
  GenericDebris
};

/** @brief 環境粒子1個ぶんの状態 */
struct EnvironmentParticle {
  ecs::Entity entity = UINT32_MAX;
  DirectX::XMFLOAT3 velocity = {0, 0, 0};
  DirectX::XMFLOAT3 angularVelocity = {0, 0, 0};
  float lifetime = 0.0f;
  float maxLifetime = 1.0f;
  float baseScale = 0.1f;
  float groundHeight = 0.0f;
  DirectX::XMFLOAT4 baseColor = {1, 1, 1, 1};
  EnvironmentParticleKind kind = EnvironmentParticleKind::GrassClip;
};

/**
 * @brief Game Juice（演出効果）システム
 *
 * 使用方法:
 * 1. Initialize() でエンティティプールを作成
 * 2. 毎フレーム Update() を呼ぶ
 * 3. イベント発生時に TriggerXXX() を呼ぶ
*/
class GameJuiceSystem {
public:
  GameJuiceSystem() = default;
  ~GameJuiceSystem() = default;

  // コピー禁止
  GameJuiceSystem(const GameJuiceSystem &) = delete;
  GameJuiceSystem &operator=(const GameJuiceSystem &) = delete;

  /**
   * @brief 初期化（エンティティプール作成）
   * @param world 演出用のエンティティを作る World
   * @param resource メッシュとシェーダーの読み込み先
*/
  void Initialize(ecs::World &world, resources::ResourceManager &resource);

  /**
   * @brief 演出用に生成したEntityをすべて破棄します。
   * @param world Initialize で渡した World
*/
  void Shutdown(ecs::World &world);

  /**
   * @brief 毎フレーム更新
   * @param dt 経過時間[秒]
   * @param cameraEntity カメラエンティティ（シェイク・FOV適用対象）
   * @param targetEntity トレイル追跡対象エンティティ（ボールなど）
   * @param cameras カメラの Transform / Camera
   * @param particles 演出用エンティティの Transform / MeshRenderer
   * @param ball ボールの Transform / RigidBody / Collider
   * @param terrains 粒を置く地形
   * @param state ゲーム状態（なくてもよい）
*/
  void Update(float dt, ecs::Entity cameraEntity, ecs::Entity targetEntity,
              JuiceCameras cameras, JuiceParticles particles, JuiceBall ball,
              JuiceTerrains terrains, const components::GolfGameState *state);

  // === カメラシェイク ===

  /**
   * @brief カメラシェイクを発火
   * @param intensity 揺れの強さ（0.0〜1.0推奨）
   * @param duration 継続時間（秒）
*/
  void TriggerCameraShake(float intensity, float duration);

  // === FOV変化 ===

  /**
   * @brief 目標FOVを設定（度単位）
   * @param fov 目標FOV（度）
*/
  void SetTargetFov(float fov);

  /** @brief 基本FOVにリセット*/
  void ResetFov();

  /** @brief 現在のFOVを取得（度単位）*/
  float GetCurrentFov() const { return m_currentFov; }

  // === タイムコントロール ===

  /**
   * @brief 一時的なヒットストップを発火
   * @param duration 継続時間（秒）
   * @param timeScale 停止中のスケール（0.0fで完全停止）
*/
  void TriggerHitStop(float duration, float timeScale = 0.0f);

  /**
   * @brief スローモーションを開始
   * @param duration 継続時間
   * @param scale 適用するスケール
*/
  void TriggerSlowMotion(float duration, float scale);

  /** @brief 未スケールのdtから有効タイムスケールを計算*/
  float ConsumeTimeScale(float unscaledDt);

  // === インパクトエフェクト ===

  /** @brief 判定タイプ（パーティクルの色・挙動に影響）*/
  enum class JudgeType { None, Great, Nice, Miss, Special };

  /**
   * @brief インパクトエフェクト発火
   * @details ヒットストップと FOV パンチは即座に効く。粒子が出るのは次の Update の頭。
   * @param position エフェクト発生位置
   * @param power エフェクトの強さ（パーティクル速度に影響）
   * @param judge 判定タイプ（デフォルト: None）
*/
  void TriggerImpactEffect(const DirectX::XMFLOAT3 &position, float power,
                           JudgeType judge = JudgeType::None);

  // === マテリアルエフェクト ===

  /**
   * @brief マテリアルに応じたエフェクト発火
   * @details シェイクは即座に効く。接地跡と粒子が出るのは次の Update の頭。
   * @param position 発生位置
   * @param material マテリアル種別
   * @param strength 強さ（0.0-1.0）
*/
  void TriggerMaterialEffect(const DirectX::XMFLOAT3 &position,
                             game::components::TerrainMaterial material,
                             float strength);

  /** @brief リップルエフェクトを発火（強いバウンド時）。出るのは次の Update の頭。*/
  void TriggerRippleEffect(const DirectX::XMFLOAT3 &position,
                           float baseRadius, float strength,
                           game::components::TerrainMaterial material);

  /** @brief カップインなど祝祭時の星・紙吹雪・きらめきを発火。出るのは次の Update の頭。*/
  void TriggerConfetti(const DirectX::XMFLOAT3 &position, float burstPower);

  /**
   * @brief Trigger* で積まれた予約を、呼ばれた順に全部出します。
   * @details Update の頭で自動的に呼ばれる。そのフレームに Update を呼ばずに抜ける場合
   *          （カップイン直後など）だけ、シーンが直接呼ぶ。
   */
  void SpawnPendingEffects(JuiceParticles particles, JuiceTerrains terrains);

  // === トレイル ===

  /** @brief トレイルをリセット（ページ遷移時などに呼ぶ）*/
  void ResetTrail();

  /** @brief カップ接近時の高密度な二層トレイルを一定時間有効化します。*/
  void TriggerCupApproachTrail(float duration);

private:
  // --- カメラシェイク ---
  float m_shakeIntensity = 0.0f;
  float m_shakeDuration = 0.0f;
  float m_shakeTimer = 0.0f;
  float m_shakeFrequency = 25.0f;

  // --- タイムコントロール ---
  float m_timeScale = 1.0f;
  float m_hitStopTimer = 0.0f;
  float m_hitStopDuration = 0.0f;
  float m_hitStopScale = 0.0f;
  float m_slowMoTimer = 0.0f;
  float m_slowMoDuration = 0.0f;
  float m_slowMoScale = 1.0f;

  // --- FOV ---
  float m_baseFov = 60.0f;
  float m_currentFov = 60.0f;
  float m_targetFov = 60.0f;
  float m_fovPunchTimer = 0.0f;
  float m_fovPunchDuration = 0.0f;
  float m_fovPunchStrength = 0.0f;

  // --- トレイル ---
  std::vector<ecs::Entity> m_trailEntities;
  std::vector<ecs::Entity> m_trailCoreEntities;
  std::vector<DirectX::XMFLOAT3> m_trailPositions;
  std::vector<DirectX::XMFLOAT4> m_trailBaseColors;
  int m_trailWriteIndex = 0;
  float m_trailUpdateTimer = 0.0f;
  DirectX::XMFLOAT3 m_lastTrailTargetPosition = {0.0f, 0.0f, 0.0f};
  bool m_hasLastTrailTargetPosition = false;
  float m_cupApproachTrailTimer = 0.0f;
  static constexpr int kTrailCount = 24;                /**< 軌跡プール数です。*/
  static constexpr float kTrailUpdateInterval = 0.025f; /**< 軌跡更新間隔です。*/
  static constexpr float kTrailMaxSpacing = 0.10f;

  // --- インパクトエフェクト ---
  enum class ImpactParticleKind {
    Burst,
    Confetti,
    Star,
    Sparkle,
    Glint,
    ShotSpark,
    ShotDust,
    ShotRing
  };

  struct ImpactParticle {
    ecs::Entity entity = UINT32_MAX;
    DirectX::XMFLOAT3 velocity = {0, 0, 0};
    DirectX::XMFLOAT3 angularVelocity = {0, 0, 0};
    float lifetime = 0.0f;
    float maxLifetime = 1.0f;
    float baseScale = 0.1f;
    DirectX::XMFLOAT4 baseColor = {1, 1, 1, 1};
    ImpactParticleKind kind = ImpactParticleKind::Burst;
  };
  std::vector<ImpactParticle> m_impactParticles;
  static constexpr int kImpactBurstCount = 48; /**< インパクト粒子数です。*/
  static constexpr int kImpactParticleCount = 96; /**< 祝祭を含む粒子数です。*/

  // --- 環境エフェクト（転がり・スライド） ---
  std::vector<EnvironmentParticle> m_envParticles;
  int m_envWriteIndex = 0;
  float m_envEmitTimer = 0.0f;
  static constexpr int kEnvParticleCount = 512;

  // --- マテリアル別の接地跡・ボール周囲の表面反応 ---
  struct SurfaceMark {
    ecs::Entity entity = UINT32_MAX;
    float lifetime = 0.0f;
    float maxLifetime = 1.0f;
    float startScale = 0.1f;
    DirectX::XMFLOAT4 baseColor = {1, 1, 1, 1};
  };
  std::vector<SurfaceMark> m_surfaceMarks;
  int m_surfaceMarkWriteIndex = 0;
  float m_surfaceTrackTimer = 0.0f;
  ecs::Entity m_surfaceCollarEntity = UINT32_MAX;
  static constexpr int kSurfaceMarkCount = 64;

  // --- リップルエフェクト ---
  struct Ripple {
    ecs::Entity entity = UINT32_MAX;
    float lifetime = 0.0f;
    float maxLifetime = 1.0f;
    float startScale = 1.0f;
    float expansion = 3.0f;
    float thickness = 0.02f;
    DirectX::XMFLOAT4 baseColor = {0.6f, 0.8f, 1.2f, 0.6f};
  };
  std::vector<Ripple> m_ripples;
  int m_rippleWriteIndex = 0;
  static constexpr int kRippleCount = 24; /**< リップル同時数です。*/

  // --- 出現の予約（Trigger* で積み、Update の頭で world に出す） ---
  struct PendingEffect {
    enum class Kind { Impact, Material, Ripple, Confetti };
    Kind kind = Kind::Impact;
    DirectX::XMFLOAT3 position = {0.0f, 0.0f, 0.0f};
    float power = 0.0f;  /**< power / strength / burstPower */
    float radius = 0.0f; /**< Ripple の baseRadius */
    JudgeType judge = JudgeType::None;
    game::components::TerrainMaterial material =
        game::components::TerrainMaterial::None;
  };
  std::vector<PendingEffect> m_pendingEffects;

  /** @brief 実行時に使うメッシュとシェーダー（Initialize で読み込む） */
  JuiceAssets m_assets;

  void SpawnImpactEffect(JuiceParticles particles,
                         const DirectX::XMFLOAT3 &position, float power,
                         JudgeType judge);
  void SpawnMaterialEffect(JuiceParticles particles, JuiceTerrains terrains,
                           const DirectX::XMFLOAT3 &position,
                           game::components::TerrainMaterial material,
                           float strength);
  void SpawnRippleEffect(JuiceParticles particles, JuiceTerrains terrains,
                         const DirectX::XMFLOAT3 &position, float baseRadius,
                         float strength,
                         game::components::TerrainMaterial material);
  void SpawnConfetti(JuiceParticles particles,
                     const DirectX::XMFLOAT3 &position, float burstPower);

  /** @brief カメラシェイクを更新します。 */
  void UpdateCameraShake(float dt, ecs::Entity cameraEntity,
                         JuiceCameras cameras);

  /** @brief 視野角（FOV）アニメーションを更新します。 */
  void UpdateFov(float dt, ecs::Entity cameraEntity, JuiceCameras cameras);

  /** @brief 弾道軌跡（トレイル）を更新します。 */
  void UpdateTrail(float dt, ecs::Entity targetEntity, JuiceParticles particles,
                   JuiceBall ball, const components::GolfGameState *state);

  /** @brief 着弾パーティクルを更新します。 */
  void UpdateImpactParticles(float dt, JuiceParticles particles);

  /** @brief 環境パーティクルを更新します。 */
  void UpdateEnvironmentParticles(float dt, JuiceParticles particles,
                                  JuiceTerrains terrains);

  /** @brief マテリアル別の接地面エフェクトを更新します。 */
  void UpdateSurfaceEffects(float dt, ecs::Entity targetEntity,
                            JuiceParticles particles, JuiceBall ball,
                            JuiceTerrains terrains,
                            const components::GolfGameState *state);

  /** @brief 水面波紋（リップル）を更新します。 */
  void UpdateRipples(float dt, JuiceParticles particles);

  /**
   * @brief FOVパンチ効果を減衰更新します。
   * @param dt 経過時間[秒]
   * @return 現在の追加FOV量
   */
  float UpdateFovPunch(float dt);

  /** @brief 環境パーティクルを発生させます。 */
  void EmitEnvironmentParticles(float dt, ecs::Entity targetEntity,
                                JuiceParticles particles, JuiceBall ball,
                                const components::GolfGameState *state);

  /** @brief トレイル用エンティティ群を生成します。 */
  void CreateTrailEntities(ecs::World &world,
                           resources::ResourceManager &resource);

  /** @brief 着弾パーティクル用エンティティ群を生成します。 */
  void CreateImpactParticleEntities(ecs::World &world,
                                   resources::ResourceManager &resource);

  /** @brief 環境パーティクル用エンティティ群を生成します。 */
  void CreateEnvironmentParticleEntities(ecs::World &world,
                                       resources::ResourceManager &resource);

  /** @brief 接地面エフェクト用エンティティ群を生成します。 */
  void CreateSurfaceEffectEntities(ecs::World &world,
                                  resources::ResourceManager &resource);

  /**
   * @brief マテリアルに応じた接地跡を配置します。
   * @param particles 演出用エンティティの Transform / MeshRenderer
   * @param terrains 跡を置く地形
   * @param position 配置座標
   * @param scale スケール
   * @param lifetime 生存時間[秒]
   * @param color カラー値
   */
  void SpawnSurfaceMark(JuiceParticles particles, JuiceTerrains terrains,
                        const DirectX::XMFLOAT3 &position,
                        game::components::TerrainMaterial material,
                        float scale, float lifetime,
                        const DirectX::XMFLOAT4 &color);

  /** @brief リップル用エンティティ群を生成します。 */
  void CreateRippleEntities(ecs::World &world,
                           resources::ResourceManager &resource);
  ecs::EntityOwner m_entityOwner;
};

/**
 * @brief GameJuiceSystem::Update を ecs::RunSystem から呼ぶための関数
 * @details 先頭の juice と dt と 2 つのエンティティは呼ぶ側が渡し、残りは world から渡る。
*/
void UpdateEffects(GameJuiceSystem &juice, float dt, ecs::Entity cameraEntity,
                   ecs::Entity targetEntity, JuiceCameras cameras,
                   JuiceParticles particles, JuiceBall ball,
                   JuiceTerrains terrains,
                   const components::GolfGameState *state);

/** @brief GameJuiceSystem::SpawnPendingEffects を ecs::RunSystem から呼ぶための関数 */
void SpawnPendingEffects(GameJuiceSystem &juice, JuiceParticles particles,
                         JuiceTerrains terrains);

} // namespace game::systems
