#pragma once
/**
 * @file TitleCinematicDirector.h
 * @brief タイトル画面導入の5幕3Dシネマティック演出ディレクター
 */

#include "TitleArticlePageMesh.h"
#include "TitleArticleTextureBuilder.h"
#include "TitleCinematicMath.h"
#include "TitleCinematicTerrain.h"
#include "../../../ecs/Entity.h"
#include "../../../ecs/EntityOwner.h"
#include "../../../graphics/SkeletalModel.h"
#include "../../../resources/ResourceManager.h"
#include <DirectXMath.h>
#include <array>
#include <vector>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/** @brief TitleScene からディレクターへ共有する既存エンティティ参照 */
struct TitleCinematicRefs {
  ecs::Entity cameraEntity = 0;
  ecs::Entity skyboxEntity = 0;
  ecs::Entity globeEntity = 0;
  ecs::Entity teeLoEntity = 0;
  ecs::Entity shadowFocusEntity = 0;
  TitleTerrainLayout terrainLayout;
  std::vector<ecs::Entity> fadeTexts;
  std::vector<ecs::Entity> fadeImages;
  std::vector<ecs::Entity> menuButtons;
};

/** @brief タイトル導入の5幕3D演出を統括するクラス */
class TitleCinematicDirector {
public:
  static constexpr float kDuration = 17.50f;

  /** @brief シーン内の3D演出用リソース・エンティティ・軌道を初期化します。 */
  void Initialize(core::GameContext &ctx, const TitleCinematicRefs &refs);

  /** @brief タイムラインを dt 秒進めて全エンティティを更新します。 */
  bool Update(core::GameContext &ctx, float dt);

  /** @brief タイトルメニュー待機中に穏やかな草原の風と光粒を継続更新します。 */
  void UpdateMenuIdle(core::GameContext &ctx, float dt);

  /** @brief 演出を最終フレーム状態まで即座に進めて完了させます。 */
  void SkipToEnd(core::GameContext &ctx);

  /** @brief 生成した演出用エンティティをすべて破棄します。 */
  void Shutdown(core::GameContext &ctx);

  float GetElapsedTime() const { return m_time; }
  bool IsFinished() const { return m_finished; }

private:
  struct PageActor {
    ecs::Entity entity = 0;
    TitleArticlePageMesh mesh;
    TitleArticleTexture texture;
    DirectX::XMFLOAT3 restCenter{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 hitWorldPos{0.0f, 0.0f, 0.0f};
    float yaw = 0.0f;
    float hitTime = 0.0f;
    float width = 4.6f;
    float height = 5.75f;
    float flipDirection = 1.0f;
    float appearStart = -1.0f;
    float appearDuration = 1.0f;
    bool impactTriggered = false;
  };

  struct RibbonStrip {
    ecs::Entity entity = 0;
    resources::MeshHandle mesh;
    std::vector<graphics::Vertex> vertices;
    size_t segmentCount = 0;
  };

  struct PaperShard {
    ecs::Entity entity = 0;
    int pageIndex = 0;
    float spawnTime = 0.0f;
    DirectX::XMFLOAT3 origin{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 position{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 initialVelocity{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 velocity{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 spinAxis{0.0f, 1.0f, 0.0f};
    DirectX::XMFLOAT4 uvRect{0.0f, 0.0f, 0.25f, 0.22f};
    float spinSpeed = 6.0f;
    float angle = 0.0f;
    float mass = 0.22f;
    float radius = 0.18f;
    float scale = 0.28f;
    bool active = false;
  };

  struct SparkBurst {
    ecs::Entity halo = 0;
    std::vector<ecs::Entity> sparks;
    DirectX::XMFLOAT3 center{0.0f, 0.0f, 0.0f};
    float triggerTime = 0.0f;
    DirectX::XMFLOAT4 color{1.0f, 1.0f, 1.0f, 1.0f};
  };

  struct WaterCrown {
    ecs::Entity entity = 0;
    resources::MeshHandle mesh;
    std::vector<graphics::Vertex> vertices;
  };

  struct SoaringBird {
    ecs::Entity entity = 0;
    resources::MeshHandle mesh;
    std::vector<graphics::Vertex> vertices;
    float phase = 0.0f;
  };

  struct LilyPad {
    ecs::Entity entity = 0;
    DirectX::XMFLOAT2 xz{0.0f, 0.0f};
    float baseYaw = 0.0f;
    float scale = 1.0f;
    bool hasFlower = false;
  };

  void BuildTimelines(core::GameContext &ctx);
  void CreateGolfer(core::GameContext &ctx);
  void CreateArticlePages(core::GameContext &ctx);
  void CreateRibbonsAndPond(core::GameContext &ctx);
  void CreateShardsAndParticles(core::GameContext &ctx);
  void CreateBirds(core::GameContext &ctx);
  void CreateLilyPads(core::GameContext &ctx);
  void CreateAzaleaPetals(core::GameContext &ctx);

  void UpdateCamera(core::GameContext &ctx, float t);
  void UpdateGolfer(core::GameContext &ctx, float t, float dt);
  void UpdateBirds(core::GameContext &ctx, float clock, float timelineT);
  void UpdateLilyPads(core::GameContext &ctx, float clock, float timelineT);
  void UpdateAzaleaPetals(core::GameContext &ctx, float clock, float tlT);
  void UpdateGrassWindAndImpulses(core::GameContext &ctx, float prevT, float t,
                                  float dt, const DirectX::XMFLOAT3 &camPos,
                                  const DirectX::XMFLOAT3 &camFwd,
                                  const DirectX::XMFLOAT3 &ballPos,
                                  bool ballActive);
  void UpdateArticlePages(core::GameContext &ctx, float prevT, float t, float dt);
  void UpdateBallAndRibbons(core::GameContext &ctx, float t,
                            const DirectX::XMFLOAT3 &camPos,
                            DirectX::XMFLOAT3 &outBallPos,
                            DirectX::XMFLOAT3 &outBallVel,
                            bool &outBallActive);
  void UpdateShardsAndParticles(core::GameContext &ctx, float prevT, float t,
                                float dt, const DirectX::XMFLOAT3 &camPos,
                                const DirectX::XMFLOAT3 &ballPos,
                                const DirectX::XMFLOAT3 &ballVel,
                                bool ballActive);
  void UpdatePostProcess(core::GameContext &ctx, float t);
  void ResetTitlePostProcess(core::GameContext &ctx);
  void UpdateAudioCues(core::GameContext &ctx, float prevT, float t);
  void ApplyUiReveal(core::GameContext &ctx, float reveal);
  RibbonStrip CreateRibbonStrip(core::GameContext &ctx, size_t segmentCount,
                                resources::ShaderHandle shader);
  void UpdateRibbonGeometry(core::GameContext &ctx, RibbonStrip &ribbon,
                            const std::vector<DirectX::XMFLOAT3> &points,
                            const DirectX::XMFLOAT3 &camPos, float headWidth,
                            float tailWidth, const DirectX::XMFLOAT4 &headColor,
                            const DirectX::XMFLOAT4 &tailColor);
  WaterCrown CreateWaterCrown(core::GameContext &ctx,
                              resources::ShaderHandle shader);
  void UpdateWaterCrown(core::GameContext &ctx, WaterCrown &crown,
                        const DirectX::XMFLOAT3 &origin, float age,
                        float scale);

  ecs::EntityOwner m_owner;
  TitleCinematicRefs m_refs;
  float m_time = 0.0f;
  float m_sceneClock = 0.0f;
  bool m_finished = false;

  TimedSpline3D m_camPosSpline;
  TimedSpline3D m_camLookSpline;
  TimedSpline3D m_ballSpline;

  ecs::Entity m_shotBallEntity = 0;
  float m_shotBallScale = 1.0f;
  ecs::Entity m_shotTeeEntity = 0;
  ecs::Entity m_pondEntity = 0;
  std::array<ecs::Entity, 4> m_teeMarkers{};

  ecs::Entity m_golferEntity = 0;
  graphics::SkeletalModel m_golferModel;
  resources::MeshHandle m_golferMesh;
  std::vector<graphics::Vertex> m_golferScratch;
  bool m_golferValid = false;
  DirectX::XMFLOAT3 m_golferPos{0.0f, 0.0f, 0.0f};
  float m_golferYaw = 0.0f;

  std::array<PageActor, 3> m_pages;
  RibbonStrip m_ballRibbon;
  RibbonStrip m_clubRibbon;
  RibbonStrip m_impactShockRing;
  RibbonStrip m_meadowShockRing;
  std::vector<std::pair<float, DirectX::XMFLOAT3>> m_clubTrailSamples;
  std::array<RibbonStrip, 2> m_linkArches;
  std::array<RibbonStrip, 6> m_windRibbons;
  std::array<RibbonStrip, 2> m_orbitalRings;

  std::vector<PaperShard> m_shards;
  std::vector<ecs::Entity> m_grassParticles;
  std::vector<ecs::Entity> m_divotParticles;
  std::vector<ecs::Entity> m_motes;
  std::vector<ecs::Entity> m_waterDrops;
  std::vector<ecs::Entity> m_archPulses;
  std::array<ecs::Entity, 6> m_lensFlares{};
  ecs::Entity m_ballGlintEntity = 0;
  std::array<ecs::Entity, 4> m_waterRings{};
  std::array<WaterCrown, 2> m_waterCrowns;
  ecs::Entity m_birthSunburstEntity = 0;
  resources::MeshHandle m_birthSunburstMesh;
  std::array<ecs::Entity, 3> m_sunShafts{};
  resources::MeshHandle m_sunShaftMesh;
  std::array<ecs::Entity, 2> m_cupRings{};
  std::array<SparkBurst, 5> m_bursts;
  std::array<SoaringBird, 5> m_birds;
  std::array<LilyPad, 10> m_lilyPads;
  std::array<ecs::Entity, 18> m_azaleaPetals{};
  resources::MeshHandle m_azaleaPetalMesh;
};

} // namespace game::scenes::title_cinematic
