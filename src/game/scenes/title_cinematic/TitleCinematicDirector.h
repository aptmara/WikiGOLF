#pragma once
/**
 * @file TitleCinematicDirector.h
 * @brief タイトル画面の初期化、フレーム更新、スキップ処理。
 */

#include "TitleArticlePageMesh.h"
#include "TitleArticleTextureBuilder.h"
#include "TitleCinematicMotion.h"
#include "TitleCinematicBiomes.h"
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

#ifdef WIKIGOLF_DEBUG_TOOLS
namespace game::debug {
class DebugTitleInspector;
}
#endif

namespace game::scenes::title_cinematic {

/** @brief 個別UI要素の出現アニメーション設定 */
struct UiRevealItem {
  ecs::Entity entity = 0;
  float startTime = 15.20f;
  float duration = 0.72f;
  float offsetX = 0.0f;
  float offsetY = 0.0f;
};

/** @brief TitleScene からディレクターへ共有する既存エンティティ参照 */
struct TitleCinematicRefs {
  ecs::Entity cameraEntity = 0;
  ecs::Entity skyboxEntity = 0;
  ecs::Entity terrainEntity = 0;
  ecs::Entity globeEntity = 0;
  ecs::Entity teeLoEntity = 0;
  ecs::Entity shadowFocusEntity = 0;
  TitleTerrainLayout terrainLayout;
  const graphics::SkeletalModel *golferModel = nullptr; ///< タイトルシーンが所有するモデル。
  bool startAtMenu = false;
  ecs::Entity titleOrnamentEntity = 0;
  ecs::Entity titleLogoEntity = 0;
  /** @brief メニュー時のロゴの右端・上端・文字サイズ（0 なら動かさない） */
  float logoMenuRight = 0.0f;
  float logoMenuTop = 0.0f;
  float logoMenuFontSize = 0.0f;
  std::vector<UiRevealItem> uiTextItems;
  std::vector<UiRevealItem> uiImageItems;
  std::vector<UiRevealItem> uiButtonItems;
  std::vector<ecs::Entity> fadeTexts;
  std::vector<ecs::Entity> fadeImages;
  std::vector<ecs::Entity> menuButtons;
};

/** @brief 経過時間に応じてカメラ、打球、記事、環境、メニューの状態を更新する。 */
class TitleCinematicDirector {
public:
  static constexpr float kLeadIn = TitleCinematicMotion::kLeadIn;
  static constexpr float kTimelineEnd = TitleCinematicMotion::kTimelineEnd;
  static constexpr float kDuration = kTimelineEnd + kLeadIn;
  /** @brief メニューの表示時刻を計算するときに経過時間から引く秒数。 */
  static constexpr float kUiDelay = 1.40f;

  /** @brief シーン内の3D演出用リソース・エンティティ・軌道を初期化します。 */
  void Initialize(core::GameContext &ctx, const TitleCinematicRefs &refs);

  /** @brief 導入を dt 秒進める。終了時とスキップ時に true を返す。 */
  bool Update(core::GameContext &ctx, float dt);

  /** @brief メイン描画の前に、リンクの内側に映る次の天候を描く。 */
  void RenderPortal(core::GameContext &ctx);

  /** @brief メニュー待機中の風、光粒、動植物の状態を更新する。 */
  void UpdateMenuIdle(core::GameContext &ctx, float dt);

  /** @brief メニューで決定したときの Wiki 球の打ち出し演出を開始します。 */
  void BeginMenuLaunch(core::GameContext &ctx);

  /** @brief 打ち出し演出を dt 秒進めます（UpdateMenuIdle の後に呼ぶ）。 */
  void UpdateMenuLaunch(core::GameContext &ctx, float dt);

  bool IsMenuLaunchActive() const { return m_launchActive; }
  /** @brief マウスの接触判定に渡す木・低木・花のエンティティを返す。 */
  const std::vector<ecs::Entity> &GetSceneryFoliageEntities() const {
    return m_sceneryFoliageEntities;
  }

  /** @brief 演出を最終フレーム状態まで即座に進めて完了させます。 */
  void SkipToEnd(core::GameContext &ctx);

  /** @brief 生成した演出用エンティティをすべて破棄します。 */
  void Shutdown(core::GameContext &ctx);

  float GetElapsedTime() const { return m_time; }
  bool IsFinished() const { return m_finished; }
  /** @brief クリックやキーで演出を飛ばして終えたか（最後まで見た場合は false） */
  bool WasSkipped() const { return m_skipped; }

private:
#ifdef WIKIGOLF_DEBUG_TOOLS
  friend class game::debug::DebugTitleInspector;
#endif
  struct PageActor {
    ecs::Entity entity = 0;
    ecs::Entity searchBarEntity = 0;
    /** @brief リンク内の映像を貼る平面のエンティティ。 */
    ecs::Entity previewEntity = 0;
    TitleArticlePageMesh mesh;
    TitleArticleTexture texture;
    TitleSearchBarTexture searchBarTex;
    DirectX::XMFLOAT3 restCenter{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 hitWorldPos{0.0f, 0.0f, 0.0f};
    float yaw = 0.0f;
    float hitTime = 0.0f;
    float width = 4.6f;
    float height = 5.75f;
    float flipDirection = 1.0f;
    float searchStart = 4.15f;
    float typeStart = 4.22f;
    float typeEnd = 4.82f;
    float appearStart = 4.86f;
    float appearDuration = 0.68f;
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

  struct MeadowButterfly {
    ecs::Entity entity = 0;
    resources::MeshHandle mesh;
    std::vector<graphics::Vertex> vertices;
    float phase = 0.0f;
    int zone = 0;
  };

  /** @brief 1フレーム分の打球のワールド座標と速度。打球前は先導光の位置を使う。 */
  struct ShotState {
    DirectX::XMFLOAT3 position{};
    DirectX::XMFLOAT3 velocity{};
    bool active = false;
  };
  /** @brief スキップ時に導入専用の描画と軌跡の履歴を消す。 */
  void HideIntroEffects(core::GameContext &ctx);
  /** @brief 現在の演出時刻から各エンティティの状態を計算する。 */
  void ApplyFrame(core::GameContext &ctx, float previousTime, float dt);
  /** @brief メニュー用フォントサイズでロゴの描画幅を測る。 */
  void MeasureMenuLogo(core::GameContext &ctx);
  /** @brief 視点と視線を設定し、画角をラジアンで更新する。 */
  void UpdateCamera(core::GameContext &ctx, float t);
  /** @brief 経過時間に応じて画面全体の色補正と光の強度を設定する。 */
  void UpdatePostProcess(core::GameContext &ctx, float t);
  void ResetTitlePostProcess(core::GameContext &ctx);
  /** @brief 前回時刻より後、現在時刻までに発生する効果音を再生して記録する。 */
  void UpdateAudioCues(core::GameContext &ctx, float previousTime, float t);

  void CreateTeeAndBall(core::GameContext &ctx);
  void CreateGolfer(core::GameContext &ctx);
  void UpdateGolfer(core::GameContext &ctx, float t, float dt);
  /** @brief 先導光から打球へ表示を引き継ぎ、風と紙片に渡す位置と速度を返す。 */
  ShotState UpdateShotBall(core::GameContext &ctx, float t);

  /** @brief 記事の表示、検索、衝突時刻を設定する。 */
  void ConfigureArticles();
  void CreateArticlePages(core::GameContext &ctx);
  /** @brief 記事の展開率、開口の半径、紙面の変形と球面への補間率を更新する。 */
  void UpdateArticlePages(core::GameContext &ctx, float previousTime, float t,
                          float dt);
  void UpdateArticleBurst(core::GameContext &ctx, float t);
  /** @brief 各記事の球面上の位置、回転、サイズと透明度を計算する。 */
  void UpdateArticleShell(core::GameContext &ctx, float t);
  /** @brief 球面上の12個の点と、それらを結ぶ30本の線の座標と透明度を更新する。 */
  void UpdateGlobeNodesAndEdges(core::GameContext &ctx, float t,
                                const DirectX::XMFLOAT3 &cameraEye);
  void UpdateGlobeReveal(core::GameContext &ctx, float t);

  void CreateRibbonsAndPond(core::GameContext &ctx);
  RibbonStrip CreateRibbonStrip(core::GameContext &ctx, size_t segmentCount,
                                resources::ShaderHandle shader);
  /** @brief 中心線上の各点からカメラに向く左右の頂点を求め、頂点バッファを更新する。 */
  void UpdateRibbonGeometry(core::GameContext &ctx, RibbonStrip &ribbon,
                            const std::vector<DirectX::XMFLOAT3> &points,
                            const DirectX::XMFLOAT3 &cameraEye, float headWidth,
                            float tailWidth, const DirectX::XMFLOAT4 &headColor,
                            const DirectX::XMFLOAT4 &tailColor);
  void UpdateTrails(core::GameContext &ctx, float t,
                    const DirectX::XMFLOAT3 &cameraEye);
  void UpdateGuideTrail(core::GameContext &ctx, float t,
                        const DirectX::XMFLOAT3 &cameraEye);
  void UpdateShotTrail(core::GameContext &ctx, float t,
                       const DirectX::XMFLOAT3 &cameraEye);
  void UpdateOrbitWake(core::GameContext &ctx, float t,
                       const DirectX::XMFLOAT3 &cameraEye);
  void UpdateLinkArches(core::GameContext &ctx, float t,
                        const DirectX::XMFLOAT3 &cameraEye);
  void UpdateLinkRings(core::GameContext &ctx, float t,
                       const DirectX::XMFLOAT3 &cameraEye,
                       const DirectX::XMMATRIX &cameraBasis);
  void UpdatePortalRings(core::GameContext &ctx, float t,
                         const DirectX::XMFLOAT3 &cameraEye);
  void UpdateSpeedLines(core::GameContext &ctx, float t,
                        const DirectX::XMFLOAT3 &cameraEye,
                        const DirectX::XMMATRIX &cameraBasis);
  void UpdateWindRibbons(core::GameContext &ctx, float t,
                         const DirectX::XMFLOAT3 &cameraEye,
                         const DirectX::XMMATRIX &cameraBasis);
  void UpdateOrbitalRings(core::GameContext &ctx, float t,
                          const DirectX::XMFLOAT3 &cameraEye);
  void UpdateShotShock(core::GameContext &ctx, float t,
                       const DirectX::XMFLOAT3 &cameraEye);
  void UpdateGlobeShock(core::GameContext &ctx, float t,
                        const DirectX::XMFLOAT3 &cameraEye);

  void CreateShardsAndParticles(core::GameContext &ctx, bool prepareFlyover);
  void CreatePaperShards(core::GameContext &ctx,
                         resources::ShaderHandle pageShader,
                         resources::MeshHandle quadMesh);
  /** @brief 発生時の初速、空気抵抗、重力、打球の気流から紙片の位置と角度を更新する。 */
  void IntegrateShards(float previousTime, float t, float dt,
                       const ShotState &shot);
  /** @brief 紙片同士と打球との衝突後の速度を紙片に書き戻す。 */
  void ResolveShardCollisions(const ShotState &shot);
  void DrawShards(core::GameContext &ctx, float t,
                  const DirectX::XMFLOAT3 &cameraEye, float gather);
  void UpdateParticles(core::GameContext &ctx, float previousTime, float t,
                       float dt, const DirectX::XMFLOAT3 &cameraEye,
                       const ShotState &shot);
  void UpdateGuideGlow(core::GameContext &ctx, float t,
                       const DirectX::XMFLOAT3 &cameraEye,
                       const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateImpactSparks(core::GameContext &ctx, float t,
                          const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateGrassParticles(core::GameContext &ctx, float t,
                            const DirectX::XMFLOAT3 &cameraEye,
                            const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateMotes(core::GameContext &ctx, float t,
                   const DirectX::XMFLOAT3 &cameraEye,
                   const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateBursts(core::GameContext &ctx, float t,
                    const DirectX::XMFLOAT3 &cameraEye,
                    const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateDivots(core::GameContext &ctx, float t,
                    const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateArchPulses(core::GameContext &ctx, float t,
                        const DirectX::XMFLOAT4 &cameraRotation);
  void UpdateCupRings(core::GameContext &ctx, float t);

  void CreatePond(core::GameContext &ctx);
  WaterCrown CreateWaterCrown(core::GameContext &ctx,
                              resources::ShaderHandle shader);
  void UpdateWaterCrown(core::GameContext &ctx, WaterCrown &crown,
                        const DirectX::XMFLOAT3 &origin, float age,
                        float scale);
  /** @brief 2回の着水からの経過秒で、しぶきと波紋の位置と大きさを更新する。 */
  void UpdateWaterParticles(core::GameContext &ctx, float t,
                            const DirectX::XMFLOAT4 &cameraRotation);
  void CreateLilyPads(core::GameContext &ctx);
  void UpdateLilyPads(core::GameContext &ctx, float clock, float timelineT);

  void CreateBirds(core::GameContext &ctx);
  void UpdateBirds(core::GameContext &ctx, float clock, float timelineT);
  void CreateAzaleaPetals(core::GameContext &ctx);
  void UpdateAzaleaPetals(core::GameContext &ctx, float clock,
                          float timelineTime);
  void CreateButterfliesAndLeaves(core::GameContext &ctx);
  void UpdateButterfliesAndLeaves(core::GameContext &ctx, float clock,
                                  float timelineTime,
                                  const DirectX::XMFLOAT3 &cameraEye,
                                  bool isMenuIdle);
  /** @brief 視線の水平成分と球の地上高から芝の風向と強さを更新する。 */
  void UpdateGrassWindAndImpulses(core::GameContext &ctx, float previousTime,
                                  float t, float dt,
                                  const DirectX::XMFLOAT3 &cameraEye,
                                  const DirectX::XMFLOAT3 &cameraForward,
                                  const DirectX::XMFLOAT3 &ballPos,
                                  bool ballActive);
  void UpdateSceneryShockwave(core::GameContext &ctx, float t, bool isMenuIdle);
  void CreateSunburst(core::GameContext &ctx,
                      resources::ShaderHandle ribbonShader);
  void CreateSunShafts(core::GameContext &ctx,
                       resources::ShaderHandle ribbonShader);
  void UpdateSunShafts(core::GameContext &ctx, float t,
                       const DirectX::XMFLOAT3 &cameraEye, bool isMenuIdle);
  void UpdateLensFlares(core::GameContext &ctx,
                        const DirectX::XMFLOAT3 &cameraEye,
                        const DirectX::XMFLOAT4 &cameraRotation, float t,
                        bool isMenuIdle);

  void PrepareMenu(core::GameContext &ctx);
  void CreateTitleLetterReveal(core::GameContext &ctx);
  /** @brief ロゴとメニューの座標と不透明度を更新する。forceComplete が真なら最終値を設定する。 */
  void UpdateMenuLayoutAndOpacity(core::GameContext &ctx, float t,
                                  bool forceComplete);

  ecs::EntityOwner m_owner;
  TitleCinematicBiomes m_biomes;
  TitleCinematicRefs m_refs;
  std::vector<resources::MeshHandle> m_dynamicMeshes; ///< 演出終了後にシーンと一緒に解放するメッシュ。
  ecs::Entity m_introCover = 0;
  float m_time = 0.0f; /**< 導入の経過秒。演出時刻はここから kLeadIn を引く。 */
  float m_sceneClock = 0.0f; /**< メニューに移っても進む環境演出の時刻。 */
  bool m_finished = false;
  bool m_skipped = false;

  TitleCinematicMotion m_motion;

  ecs::Entity m_shotBallEntity = 0;
  DirectX::XMFLOAT3 m_approachLightPos{0.0f, 0.0f, 0.0f};
  ecs::Entity m_approachGlow = 0;
  float m_shotBallScale = 1.0f;
  ecs::Entity m_shotTeeEntity = 0;
  ecs::Entity m_pondEntity = 0;
  std::array<ecs::Entity, 4> m_teeMarkers{};

  ecs::Entity m_golferEntity = 0;
  resources::MeshHandle m_golferMesh;
  std::vector<graphics::Vertex> m_golferScratch;
  DirectX::XMFLOAT3 m_golferPos{0.0f, 0.0f, 0.0f};
  float m_golferYaw = 0.0f;

  struct ExtraArticleSlot {
    float theta = 0.0f;
    float phi = 0.0f;
    float snapOrder = 0.0f;
    float randA = 0.0f;
    float randB = 0.0f;
  };

  Microsoft::WRL::ComPtr<ID3D11Texture2D> m_portalColor;
  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_portalTarget;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_portalView;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> m_portalDepth;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_portalDepthView;
  unsigned m_portalWidth = 0;
  unsigned m_portalHeight = 0;
  std::array<PageActor, 3> m_pages;
  std::array<ecs::Entity, 192> m_extraArticles{};
  std::array<ecs::Entity, 48> m_articleBurst{};
  std::array<ExtraArticleSlot, 192> m_extraSlots{};
  RibbonStrip m_ballRibbon;
  RibbonStrip m_approachLightTrail;
  std::vector<std::pair<float, DirectX::XMFLOAT3>> m_approachLightSamples;
  RibbonStrip m_globeEdges;
  std::array<ecs::Entity, 12> m_globeNodes{};
  std::array<RibbonStrip, 2> m_orbitWake;
  RibbonStrip m_clubRibbon;
  RibbonStrip m_impactShockRing;
  RibbonStrip m_meadowShockRing;
  std::vector<std::pair<float, DirectX::XMFLOAT3>> m_clubTrailSamples;
  std::array<RibbonStrip, 2> m_linkArches;
  std::array<RibbonStrip, 3> m_linkImpactRings;
  std::array<RibbonStrip, 12> m_portalRings;
  std::array<RibbonStrip, 12> m_speedLines;
  std::array<RibbonStrip, 6> m_windRibbons;
  std::array<RibbonStrip, 2> m_orbitalRings;

  std::vector<PaperShard> m_shards;
  std::vector<ecs::Entity> m_grassParticles;
  std::vector<ecs::Entity> m_divotParticles;
  std::vector<ecs::Entity> m_shotImpactStreaks;
  ecs::Entity m_shotImpactFlash = 0;
  ecs::Entity m_ballBirthHalo = 0;
  std::vector<ecs::Entity> m_motes;
  std::array<ecs::Entity, 12> m_flyoverMist{};
  std::vector<ecs::Entity> m_waterDrops;
  std::vector<ecs::Entity> m_archPulses;
  std::array<ecs::Entity, 10> m_lensFlares{};
  ecs::Entity m_ballGlintEntity = 0;
  std::array<ecs::Entity, 4> m_waterRings{};
  std::array<WaterCrown, 2> m_waterCrowns;
  ecs::Entity m_birthSunburstEntity = 0;
  resources::MeshHandle m_birthSunburstMesh;
  std::array<ecs::Entity, 8> m_sunShafts{};
  resources::MeshHandle m_sunShaftMesh;
  std::array<ecs::Entity, 2> m_cupRings{};
  std::array<SparkBurst, 5> m_bursts;
  std::array<SoaringBird, 5> m_birds;
  std::array<LilyPad, course::kPadSpecs.size()> m_lilyPads;
  std::array<ecs::Entity, 18> m_azaleaPetals{};
  resources::MeshHandle m_azaleaPetalMesh;
  std::array<MeadowButterfly, 8> m_butterflies;
  std::array<ecs::Entity, 32> m_driftingLeaves{};
  std::vector<ecs::Entity> m_sceneryFoliageEntities;

  struct LetterReveal {
    ecs::Entity entity = 0;
    float baseX = 0.0f;
    float baseY = 0.0f;
    float slotCenterX = 640.0f;
    float startTime = 0.0f;
    float duration = 0.88f;
    DirectX::XMFLOAT4 baseColor{1.0f, 0.95f, 0.7f, 1.0f};
  };

  struct AnimatedUiRecord {
    ecs::Entity entity = 0;
    float baseX = 0.0f;
    float baseY = 0.0f;
    float startTime = 0.0f;
    float duration = 0.72f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
  };

  std::vector<LetterReveal> m_titleLetters;
  std::vector<AnimatedUiRecord> m_animTexts;
  std::vector<AnimatedUiRecord> m_animImages;
  std::vector<AnimatedUiRecord> m_animButtons;
  float m_ornamentBaseX = 0.0f;
  float m_logoBaseX = 0.0f;
  float m_logoBaseY = 0.0f;
  float m_logoBaseW = 0.0f;
  float m_logoBaseFont = 0.0f;
  float m_logoBaseShadow = 0.0f;
  float m_logoBaseOutline = 0.0f;
  float m_logoMenuTextW = 0.0f;
  float m_ornamentBaseY = 0.0f;

  bool m_launchActive = false;
  float m_launchTime = 0.0f;
  DirectX::XMFLOAT3 m_launchStart{0.0f, 2.7f, 0.0f};
  DirectX::XMFLOAT4 m_launchBaseRot{0.0f, 0.0f, 0.0f,
                                    1.0f}; /**< 打ち出し開始時の球の回転 */
  std::vector<DirectX::XMFLOAT3> m_launchTrail;
  float m_launchTrailClock = 0.0f; /**< 光跡に点を足す間隔を測る */
  float m_launchBaseScale = 3.42f; /**< 打ち出し開始時の球の大きさ */
};

} // namespace game::scenes::title_cinematic
