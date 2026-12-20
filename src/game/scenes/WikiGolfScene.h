#pragma once
/**
 * @file WikiGolfScene.h
 * @brief WikiGolfのメインゲームシーン
*/

#include "../../core/Scene.h"
#include "../../ecs/Entity.h"
#include "../components/WikiComponents.h"
#include "../../graphics/SkyboxTextureGenerator.h"
#include "../../graphics/WikiTextureGenerator.h"
#include "../systems/GameJuiceSystem.h"
#include "../systems/MapSys.h"
#include "../systems/ParticleRenderSystem.h"
#include "../controllers/AimPinController.h"
#include "../controllers/shotguide/ShotGuideController.h"
#include "../controllers/shotguide/StaticBoxObstacles.h"
#include "../controllers/BallFastForwardIndicator.h"
#include "../controllers/BallFastForwardTimer.h"
#include "../controllers/CameraController.h"
#include "../controllers/ClubController.h"
#include "../controllers/MinimapController.h"
#include "../controllers/ShotController.h"
#include "../controllers/ArticleTransitionController.h"
#include "../controllers/WikiGolfHUD.h"
#include "WikiPageLoader.h"
#include "../controllers/TutorialOverlayController.h"

#include "../systems/ParticleSystem.h"
#include "../systems/SlopeVisualizationSystem.h"
#include "../systems/TimeOfDaySystem.h"
#include "../systems/WikiClient.h"
#include "../systems/WikiShortestPath.h"
#include "../systems/WikiTerrainSystem.h"
#include "../utils/MapViewState.h"
#include "../utils/PageHistoryUtils.h"
#include "../utils/ScreenFade.h"
#include "ResultScene.h"
#include <DirectXMath.h>
#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace core {
struct GameContext;
}

namespace game::components {
struct GolfGameState;
}

namespace game::scenes {

/**
 * @brief WikiGolfのゲームプレイシーンクラス
*/
class WikiGolfScene : public core::Scene {
public:
  const char *GetName() const override { return "WikiGolfScene"; }
  explicit WikiGolfScene(bool isTutorial = false);
  ~WikiGolfScene() override;

  void OnEnter(core::GameContext &ctx) override;
  void OnUpdate(core::GameContext &ctx) override;
  void Render(core::GameContext &ctx) override;
  void RenderOffscreen(core::GameContext &ctx) override;

  void OnExit(core::GameContext &ctx) override;

private:
  /** @brief ボールをスポーン*/
  void SpawnBall(core::GameContext &ctx);

  /** @brief フィールド（床・壁）作成*/
  void CreateField(core::GameContext &ctx);

  /** @brief チュートリアルの旗色解説用に実旗モデルを配置します。*/
  void CreateTutorialFlagSamples(core::GameContext &ctx);

  /** @brief チュートリアルの旗色解説用に配置した一時旗モデルを破棄します。*/
  void ClearTutorialFlagSamples(core::GameContext &ctx);

  /** @brief ページ遷移（値渡し：ホール削除後も安全に使用するため）*/
  void TransitionToPage(core::GameContext &ctx, const std::string &pageName);

  /** @brief 1 つ前の訪問ページへ戻ります。*/
  bool ReturnToPreviousPage(core::GameContext &ctx);

  /** @brief 現在の状態で前ページへ戻れるか判定します。*/
  bool CanReturnToPreviousPage(core::GameContext &ctx) const;

  /** @brief いま前ページへ戻ったときの罰打(行き止まりの記事なら0)を返します。*/
  int GetReturnToPreviousPagePenalty() const;

  /** @brief ポーズメニューを開きます。*/
  void OpenPauseScene(core::GameContext &ctx);

  /**
   * @brief カップイン判定（ボールがホール内で静止したか）
   * @return 遷移が発生した場合はtrue
*/
  bool CheckCupIn(core::GameContext &ctx);

  /** @brief カップイン後の喜び演出を開始します（終わり次第、遷移/リザルトへ進む）*/
  void BeginCupInCelebration(core::GameContext &ctx,
                             const DirectX::XMFLOAT3 &holePos);

  /** @brief 吸引を伴わないカップ接近時のスロー・ズーム演出を更新します。*/
  void UpdateCupApproachEffects(
      core::GameContext &ctx, const game::components::GolfGameState &state,
      const game::components::ShotState &shot, float dt);

  /** @brief 喜び演出中の更新。演出が終わったら保留していた遷移を実行します。*/
  void UpdateCupInCelebration(core::GameContext &ctx);

  /** @brief 喜び演出の締めのアイリスをロボットの顔へ追従させます。*/
  void UpdateCelebrationIris(core::GameContext &ctx);

  /** @brief プロシージャル旗のなびきと旗粒子を更新します。*/
  void UpdateProceduralFlagEffects(core::GameContext &ctx, float dt);

  /** @brief カメラとボールの間に入った木や岩をドット状フェードで薄くします。*/
  void UpdateCameraOcclusionFade(core::GameContext &ctx, float dt);

  /** @brief 現在クラブのフルスイング予測着地点を地面座標で返します。*/
  std::optional<DirectX::XMFLOAT3>
  CalculateFullSwingLandingTarget(core::GameContext &ctx) const;

  /**
   * @brief エイムピンまでの高低差・風を織り込んだ必要パワーを解き直します。
   * @param selectClub trueなら実効飛距離に最も近いクラブへ自動で切り替えます
   *        （ピン設置時）。falseならクラブはそのままで必要パワーだけ更新します
   *        （プレイヤーが手動でクラブを変えたとき）。
  */
  void RefreshAimPinSolution(core::GameContext &ctx, bool selectClub);

  /** @brief 着地地形とショット判定の結果画像を更新します。*/
  void UpdateResultVisuals(core::GameContext &ctx, float dt);

  /** @brief 予測軌道と方向ガイドを更新します。*/
  void UpdateTrajectoryAndGuide(core::GameContext &ctx,
                                game::components::GolfGameState &state,
                                game::components::ShotState &shot, float dt,
                                bool tutorialInputLocked, bool isMapView);

  /** @brief HUDとショット後の演出システムを更新します。*/
  void UpdateHudAndEffects(core::GameContext &ctx,
                           game::components::GolfGameState &state,
                           game::components::ShotState &shot, float dt);

  // === OnUpdate を段ごとに分けたもの（呼び出しの順序は WikiGolfSceneUpdate.cpp の OnUpdate を参照） ===

  /** @brief チュートリアルの入力制限。UpdateTutorialOverlay が書き、後続の段が読みます。*/
  struct TutorialFrameState {
    bool inputLocked = false;     /**< 演出などで入力を止めているか*/
    bool minimapVisible = false;  /**< ミニマップを見せる手順か*/
    game::controllers::TutorialInputPolicy policy; /**< 手順ごとに許す操作*/
  };

  /**
   * @brief このフレームのマウスとマップビューの状態。
   * @details OnUpdate がマウス座標を、UpdateMapView がマップの寸法と状態を書きます。
   *          UpdateAimPinInput はマップを閉じたときに isMapView を更新します。
   *          それ以外の段は読むだけです。
  */
  struct MapViewFrame {
    int mouseX = 0;
    int mouseY = 0;
    float fieldW = 80.0f;
    float fieldD = 120.0f;
    bool wasMapView = false;            /**< フレームの開始時点でマップビューだったか*/
    bool isMapView = false;             /**< 入力処理のあとのマップビューか*/
    bool pointerOverHudControls = false; /**< ポインターがHUDの操作部品の上にあるか*/
  };

  /** @brief ボール静止時の地形判定の結果。*/
  struct BallStopTerrainResult {
    std::string terrainTex;   /**< 表示する着地地形の画像*/
    bool treatAsOB = false;   /**< 水・溶岩などでOB扱いにしたか*/
  };

  /** @brief デイリーチャレンジの経過時間を進めます。*/
  void UpdateDailyChallengeTimer(game::components::GolfGameState &state, float dt);

  /** @brief ページローダーの非同期経路評価と、近くのホール看板の更新を行います。*/
  void UpdatePageLoaderAsync(core::GameContext &ctx);

  /**
   * @brief 記事遷移中の更新を行います。
   * @return 遷移中でこのフレームの更新を終える場合はtrue
  */
  bool UpdateTransitionPhase(core::GameContext &ctx, float dt);

  /** @brief 記事遷移の演出が終わったときに、プレイ状態へ戻します。*/
  void OnTransitionFinished(core::GameContext &ctx);

  /** @brief チュートリアルのオーバーレイを作り、HUD・ミニマップ・イベントカメラの目標を設定します。*/
  void SetupTutorialOverlayAfterTransition(core::GameContext &ctx);

  /**
   * @brief チュートリアルのオーバーレイを更新し、入力制限を tutorial へ書き出します。
   * @return チュートリアル終了の処理に入り、このフレームの更新を終える場合はtrue
  */
  bool UpdateTutorialOverlay(core::GameContext &ctx,
                             const game::components::GolfGameState &state,
                             TutorialFrameState &tutorial);

  /** @brief チュートリアル終了後に、Wikipediaへの接続を確かめて次のシーンへ進みます。*/
  void UpdateTutorialConnectionCheck(core::GameContext &ctx);

  /** @brief チュートリアルの手順が変わったときに、案内するホールへ視点を向けます。*/
  void ApplyTutorialStepGuidance(core::GameContext &ctx,
                                 const game::components::GolfGameState &state);

  /**
   * @brief リンク先のホールへカメラを向けます（必要ならエイムピンも置きます）。
   * @return 該当するホールが見つかった場合はtrue
  */
  bool GuideTowardsHole(core::GameContext &ctx,
                        const game::components::GolfGameState &state,
                        const std::string &linkTarget, bool placeAimPin);

  /** @brief ミニマップとマップビューを更新し、マップビューの状態を view へ書き出します。*/
  void UpdateMapView(core::GameContext &ctx, float dt,
                     const TutorialFrameState &tutorial, MapViewFrame &view);

  /**
   * @brief Escでのポーズと、Backspaceでの前ページへの戻りを処理します。
   * @return シーン遷移などでこのフレームの更新を終える場合はtrue
  */
  bool HandlePauseAndBackKeys(core::GameContext &ctx,
                              const TutorialFrameState &tutorial,
                              const MapViewFrame &view);

  /** @brief エイムピンの設置と、設置後のカメラ・クラブの追従を更新します。*/
  void UpdateAimPinInput(core::GameContext &ctx,
                         const game::components::GolfGameState &state,
                         const game::components::ShotState &shot,
                         const TutorialFrameState &tutorial, MapViewFrame &view);

  /** @brief クラブの切り替え入力を処理します。*/
  void UpdateClubInput(core::GameContext &ctx,
                       const game::components::GolfGameState &state,
                       const game::components::ShotState &shot,
                       const TutorialFrameState &tutorial);

  /** @brief カメラの操作入力を処理します。*/
  void UpdateCameraInput(core::GameContext &ctx,
                         const TutorialFrameState &tutorial,
                         const MapViewFrame &view);

  /** @brief ショットの入力を処理し、打ったときの状態とスイング判定の表示を準備します。*/
  void UpdateShotInput(core::GameContext &ctx,
                       game::components::GolfGameState &state,
                       game::components::ShotState &shot,
                       const TutorialFrameState &tutorial,
                       const MapViewFrame &view);

  /** @brief クラブが最下点に達したタイミングでボールを発射します。*/
  void LaunchPendingShot(core::GameContext &ctx,
                         game::components::GolfGameState &state,
                         game::components::ShotState &shot, float dt);

  /** @brief クラブのアニメーションを更新します。*/
  void UpdateClubAnimation(core::GameContext &ctx, float dt);

  /** @brief 物理を1フレーム進めます（着地後の倍速とカップ接近のスローを反映します）。*/
  void StepPhysics(core::GameContext &ctx,
                   const game::components::GolfGameState &state,
                   const game::components::ShotState &shot, float dt);

  /** @brief 物理後のボール位置を使い、追従カメラを更新します。*/
  void UpdateFollowCamera(core::GameContext &ctx,
                          const TutorialFrameState &tutorial,
                          const MapViewFrame &view);

  /** @brief ボールが静止したかを確かめ、静止したら地形・OBの判定と結果表示へ進めます。*/
  void ResolveBallStop(core::GameContext &ctx,
                       game::components::GolfGameState &state,
                       game::components::ShotState &shot, float dt);

  /** @brief 止まった地点の地形を判定し、OBなら罰打とボールの戻しを行います。*/
  BallStopTerrainResult JudgeBallStopTerrain(
      core::GameContext &ctx, game::components::GolfGameState &state);

  /** @brief 着地地形の結果画像を表示し、着地した地形の効果音を鳴らします。*/
  void ShowTerrainResult(core::GameContext &ctx,
                         const game::components::GolfGameState &state,
                         const BallStopTerrainResult &result, bool wasOB);

  /** @brief 結果表示の終了とカメラ復帰を進めます。*/
  void UpdateShotResultPhases(core::GameContext &ctx,
                              game::components::ShotState &shot, float dt);

  ecs::Entity m_ballEntity = UINT32_MAX;
  ecs::Entity m_floorEntity = UINT32_MAX;
  ecs::Entity m_cameraEntity = UINT32_MAX;
  ecs::Entity m_clubModelEntity = UINT32_MAX;

  std::unique_ptr<game::controllers::CameraController>    m_cameraController;
  std::unique_ptr<game::controllers::MinimapController>   m_minimapController;
  std::unique_ptr<game::controllers::WikiGolfHUD>          m_hud;
  std::unique_ptr<game::controllers::ClubController>       m_clubController;
  std::unique_ptr<game::guide::ShotGuideController>        m_shotGuide; /**< 予測線・着地点・向きの表示*/
  game::guide::StaticBoxObstacles m_shotGuideObstacles; /**< 予測がぶつかる壁・障害物*/
  std::unique_ptr<game::controllers::ShotController>       m_shotController;
  std::unique_ptr<WikiPageLoader>                          m_pageLoader;
  std::unique_ptr<game::controllers::ArticleTransitionController> m_transitionController;
  std::unique_ptr<game::controllers::TutorialOverlayController>   m_tutorialOverlay;
  std::unique_ptr<game::controllers::AimPinController>            m_aimPinController;

  bool m_isTutorial = false;

  enum class ScenePhase { Playing, Celebrating, Transitioning };
  ScenePhase m_phase = ScenePhase::Playing;

  /**
   * @brief カメラの衝突判定（地形・壁）を行い、位置を補正する
   * @param ctx ゲームコンテキスト
   * @param targetPos カメラの目標位置
   * @param lookAtPos 注視点（ボール位置）
   * @param outPos 補正後のカメラ位置
   * @return 補正が行われたか
*/
  bool CheckCameraCollision(core::GameContext &ctx,
                            const DirectX::XMVECTOR &targetPos,
                            const DirectX::XMVECTOR &lookAtPos,
                            DirectX::XMVECTOR &outPos);

  // === Game Juice システム（演出効果） ===
  std::unique_ptr<game::systems::GameJuiceSystem> m_gameJuice;

  // === Wiki Terrain システム（地形生成） ===
  std::unique_ptr<game::systems::WikiTerrainSystem> m_terrainSystem;

  // === 傾斜可視化システム（パター保持時のグリーン高低差オーバーレイ） ===
  game::systems::SlopeVisualizationSystem m_slopeVisualization;

  // === Skybox システム（背景スカイボックス） ===
  std::unique_ptr<graphics::SkyboxTextureGenerator> m_skyboxGenerator;
  ecs::Entity m_skyboxEntity = UINT32_MAX; /**< スカイボックスエンティティ*/

  // === Environment システム（環境効果） ===
  game::systems::EnvironmentParticleSystem m_particleSystem;
  game::systems::ParticleRenderSystem m_particleRenderSystem;
  game::systems::TimeOfDaySystem m_timeOfDay;
  graphics::SkyboxTheme m_currentSkyboxTheme = graphics::SkyboxTheme::Default;

  // === テクスチャ・パス探索 ===
  std::unique_ptr<graphics::WikiTextureGenerator> m_textureGenerator;
  std::unique_ptr<game::systems::WikiShortestPath> m_shortestPath;

  game::utils::ScreenFade m_screenFade;

  // === 着地地形の結果画像（Fairway/Rough/Bunker/Green/OB） ===
  // スイング判定の結果画像とは別エンティティ・別アニメーションで演出する
  // （同じ質感にすると「どちらの結果か」が伝わりにくくなるため意図的に
  // 共通化しない）。
  enum class TerrainResultTier { Perfect, Good, Rough };

  ecs::Entity m_terrainImageEntity = UINT32_MAX;
  float m_terrainDisplayTimer = 0.0f;
  float m_terrainDisplayTotal = 2.0f;     // 表示開始時の合計秒数（tierごとのカーブ計算に使う）
  float m_terrainDisplayTargetW = 512.0f; // 表示完了時の目標サイズ
  float m_terrainDisplayTargetH = 256.0f;
  TerrainResultTier m_terrainDisplayTier = TerrainResultTier::Good;

  // === スイング判定の結果画像（Perfect/Great/Nice/Miss） ===
  ecs::Entity m_judgeImageEntity = UINT32_MAX;
  float m_judgeDisplayTimer = 0.0f;
  float m_judgeDisplayTotal = 2.0f;
  float m_judgeDisplayTargetW = 200.0f;
  float m_judgeDisplayTargetH = 80.0f;
  game::components::ShotJudgement m_judgeDisplayJudgement =
      game::components::ShotJudgement::None;

  // === 着地後の待機時間短縮（倍速）演出 ===
  // 着地10秒後に1.5倍速、その後2.5秒ごとに2.0倍速、4.0倍速、8.0倍速へ切り替わる。
  // タイマー（速度倍率の判定）とインジケーターUI（見た目）は責務を分離し、
  // それぞれ BallFastForwardTimer / BallFastForwardIndicator に実装する。
  ecs::Entity m_fastForwardIndicatorEntity = UINT32_MAX;
  game::controllers::BallFastForwardTimer m_fastForwardTimer;
  game::controllers::BallFastForwardIndicator m_fastForwardIndicator;
  float m_hudUpdateTimer = 0.0f;     /**< HUD静的表示の更新間引きタイマーです。*/
  float m_minimapUpdateTimer = 0.0f; /**< ミニマップ描画の更新間引きタイマーです。*/
  float m_flagEffectTimer = 0.0f;    /**< 旗なびき・粒子演出の時間です。*/
  std::vector<float> m_occlusionGroupAlpha; /**< 遮蔽フェードの組ごとの目標描画率(毎フレーム使い回し)*/
  float m_cupInBloomTimer = 0.0f;    /**< カップイン発光演出の残り時間です。*/
  float m_cupInBloomDuration = 0.0f; /**< カップイン発光演出の全体時間です。*/
  float m_shotBloomTimer = 0.0f;     /**< ショット発光演出の残り時間です。*/
  float m_shotBloomDuration = 0.0f;  /**< ショット発光演出の全体時間です。*/
  float m_shotBloomIntensity = 0.0f; /**< ショット発光演出の強さです。*/
  ecs::Entity m_cupInGlowHoleEntity = UINT32_MAX; /**< 発光中のホールです。*/
  ecs::Entity m_cupInGlowFlagEntity = UINT32_MAX; /**< 発光中の旗です。*/
  ecs::Entity m_cupInGlowPillarEntity = UINT32_MAX; /**< 発光中の光柱です。*/
  DirectX::XMFLOAT4 m_cupInGlowHoleBaseColor = {1, 1, 1, 1}; /**< ホール元色です。*/
  DirectX::XMFLOAT4 m_cupInGlowFlagBaseColor = {1, 1, 1, 1}; /**< 旗元色です。*/
  DirectX::XMFLOAT4 m_cupInGlowPillarBaseColor = {1, 1, 1, 1}; /**< 光柱元色です。*/
  bool m_pendingResultTransition = false; /**< リザルト遷移待ち中かどうかです。*/
  float m_pendingResultTimer = 0.0f; /**< リザルト遷移までの演出待機時間です。*/
  ResultData m_pendingResultData{}; /**< 遅延遷移で渡すリザルト情報です。*/

  /** @brief カップイン演出後に行う遷移の種類です。*/
  enum class CelebrationNext { None, TransitionPage, Result };
  CelebrationNext m_celebrationNext = CelebrationNext::None;
  std::string m_celebrationTargetPage; /**< 演出後に遷移する記事名です。*/
  float m_celebrationElapsed = 0.0f;   /**< 喜び演出の経過時間(タイムアウト用)です。*/
  bool m_celebrationIrisStarted = false; /**< 締めのアイリスを開始済みかどうかです。*/
  bool m_cupApproachEffectTriggered = false; /**< 現在のショットで接近演出を再生済みか。*/
  float m_cupApproachZoomTimer = 0.0f; /**< 接近ズームを維持する残り時間です。*/
  /** @brief インパクト確定からボール発射(クラブ最下点)までの残り秒数。負なら発射待ちなし。*/
  float m_pendingLaunchTimer = -1.0f;
  /** @brief インパクト確定時点のショット方向（スイング中にカメラが回っても変えない）です。*/
  DirectX::XMFLOAT3 m_pendingShotDirection = {0.0f, 0.0f, 1.0f};
  bool m_prevTutorialInputLocked = false; /**< チュートリアル演出入力ロックの解除検知用です。*/
  std::vector<ecs::Entity> m_tutorialFlagSampleEntities; /**< 旗色解説用の一時旗モデルです。*/
  /**
   * @brief チュートリアル中にカップイン SE が既に再生済みかどうか。
   * @details 毎フレーム CheckCupIn が走るためボールがカップに留まり続けると連打される。
   *          このフラグで1回だけ処理させる。
*/
  bool m_tutorialCupInFired = false;
  bool m_tutorialFairwayGuidanceApplied = false;
  bool m_tutorialGoalGuidanceApplied = false;

  struct TutorialConnectionState {
    std::atomic_bool completed = false;
    std::string title;
  };
  std::shared_ptr<TutorialConnectionState> m_tutorialConnectionState;
  bool m_tutorialConnectionChecking = false;
  float m_tutorialConnectionElapsed = 0.0f;
  ecs::Entity m_tutorialConnectionStatusEntity = 0;

  /** @brief ページ読み込み（WikiPageLoader へ委譲）*/

};

} // namespace game::scenes
