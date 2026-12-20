/**
 * @file WikiGolfSceneUpdate.cpp
 * @brief WikiGolfシーンの毎フレーム更新を実装します。
*/

#include "WikiGolfScene.h"
#include "WikiGolfSceneSupport.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../core/Profiler.h"
#include "../../core/SceneManager.h"
#include "../../ecs/RunSystem.h"
#include "../../ecs/World.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/UIButton.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "../controllers/AimPinController.h"
#include "../devtools/DebugRaycastState.h"
#include "../controllers/ClubController.h"
#include "../controllers/MinimapController.h"
#include "../controllers/ShotFeedback.h"
#include "../controllers/TutorialOverlayController.h"
#include "../systems/AchievementEventBus.h"
#include "../systems/BallReactions.h"
#include "../systems/GrassFieldRenderer.h"
#include "../systems/PhysicsSystem.h"
#include "../utils/BallStopRules.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "../utils/JudgeFeedback.h"
#include "../utils/ProceduralFlag.h"
#include "../utils/TrajectorySimulation.h"
#include "../utils/UIConstants.h"
#include "LoadingScene.h"
#include "TitleScene.h"
#include "TitleSceneSupport.h"
#include "../utils/SoundCues.h"
#include "../../core/ScreenConstants.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>

#undef min
#undef max

namespace game::scenes {

using namespace DirectX;
using namespace game::components;

namespace {

/** @brief preferred の画像が Assets/textures にあればそれを、なければ fallback を返します。*/
std::string SelectExistingTexture(const std::string &preferred,
                                  const std::string &fallback) {
  if (std::filesystem::exists("Assets/textures/" + preferred)) {
    return preferred;
  }
  return fallback;
}

} // namespace

/**
 * @brief デイリーチャレンジの経過時間を進めます。
*/
void WikiGolfScene::UpdateDailyChallengeTimer(game::components::GolfGameState &state,
                                              float dt) {
  // デイリーの時間は打てる状態(Playing)の間だけ数える。記事の読み込みや
  // 遷移・喜びの演出中は止め、回線や演出の長さで差がつかないようにする。
  if (state.isDailyChallenge && !state.gameCleared &&
      m_phase == ScenePhase::Playing) {
    state.elapsedTimeSeconds += dt;
  }
}

/**
 * @brief ページローダーの非同期経路評価と、近くのホール看板の更新を行います。
*/
void WikiGolfScene::UpdatePageLoaderAsync(core::GameContext &ctx) {
  if (!m_pageLoader) return;
  PROFILE_SCOPE("WikiGolf.PageLoaderAsync");
  m_pageLoader->UpdateAsyncPathEvaluation(ctx);

  if (m_phase == ScenePhase::Playing) {
      if (auto* ballT = ctx.world.Get<game::components::Transform>(m_ballEntity)) {
          DirectX::XMFLOAT3 golferCenter{};
          const DirectX::XMFLOAT3* golferPosition = nullptr;
          if (m_clubController) {
              golferCenter = m_clubController->GetGolferPosition();
              golferCenter.y += m_clubController->GetGolferHeight() * 0.5f;
              golferPosition = &golferCenter;
          }
          m_pageLoader->UpdateNearbyHoleSignboards(
              ctx, ballT->position, m_cameraEntity, golferPosition);
      }
  }
}

/**
 * @brief チュートリアルのオーバーレイを作り、HUD・ミニマップ・イベントカメラの目標を設定します。
*/
void WikiGolfScene::SetupTutorialOverlayAfterTransition(core::GameContext &ctx) {
  m_tutorialOverlay = std::make_unique<game::controllers::TutorialOverlayController>();
  m_tutorialOverlay->Initialize(ctx.world, ctx.textRenderer);
  const auto tutorialPresentation =
      m_tutorialOverlay->GetPresentationPolicy();
  if (m_hud) {
      m_hud->SetTutorialPresentation(
          true, tutorialPresentation.courseInfo,
          tutorialPresentation.club,
          tutorialPresentation.minimap);
  }
  if (m_minimapController) {
      m_minimapController->SetTutorialHelpMode(
          ecs::EntitiesWith<game::components::UIText>(ctx.world), true);
      m_minimapController->SetVisible(
          game::controllers::MinimapController::Parts(ctx.world),
          tutorialPresentation.minimap);
  }
  CreateTutorialFlagSamples(ctx);

  std::vector<game::controllers::TutorialOverlayController::EventCameraTarget> targets = {
      { {0.0f, 15.0f, -25.0f}, {0.0f, 0.0f, -10.0f}, L"フェアウェイ", L"短く刈った芝です。まっすぐ、よく転がります。" },
      { {-15.0f, 15.0f, -15.0f}, {-15.0f, 0.0f, 0.0f}, L"ラフ", L"深い草です。飛ぶ距離が落ち、あまり転がりません。" },
      { {24.0f, 15.0f, -18.0f}, {24.0f, 0.0f, -3.0f}, L"バンカー", L"砂地です。ほとんど転がらず、出すには強く打つ必要があります。" },
      { {0.0f, 15.0f, 37.0f}, {0.0f, 0.0f, 52.0f}, L"グリーン", L"カップのまわりの、なめらかな芝です。とてもよく転がるので、弱めに打ちます。" },
      { {-24.0f, 15.0f, 5.0f}, {-24.0f, 0.0f, 20.0f}, L"池・溶岩・コースの外", L"入ると1打足されて、打つ前の場所からやり直しです。" }
  };
  std::vector<game::controllers::TutorialOverlayController::EventCameraTarget> flagTargets = {
      { {-37.5f, 10.0f, 18.0f}, {-37.5f, 1.4f, 30.0f}, L"赤い旗", L"ゴールの記事へのリンクです。ここに入れるとクリアです。" },
      { {-15.0f, 11.0f, 16.0f}, {-15.0f, 1.4f, 30.0f}, L"黄色・オレンジの旗", L"黄色はあと1記事、オレンジはあと2記事でゴールに着く近道です。" },
      { {15.0f, 11.0f, 16.0f}, {15.0f, 1.4f, 30.0f}, L"白・灰色・青の旗", L"白と灰色は遠回りのリンクです。青は、近さをまだ調べている途中です。" }
  };
  m_tutorialOverlay->SetEventCameraTargets(m_cameraEntity,
                                           std::move(targets),
                                           std::move(flagTargets));
}

/**
 * @brief 記事遷移の演出が終わったときに、プレイ状態へ戻します。
*/
void WikiGolfScene::OnTransitionFinished(core::GameContext &ctx) {
  m_phase = ScenePhase::Playing;
  m_prevTutorialInputLocked = false;
  // 次のステージ開始時は前のホールで使っていたクラブ（パター等）を
  // 持ち越さず、ドライバーに戻す
  if (m_clubController) {
    m_clubController->ResetToFirstClub(
        ctx.world.GetGlobal<game::components::GolfGameState>());
  }
  // ロード完了: HUD/ミニマップを再表示する
  if (m_hud) m_hud->SetVisible(true);
  if (m_minimapController) m_minimapController->SetVisible(
        game::controllers::MinimapController::Parts(ctx.world), true);
  if (m_tutorialOverlay) m_tutorialOverlay->SetVisible(true);
  if (m_cameraController) {
      m_cameraController->BeginReturnFromTransition(
          game::controllers::CameraReadTransforms(ctx.world));
      ecs::RunSystem(ctx.world, game::controllers::UpdateCamera,
                     *m_cameraController, ctx.frame.dt);
  }
  // チュートリアルオーバーレイはロード演出完了後に初期化する
  // （ロード中にUIが重なって表示されるのを防ぐ）
  if (m_isTutorial && !m_tutorialOverlay) {
    SetupTutorialOverlayAfterTransition(ctx);
  }
}

/**
 * @brief 記事遷移中の更新を行います。
 * @return 遷移中でこのフレームの更新を終える場合はtrue
*/
bool WikiGolfScene::UpdateTransitionPhase(core::GameContext &ctx, float dt) {
  if (m_phase != ScenePhase::Transitioning || !m_transitionController) {
    return false;
  }
  PROFILE_SCOPE("WikiGolf.Transition");
  // ページの構築はシーン側のページ読み込みが行うため、共有コンテキストごと包んで渡す
  game::controllers::ArticleTransitionController::PageBuild build;
  build.begin = [&](scenes::PageDataAsyncResult &&data, ecs::Entity ball,
                    ecs::Entity cam, ecs::Entity sky,
                    game::controllers::MinimapController *minimap) {
    if (m_pageLoader) {
      m_pageLoader->BeginBuildPage(ctx, std::move(data), ball, cam, sky,
                                   minimap);
    }
  };
  build.step = [&](std::chrono::milliseconds budget) {
    return m_pageLoader && m_pageLoader->StepBuildPageWithinFrameBudget(ctx, budget);
  };
  const auto transition = m_transitionController->Update(
      ctx.input, ctx.graphics, ctx.resource, ctx.textRenderer, ctx.world, dt,
      build);
  if (transition.freeCursor) {
    ctx.input.SetMouseCursorVisible(true);
    ctx.input.SetMouseCursorLocked(false);
  }
  const bool finished = transition.finished;
  if (!finished && m_transitionController->IsCourseIntroductionActive() &&
      m_clubController) {
      const DirectX::XMFLOAT3 introductionShotDirection = {0.0f, 0.0f, 1.0f};
      ecs::RunSystem(ctx.world, game::controllers::AnimateGolfer,
                     *m_clubController, dt, ctx.graphics, ctx.resource,
                     m_ballEntity, introductionShotDirection);
  }
  if (finished) {
    OnTransitionFinished(ctx);
  }
  return true;
}

/**
 * @brief チュートリアル終了後に、Wikipediaへの接続を確かめて次のシーンへ進みます。
*/
void WikiGolfScene::UpdateTutorialConnectionCheck(core::GameContext &ctx) {
  if (!m_tutorialConnectionChecking) {
    std::ofstream ofs("save_tutorial_done.flag");
    ofs << "done";

    LOG_INFO("WikiGolf", "Tutorial completed. Testing Wikipedia connection...");
    m_tutorialConnectionChecking = true;
    m_tutorialConnectionElapsed = 0.0f;
    m_tutorialConnectionStatusEntity = CreateEntity(ctx.world);
    auto &status = ctx.world.Add<components::UIText>(
        m_tutorialConnectionStatusEntity);
    status.text = L"Wikipediaへの接続を確認中...";
    status.x = 440.0f;
    status.y = 330.0f;
    status.width = 400.0f;
    status.height = 60.0f;
    status.style.fontSize = 22.0f;
    status.style.align = graphics::TextAlign::Center;
    status.style.color = {1.0f, 1.0f, 1.0f, 1.0f};
    status.style.bgColor = {0.15f, 0.2f, 0.3f, 0.95f};
    status.style.cornerRadius = 16.0f;
    status.layer = 2000;
    status.visible = false;
    m_tutorialConnectionState =
        std::make_shared<TutorialConnectionState>();
    auto connectionState = m_tutorialConnectionState;
    std::thread([connectionState]() {
      game::systems::WikiClient client;
      connectionState->title = client.FetchRandomPageTitle();
      connectionState->completed.store(true, std::memory_order_release);
    }).detach();
  }

  m_tutorialConnectionElapsed += ctx.frame.dt;
  // すぐ接続できたときは表示しない。
  if (m_tutorialConnectionElapsed >= 1.0f) {
    if (auto *status = ctx.world.Get<components::UIText>(
            m_tutorialConnectionStatusEntity)) {
      status->visible = true;
    }
  }
  const bool connectionCompleted =
      m_tutorialConnectionState &&
      m_tutorialConnectionState->completed.load(std::memory_order_acquire);
  const bool connectionTimedOut =
      m_tutorialConnectionElapsed >=
      title_scene_detail::kStartConnectionTimeoutSeconds;

  if (!connectionCompleted && !connectionTimedOut) return;

  std::string connectedTitle;
  if (connectionCompleted) {
    connectedTitle = m_tutorialConnectionState->title;
  }
  m_tutorialConnectionState.reset();
  m_tutorialConnectionChecking = false;
  m_tutorialConnectionElapsed = 0.0f;

  if (connectionCompleted && connectedTitle != "Error" &&
      !connectedTitle.empty()) {
    LOG_INFO("WikiGolf",
             "Wikipedia connection test passed after tutorial. Title: {}",
             connectedTitle);
    title_scene_detail::ResetStandardStartData(ctx);
    auto loadingScene = std::make_unique<LoadingScene>(
        []() { return std::make_unique<WikiGolfScene>(false); });
    ctx.sceneManager->ChangeScene(std::move(loadingScene));
  } else {
    if (connectionTimedOut) {
      LOG_WARN("WikiGolf",
               "Wikipedia connection test timed out after tutorial.");
    } else {
      LOG_WARN("WikiGolf",
               "Wikipedia connection test failed after tutorial.");
    }
    auto loadingScene = std::make_unique<LoadingScene>(
        []() {
          return std::make_unique<TitleScene>(
              title_scene_detail::kConnectionFailedMessage);
        });
    ctx.sceneManager->ChangeScene(std::move(loadingScene));
  }
}

/**
 * @brief チュートリアルの手順に合わせて、リンク先のホールへカメラを向けます（必要ならエイムピンも置きます）。
 * @return 該当するホールが見つかった場合はtrue
*/
bool WikiGolfScene::GuideTowardsHole(core::GameContext &ctx,
                                     const game::components::GolfGameState &state,
                                     const std::string &linkTarget,
                                     bool placeAimPin) {
  auto* ball = ctx.world.Get<game::components::Transform>(m_ballEntity);
  if (!ball) return false;
  for (const auto holeEntity : state.holes) {
    const auto* hole = ctx.world.Get<game::components::GolfHole>(holeEntity);
    const auto* holeTransform =
        ctx.world.Get<game::components::Transform>(holeEntity);
    if (!hole || !holeTransform || hole->linkTarget != linkTarget) continue;

    if (m_cameraController) {
      m_cameraController->AimYawTowards(ball->position,
                                        holeTransform->position);
    }
    if (placeAimPin && m_aimPinController) {
      const float distance = m_aimPinController->PlacePin(
          ctx.world, ctx.resource, m_ballEntity, holeTransform->position);
      if (distance >= 0.0f && m_clubController) {
        RefreshAimPinSolution(ctx, true);
        if (m_cameraController) {
          m_cameraController->BeginTargetFraming(
              holeTransform->position,
              m_clubController->GetRecommendedCameraDistance(
                  scene_detail::kFieldScale),
              game::controllers::CameraReadTransforms(ctx.world),
              game::controllers::CameraLenses(ctx.world));
        }
      }
    }
    return true;
  }
  return false;
}

/**
 * @brief チュートリアルの手順が変わったときに、案内するホールへ視点を向けます。
*/
void WikiGolfScene::ApplyTutorialStepGuidance(core::GameContext &ctx,
                                              const game::components::GolfGameState &state) {
  if (m_tutorialOverlay->GetStep() ==
          game::controllers::TutorialStep::LinkCup &&
      !m_tutorialFairwayGuidanceApplied) {
    m_tutorialFairwayGuidanceApplied =
        GuideTowardsHole(ctx, state, "フェアウェイ", true);
  }
  if (m_tutorialOverlay->GetStep() ==
          game::controllers::TutorialStep::GoalCup &&
      !m_tutorialGoalGuidanceApplied) {
    if (m_aimPinController) m_aimPinController->ClearPin(ctx.world);
    m_tutorialGoalGuidanceApplied = GuideTowardsHole(ctx, state, "ゴール", false);
  }
}

/**
 * @brief チュートリアルのオーバーレイを更新し、入力制限をtutorialへ書き出します。
 * @return チュートリアル終了の処理に入り、このフレームの更新を終える場合はtrue
*/
bool WikiGolfScene::UpdateTutorialOverlay(core::GameContext &ctx,
                                          const game::components::GolfGameState &state,
                                          TutorialFrameState &tutorial) {
  if (!m_isTutorial || !m_tutorialOverlay) return false;
  PROFILE_SCOPE("WikiGolf.TutorialOverlay");
  const auto tutorialResult = m_tutorialOverlay->Update(
      ctx.input, ctx.frame.dt, ctx.audio, game::controllers::TutorialWorld(ctx.world),
      m_cameraController.get(), m_clubController.get(), m_shotController.get(),
      m_minimapController.get());
  if (tutorialResult.closeMapView && m_minimapController) {
    m_minimapController->ToggleMapView(
        game::controllers::MinimapController::Parts(ctx.world),
        ctx.world.GetGlobal<game::components::GolfGameState>(), m_skyboxEntity);
  }
  if (m_tutorialOverlay->IsDone()) {
    UpdateTutorialConnectionCheck(ctx);
    return true;
  }

  ApplyTutorialStepGuidance(ctx, state);

  tutorial.inputLocked = m_tutorialOverlay->IsInputLocked();
  tutorial.policy = m_tutorialOverlay->GetInputPolicy();
  tutorial.minimapVisible =
      m_tutorialOverlay->GetPresentationPolicy().minimap;
  if (m_minimapController && tutorial.minimapVisible) {
    m_minimapController->SetVisible(
        game::controllers::MinimapController::Parts(ctx.world), true);
  }
  return false;
}

/**
 * @brief ミニマップとマップビューを更新し、マップビューの状態をviewへ書き出します。
*/
void WikiGolfScene::UpdateMapView(core::GameContext &ctx, float dt,
                                  const TutorialFrameState &tutorial,
                                  MapViewFrame &view) {
  view.wasMapView = m_minimapController && m_minimapController->IsMapView();
  if (m_pageLoader) {
      view.fieldW = m_pageLoader->GetFieldWidth();
      view.fieldD = m_pageLoader->GetFieldDepth();
  }
  if (m_minimapController &&
      (!m_isTutorial || tutorial.policy.map || tutorial.minimapVisible)) {
      PROFILE_SCOPE("WikiGolf.Minimap");
      const game::controllers::MinimapController::Parts minimapParts(ctx.world);
      if (!m_isTutorial || tutorial.policy.map) {
          game::controllers::MinimapController::MapViewResult mapResult;
          if (m_isTutorial && m_tutorialOverlay) {
              mapResult = m_minimapController->ProcessInput(
                  ctx.input, ctx.frame.dt, ctx.frame.time, minimapParts,
                  ctx.world.GetGlobal<game::components::GolfGameState>(),
                  view.mouseX, view.mouseY, view.fieldW, view.fieldD, m_skyboxEntity,
                  m_tutorialOverlay->GetMapInputPermissions());
          } else {
              mapResult = m_minimapController->ProcessInput(
                  ctx.input, ctx.frame.dt, ctx.frame.time, minimapParts,
                  ctx.world.GetGlobal<game::components::GolfGameState>(),
                  view.mouseX, view.mouseY, view.fieldW, view.fieldD, m_skyboxEntity);
          }
          if (mapResult.freeCursor) {
              ctx.input.SetMouseCursorVisible(true);
              ctx.input.SetMouseCursorLocked(false);
          }
      }
      // ミニマップへ重ねる道すじ（1つ前のフレームで表示したもの）
      const game::guide::ShotGuidePath *guidePath =
          m_shotGuide ? m_shotGuide->GetVisiblePath() : nullptr;
      const game::guide::ShotGuideZone *guideZone =
          m_shotGuide ? m_shotGuide->GetVisibleZone() : nullptr;
      const bool mapViewNow = m_minimapController->IsMapView();
      if (mapViewNow) {
          // 全体マップビューは実カメラの透視投影でマーカーを再計算するため、
          // カメラ位置を確定させてから(=UpdateMapCameraを先に)投影しないと、
          // カメラのLERP移動中(パン/ズーム操作中)に1フレーム分古い位置で
          // 投影してしまい、動かすほどズレが目立つ。間引きも行わず毎フレーム
          // 追従させる。
          m_minimapController->UpdateMapCamera(
              ctx.frame.dt, ecs::EntitiesWith<game::components::Transform>(ctx.world),
              view.fieldW, view.fieldD);
          m_minimapController->UpdateMinimap(
              ctx.input, ctx.graphics, ctx.frame.dt, ctx.frame.time, minimapParts,
              view.fieldW, view.fieldD, guidePath, guideZone);
      } else {
          constexpr float kMinimapInterval = 1.0f / 30.0f;
          m_minimapUpdateTimer += dt;
          if (m_minimapUpdateTimer >= kMinimapInterval) {
              m_minimapController->UpdateMinimap(
                  ctx.input, ctx.graphics, ctx.frame.dt, ctx.frame.time, minimapParts,
                  view.fieldW, view.fieldD, guidePath, guideZone);
              m_minimapUpdateTimer = 0.0f;
          }
      }
      view.isMapView = m_minimapController->IsMapView();
      view.pointerOverHudControls =
          m_minimapController->IsPointerOverFlagFilters(view.mouseX, view.mouseY);
  }
  // チュートリアルの目次の上で押したボタンは、ピン置き・視点・ショットへ渡さない。
  if (m_isTutorial && m_tutorialOverlay &&
      m_tutorialOverlay->IsPointerOnGuide()) {
      view.pointerOverHudControls = true;
  }
}

/**
 * @brief Escでのポーズと、Backspaceでの前ページへの戻りを処理します。
 * @return シーン遷移などでこのフレームの更新を終える場合はtrue
*/
bool WikiGolfScene::HandlePauseAndBackKeys(core::GameContext &ctx,
                                           const TutorialFrameState &tutorial,
                                           const MapViewFrame &view) {
  const bool escapeHandledByMapView =
      view.wasMapView && ctx.input.GetKeyDown(VK_ESCAPE);
  // チュートリアル中も、終わって接続を確かめている間を除けば Esc でポーズを
  // 開ける（ポーズの「タイトルへ戻る」で、途中でやめられるようにする）。
  const bool pauseAllowed =
      m_isTutorial ? (m_tutorialOverlay && !m_tutorialOverlay->IsDone())
                   : !tutorial.inputLocked;
  if (pauseAllowed && !escapeHandledByMapView &&
      ctx.input.GetKeyDown(VK_ESCAPE)) {
    OpenPauseScene(ctx);
    return true;
  }

  if (!m_isTutorial && !tutorial.inputLocked && !view.isMapView && ctx.input.GetKeyDown(VK_BACK) &&
      ReturnToPreviousPage(ctx)) {
    return true;
  }
  return false;
}

/**
 * @brief エイムピンの設置と、設置後のカメラ・クラブの追従を更新します。
*/
void WikiGolfScene::UpdateAimPinInput(core::GameContext &ctx,
                                      const game::components::GolfGameState &state,
                                      const game::components::ShotState &shot,
                                      const TutorialFrameState &tutorial,
                                      MapViewFrame &view) {
  // エイムピン設置（マップ中クリック／三人称視点中クリック）
  // 全体マップビューも実カメラ(傾いた透視投影)による俯瞰のため、レイキャストは
  // 両モード共通で扱える。設置されたら、ピンとの高低差を織り込んだ実効飛距離
  // (RefreshAimPinSolution)に最も近いクラブへ自動的に切り替える。
  if (m_aimPinController && m_clubController &&
      (!m_isTutorial || tutorial.policy.aimPin) &&
      !view.pointerOverHudControls &&
      shot.phase == game::components::ShotState::Phase::Idle) {
      PROFILE_SCOPE("WikiGolf.AimPin");
      game::controllers::AimPinController::UpdateParams pinParams;
      pinParams.mouseX = view.mouseX;
      pinParams.mouseY = view.mouseY;
      pinParams.allowInput = state.canShoot;
      pinParams.ballEntity = m_ballEntity;
      pinParams.cameraEntity = m_cameraEntity;
      pinParams.terrainSystem = m_terrainSystem.get();
      if (!view.isMapView && m_minimapController) {
          pinParams.hasMappedWorldPosition =
              m_minimapController->TryGetHudMapWorldPosition(
                  ecs::EntitiesWith<const game::components::UIImage>(ctx.world),
                  view.mouseX, view.mouseY, view.fieldW, view.fieldD,
                  pinParams.mappedWorldPosition);
      }
      game::debug::DebugRaycastState *debugRaycast = nullptr;
#ifdef WIKIGOLF_DEBUG_TOOLS
      debugRaycast = ctx.world.GetGlobal<game::debug::DebugRaycastState>();
#endif
      const auto pinResult = m_aimPinController->Update(
          ctx.input, game::controllers::AimPinController::Parts(ctx.world),
          ctx.graphics, pinParams, debugRaycast);
      const bool pinPlaced =
          pinResult.pinRequested &&
          m_aimPinController->PlacePin(ctx.world, ctx.resource, m_ballEntity,
                                       pinResult.worldPosition) >= 0.0f;
      if (pinPlaced) {
          RefreshAimPinSolution(ctx, true);
          if (m_cameraController) {
              const auto *aimPin =
                  ctx.world.GetGlobal<game::components::AimPinState>();
              if (aimPin && aimPin->active) {
                  m_cameraController->BeginTargetFraming(
                      aimPin->worldPosition,
                      m_clubController->GetRecommendedCameraDistance(
                          scene_detail::kFieldScale),
                      game::controllers::CameraReadTransforms(ctx.world),
                      game::controllers::CameraLenses(ctx.world));
              }
          }

          // マップ上でピンを設置したら、狙いを確認できたのでマップビューを
          // 自動的に閉じてショット画面へ戻す。チュートリアルのマップ説明中
          // (ピン設置後もヘルプ表示等の案内を続ける)は対象外とする。
          if (!m_isTutorial && view.isMapView && m_minimapController) {
              m_minimapController->ToggleMapView(
        game::controllers::MinimapController::Parts(ctx.world),
        ctx.world.GetGlobal<game::components::GolfGameState>(), m_skyboxEntity);
              view.isMapView = m_minimapController->IsMapView();
              m_minimapController->SetLandingPreview(
                  ecs::EntitiesWith<game::components::UIText>(ctx.world),
                  {0, 0, 0}, 0.0f, false);
          }
      }
  }
}

/**
 * @brief クラブの切り替え入力を処理します。
*/
void WikiGolfScene::UpdateClubInput(core::GameContext &ctx,
                                    const game::components::GolfGameState &state,
                                    const game::components::ShotState &shot,
                                    const TutorialFrameState &tutorial) {
  // クラブ更新 (Q/Eはマップビュー中も操作できる。マップの他の操作キーとは
  // 重複しないため、ここでは isMapView による制限をかけない)
  if (m_clubController && (!m_isTutorial || tutorial.policy.club) &&
      shot.phase == game::components::ShotState::Phase::Idle) {
      PROFILE_SCOPE("WikiGolf.ClubInput");
      game::controllers::ClubController::InputParams cParams;
      cParams.allowInput = state.canShoot;
      auto cResult = m_clubController->UpdateInput(
          ctx.input, cParams,
          ctx.world.GetGlobal<game::components::GolfGameState>());
      if (cResult.clubChanged) {
          // クラブが変われば同じピンでも必要なパワーが変わるため、
          // バーのピン位置表示を新しいクラブで解き直す。
          RefreshAimPinSolution(ctx, false);
          if (m_cameraController) {
              std::optional<DirectX::XMFLOAT3> framingTarget;
              const auto *aimPin =
                  ctx.world.GetGlobal<game::components::AimPinState>();
              if (aimPin && aimPin->active) {
                  framingTarget = aimPin->worldPosition;
              } else {
                  framingTarget = CalculateFullSwingLandingTarget(ctx);
              }
              if (framingTarget) {
                  m_cameraController->BeginTargetFraming(
                      *framingTarget,
                      m_clubController->GetRecommendedCameraDistance(
                          scene_detail::kFieldScale),
                      game::controllers::CameraReadTransforms(ctx.world),
                      game::controllers::CameraLenses(ctx.world));
              }
          }
      }
  }
}

/**
 * @brief カメラの操作入力を処理します。
*/
void WikiGolfScene::UpdateCameraInput(core::GameContext &ctx,
                                      const TutorialFrameState &tutorial,
                                      const MapViewFrame &view) {
  if (m_cameraController && (!m_isTutorial || tutorial.policy.camera) &&
      !view.isMapView && !view.pointerOverHudControls) {
      PROFILE_SCOPE("WikiGolf.Camera");
      m_cameraController->ProcessInput(
          ctx.input, view.mouseX, view.mouseY,
          ctx.world.GetGlobal<game::components::ShotState>(),
          game::controllers::CameraReadTransforms(ctx.world));
  }
}

/**
 * @brief ショットの入力を処理し、打ったときの状態とスイング判定の表示を準備します。
*/
void WikiGolfScene::UpdateShotInput(core::GameContext &ctx,
                                    game::components::GolfGameState &state,
                                    game::components::ShotState &shot,
                                    const TutorialFrameState &tutorial,
                                    const MapViewFrame &view) {
  if (m_shotController && (!m_isTutorial || tutorial.policy.shot) &&
      !view.isMapView && !view.pointerOverHudControls) {
      PROFILE_SCOPE("WikiGolf.Shot");
      // 球の位置が取れないときは、前回の打った位置をそのまま渡して更新を省く
      DirectX::XMFLOAT3 ballPosition = state.lastShotPosition;
      if (const auto *ballTransform =
              ctx.world.Get<game::components::Transform>(state.ballEntity)) {
          ballPosition = ballTransform->position;
      }
      const auto event = m_shotController->ProcessShot(ctx.frame.dt, state.canShoot, ctx.input,
                                                       state, shot, ballPosition);
      game::controllers::ApplyShotInputFeedback(ctx.audio, ctx.achievementEvents, m_hud.get(),
                                                    event, shot);
      if (event.shotFired) {
          state.canShoot = false;
          m_cupApproachEffectTriggered = false;
          m_cupApproachZoomTimer = 0.0f;
          if (m_gameJuice) m_gameJuice->ResetFov();
          if (m_aimPinController) m_aimPinController->ClearPin(ctx.world);
          // スイング(Hit)開始。ボールはクラブが最下点に達した時点で発射する
          m_pendingShotDirection = {0, 0, 1};
          if (m_cameraController) {
              m_pendingShotDirection = m_cameraController->GetShotDirection();
          }
          m_pendingLaunchTimer =
              m_clubController ? m_clubController->GetImpactDelay() : 0.0f;
          if (m_cameraController) {
              if (m_clubController) {
                  m_cameraController->SetGolferAnchor(
                      m_clubController->GetGolferPosition(),
                      m_clubController->GetGolferHeight());
              }
              ecs::RunSystem(ctx.world, game::controllers::StartShotCamera,
                             *m_cameraController);
          }

          // 打球判定の演出表示（着地地形の演出とは別エンティティ・別カーブ）
          auto feedback = game::utils::BuildJudgeFeedback(shot.judgement);
          if (feedback.HasVisual() && m_judgeImageEntity != UINT32_MAX) {
              auto* ui = ctx.world.Get<game::components::UIImage>(m_judgeImageEntity);
              if (ui) {
                  ui->texturePath = feedback.texturePath;
                  ui->visible = true;
                  ui->alpha = 0.0f;
                  ui->width = 0.0f;
                  ui->height = 0.0f;
                  ui->rotation = 0.0f;
                  ui->x = core::kVirtualScreenWidth * 0.5f;
                  ui->y = game::ui::kJudgeImageCenterY;
                  m_judgeDisplayTimer = feedback.displaySeconds;
                  m_judgeDisplayTotal  = feedback.displaySeconds;
                  m_judgeDisplayTargetW = feedback.width;
                  m_judgeDisplayTargetH = feedback.height;
                  m_judgeDisplayJudgement = shot.judgement;
              }
          }
      }
  }
}

/**
 * @brief クラブが最下点に達したタイミングでボールを発射します。
*/
void WikiGolfScene::LaunchPendingShot(core::GameContext &ctx,
                                      game::components::GolfGameState &state,
                                      game::components::ShotState &shot,
                                      float dt) {
  if (m_pendingLaunchTimer >= 0.0f) {
      m_pendingLaunchTimer -= dt;
      if (m_pendingLaunchTimer <= 0.0f) {
          m_pendingLaunchTimer = -1.0f;
          if (m_shotController && m_clubController && shot.swingCommitted) {
              // スタートティーピンによる固定は、実際にボールへ初速が加わる
              // この瞬間まで維持する。
              if (m_pageLoader) m_pageLoader->ClearStartPin(ctx, m_ballEntity);
              const auto struck = game::controllers::ShotController::ExecuteShot(
                  state, shot,
                  ctx.world.Get<game::components::RigidBody>(m_ballEntity),
                  ctx.world.Get<game::components::Transform>(m_ballEntity),
                  m_pendingShotDirection, m_clubController->GetCurrentClub());
              game::controllers::ApplyStruckBallFeedback(
                  ctx.audio, game::systems::GetOrCreateGrassImpulseEvents(ctx.world),
                  &m_timeOfDay, ctx.frame.time, struck);
          }
      }
  }
}

/**
 * @brief クラブのアニメーションを更新します。
*/
void WikiGolfScene::UpdateClubAnimation(core::GameContext &ctx, float dt) {
  if (m_clubController) {
      PROFILE_SCOPE("WikiGolf.ClubAnimation");
      DirectX::XMFLOAT3 shotDir{0, 0, 1};
      if (m_cameraController) {
          shotDir = m_cameraController->GetShotDirection();
      }
      ecs::RunSystem(ctx.world, game::controllers::AnimateGolfer,
                     *m_clubController, dt, ctx.graphics, ctx.resource,
                     m_ballEntity, shotDir);
  }
}

/**
 * @brief 物理を1フレーム進めます（着地後の倍速とカップ接近のスローを反映します）。
*/
void WikiGolfScene::StepPhysics(core::GameContext &ctx,
                                const game::components::GolfGameState &state,
                                const game::components::ShotState &shot,
                                float dt) {
  // ショット実行中、ボール着地後に規定秒数が経過すると待機時間短縮のため
  // 物理シミュレーションを倍速で進める（詳細: BallFastForwardTimer）。
  UpdateCupApproachEffects(ctx, state, shot, dt);
  const float fastForwardMultiplier = m_fastForwardTimer.Update(dt, shot, state);
  float simulationTimeScale = 1.0f;
  if (m_gameJuice) {
    simulationTimeScale = m_gameJuice->ConsumeTimeScale(dt);
  }
  float physicsTimeMultiplier = fastForwardMultiplier;
  if (simulationTimeScale < 1.0f) {
    physicsTimeMultiplier = simulationTimeScale;
  }
  if (ecs::RunSystem(ctx.world, game::systems::MoveBalls,
                     dt * physicsTimeMultiplier)) {
    if (ctx.audio) {
      ecs::RunSystem(ctx.world, game::systems::PlayBallSounds, *ctx.audio);
    }
    if (m_gameJuice) {
      ecs::RunSystem(ctx.world, game::systems::ShowBallEffects, *m_gameJuice);
    }
    if (ctx.achievementEvents) {
      ecs::RunSystem(ctx.world, game::systems::ReportBallAchievements,
                     *ctx.achievementEvents);
    }
  }
  m_fastForwardIndicator.Update(
      dt, m_fastForwardTimer.GetCurrentTier(),
      game::controllers::BallFastForwardIndicator::Images(ctx.world));
}

/**
 * @brief 物理後のボール位置を使い、追従カメラを更新します。
*/
void WikiGolfScene::UpdateFollowCamera(core::GameContext &ctx,
                                       const TutorialFrameState &tutorial,
                                       const MapViewFrame &view) {
  if (m_cameraController &&
      (!m_isTutorial || tutorial.policy.camera || tutorial.policy.shot) &&
      !view.isMapView) {
      PROFILE_SCOPE("WikiGolf.CameraFollow");
      ecs::RunSystem(ctx.world, game::controllers::UpdateCamera,
                     *m_cameraController, ctx.frame.dt);
  }
}

/**
 * @brief 止まった地点の地形を判定し、OBなら罰打とボールの戻しを行います。
*/
WikiGolfScene::BallStopTerrainResult WikiGolfScene::JudgeBallStopTerrain(
    core::GameContext &ctx, game::components::GolfGameState &state) {
  std::string terrainTex = "";
  bool treatAsOB = false;

  if (state.isOB) {
      terrainTex = SelectExistingTexture("ui_terrain_ob.png", "ui_judge_miss.png");
      LOG_INFO("WikiGolf", "OB! Returning to last shot position");
      state.shotCount++;
      state.totalShotCount++;
      auto *ballT = ctx.world.Get<game::components::Transform>(m_ballEntity);
      if (ballT) {
          ballT->position = state.lastShotPosition;
      }
      state.isOB = false;

      if (ctx.audio) {
          ctx.audio->PlaySE("se_OB.wav", game::sound_volume::kOutOfBounds);
      }
  } else {
      switch (state.currentMaterial) {
      case game::components::TerrainMaterial::Fairway:
          terrainTex = SelectExistingTexture("ui_terrain_fairway.png", "ui_judge_nice.png");
          break;
      case game::components::TerrainMaterial::Rough:
          terrainTex = SelectExistingTexture("ui_terrain_rough.png", "ui_judge_miss.png");
          break;
      case game::components::TerrainMaterial::Bunker:
          terrainTex = SelectExistingTexture("ui_terrain_bunker.png", "ui_judge_miss.png");
          break;
      case game::components::TerrainMaterial::Green:
          terrainTex = SelectExistingTexture("ui_terrain_green.png", "ui_judge_perfect.png");
          break;
      case game::components::TerrainMaterial::Ice:
          terrainTex = SelectExistingTexture("ui_terrain_fairway.png", "ui_judge_nice.png");
          break;
      case game::components::TerrainMaterial::Stone:
          terrainTex = SelectExistingTexture("ui_terrain_rough.png", "ui_judge_miss.png");
          break;
      case game::components::TerrainMaterial::Water:
      case game::components::TerrainMaterial::Lava:
          terrainTex = SelectExistingTexture("ui_terrain_ob.png", "ui_judge_miss.png");
          treatAsOB = true;
          break;
      default:
          terrainTex = SelectExistingTexture("ui_terrain_rough.png", "ui_judge_miss.png");
          break;
      }

      if (treatAsOB) {
          LOG_INFO("WikiGolf", "Out-of-bounds terrain. Material: {}", (int)state.currentMaterial);
          state.shotCount++;
          state.totalShotCount++;
          auto *ballT = ctx.world.Get<game::components::Transform>(m_ballEntity);
          if (ballT) {
              ballT->position = state.lastShotPosition;
          }
          if (ctx.audio) {
              ctx.audio->PlaySE("se_OB.wav", game::sound_volume::kOutOfBounds);
          }
      }
  }

  return {std::move(terrainTex), treatAsOB};
}

/**
 * @brief 着地地形の結果画像を表示し、着地した地形の効果音を鳴らします。
*/
void WikiGolfScene::ShowTerrainResult(core::GameContext &ctx,
                                      const game::components::GolfGameState &state,
                                      const BallStopTerrainResult &result,
                                      bool wasOB) {
  const std::string &terrainTex = result.terrainTex;
  const bool treatAsOB = result.treatAsOB;

  if (!terrainTex.empty() && m_terrainImageEntity != UINT32_MAX) {
      auto *ui = ctx.world.Get<game::components::UIImage>(m_terrainImageEntity);
      if (ui) {
          ui->texturePath = terrainTex;
          ui->visible = true;
          ui->alpha = 0.0f; // Updateでフェードイン
          ui->width = 0.0f;
          ui->height = 0.0f;
          ui->rotation = 0.0f;
          ui->x = core::kVirtualScreenWidth * 0.5f;
          ui->y = core::kVirtualScreenHeight * 0.5f;
          m_terrainDisplayTimer = 2.0f;
          m_terrainDisplayTotal  = 2.0f;
          m_terrainDisplayTargetW = 512.0f;
          m_terrainDisplayTargetH = 256.0f;
          if (wasOB || treatAsOB) {
              m_terrainDisplayTier = TerrainResultTier::Rough;
          } else {
              using Material = game::components::TerrainMaterial;
              switch (state.currentMaterial) {
              case Material::Green:                    m_terrainDisplayTier = TerrainResultTier::Perfect; break;
              case Material::Fairway:
              case Material::Ice:                      m_terrainDisplayTier = TerrainResultTier::Good;    break;
              default:                                 m_terrainDisplayTier = TerrainResultTier::Rough;   break;
              }
          }

          if (ctx.audio && !wasOB && !treatAsOB) {
              std::string seName = "";
              switch (state.currentMaterial) {
              case game::components::TerrainMaterial::Fairway:
                  seName = "se_Fairway.mp3";
                  break;
              case game::components::TerrainMaterial::Rough:
                  seName = "se_Rough.mp3";
                  break;
              case game::components::TerrainMaterial::Bunker:
                  seName = "se_Bunker.mp3";
                  break;
              case game::components::TerrainMaterial::Green:
                  seName = "se_Green.mp3";
                  break;
              default: break;
              }

              if (!seName.empty()) {
                  ctx.audio->PlaySE(seName, game::sound_volume::kTerrainLanding);
              }
          }
      }
  }
}

/**
 * @brief ボールが静止したかを確かめ、静止したら地形・OBの判定と結果表示へ進めます。
*/
void WikiGolfScene::ResolveBallStop(core::GameContext &ctx,
                                    game::components::GolfGameState &state,
                                    game::components::ShotState &shot,
                                    float dt) {
  if (shot.phase != game::components::ShotState::Phase::Executing) return;

  auto *rb = ctx.world.Get<game::components::RigidBody>(m_ballEntity);
  if (!rb) return;
  float speed = std::sqrt(rb->velocity.x * rb->velocity.x +
                          rb->velocity.y * rb->velocity.y +
                          rb->velocity.z * rb->velocity.z);
  if (!game::utils::UpdateBallStopConfirmation(
          speed, state.isBallGrounded, dt, shot.stopCandidateTime)) {
    return;
  }
  game::utils::FreezeBall(*rb);

  // state.isOB はこの後リセットされるため先に控える
  const bool wasOB = state.isOB;

  const BallStopTerrainResult result = JudgeBallStopTerrain(ctx, state);
  ShowTerrainResult(ctx, state, result, wasOB);

  shot.phase = game::components::ShotState::Phase::ShowResult;
  shot.resultDisplayTime = 1.0f;
  state.canShoot = true;
}

/**
 * @brief 結果表示の終了とカメラ復帰を進めます。
*/
void WikiGolfScene::UpdateShotResultPhases(core::GameContext &ctx,
                                           game::components::ShotState &shot,
                                           float dt) {
  // 判定結果表示終了とカメラ復帰
  if (shot.phase == game::components::ShotState::Phase::ShowResult) {
      shot.resultDisplayTime -= dt;
      if (shot.resultDisplayTime <= 0.0f) {
          shot.phase = game::components::ShotState::Phase::RestoringCamera;
          shot.resultDisplayTime = 0.2f; // カメラ復帰までの間
      }
  } else if (shot.phase == game::components::ShotState::Phase::RestoringCamera) {
      shot.resultDisplayTime -= dt;
  }

  // カメラ復帰（暗転なし、少し間を置いてから）
  if (shot.phase == game::components::ShotState::Phase::RestoringCamera &&
      shot.resultDisplayTime <= 0.0f) {
      if (m_cameraController) {
          ecs::RunSystem(ctx.world, game::controllers::RestoreCameraAfterFade,
                         *m_cameraController);
      }
      shot.Reset();
      if (m_hud) m_hud->ResetShotUI();
  }
}

/**
 * @brief シーンの毎フレーム更新処理を行います。
 * @details 遷移・チュートリアル → ミニマップ → ポーズ判定 → 入力 → ショット → 物理 →
 *          ボール静止の判定 → 演出、の順に進めます。途中でシーン遷移などが起きる段は
 *          bool を返し、true ならこのフレームの更新を終えます。
*/
void WikiGolfScene::OnUpdate(core::GameContext &ctx) {
  PROFILE_SCOPE("WikiGolf.Update");
  const float dt = ctx.frame.dt;
  m_screenFade.Update(dt);

  auto *state = ctx.world.GetGlobal<game::components::GolfGameState>();
  auto *shot = ctx.world.GetGlobal<game::components::ShotState>();
  if (!state || !shot) return;

  UpdateDailyChallengeTimer(*state, ctx.frame.unclampedDt);
  UpdatePageLoaderAsync(ctx);

  if (UpdateTransitionPhase(ctx, dt)) return;

  // カップイン後の喜び演出中は操作・物理を止め、演出だけを進める
  if (m_phase == ScenePhase::Celebrating) {
    PROFILE_SCOPE("WikiGolf.CupInCelebration");
    UpdateCupInCelebration(ctx);
    return;
  }

  MapViewFrame view;
  const auto mousePos = ctx.input.GetMousePosition();
  view.mouseX = mousePos.x;
  view.mouseY = mousePos.y;

  TutorialFrameState tutorial;
  if (UpdateTutorialOverlay(ctx, *state, tutorial)) return;

  UpdateMapView(ctx, dt, tutorial, view);

  if (HandlePauseAndBackKeys(ctx, tutorial, view)) return;

  if (m_prevTutorialInputLocked && !tutorial.inputLocked && m_cameraController) {
    m_cameraController->ResetForTransition(scene_detail::kFieldScale);
  }
  m_prevTutorialInputLocked = tutorial.inputLocked;

  // 入力（エイムピン → クラブ → カメラ → ショット）
  UpdateAimPinInput(ctx, *state, *shot, tutorial, view);
  UpdateClubInput(ctx, *state, *shot, tutorial);
  UpdateCameraInput(ctx, tutorial, view);
  UpdateShotInput(ctx, *state, *shot, tutorial, view);

  // クラブの振りとボールの発射
  LaunchPendingShot(ctx, *state, *shot, dt);
  UpdateClubAnimation(ctx, dt);

  // 物理と、物理後の追従カメラ
  StepPhysics(ctx, *state, *shot, dt);
  UpdateFollowCamera(ctx, tutorial, view);

  // カップイン判定を地形判定の前に行う（遷移時は以降の処理をスキップ）
  if (CheckCupIn(ctx)) {
    // このフレームは演出の Update まで進まないので、着地とカップインの粒子をここで出す
    if (m_gameJuice) {
      ecs::RunSystem(ctx.world, game::systems::SpawnPendingEffects,
                     *m_gameJuice);
    }
    return;
  }

  // ボール静止・OB・地形判定と、結果表示の進行
  ResolveBallStop(ctx, *state, *shot, dt);
  UpdateShotResultPhases(ctx, *shot, dt);

  UpdateTrajectoryAndGuide(ctx, *state, *shot, dt, tutorial.inputLocked, view.isMapView);

  UpdateHudAndEffects(ctx, *state, *shot, dt);

  UpdateResultVisuals(ctx, dt);
}


} // namespace game::scenes
