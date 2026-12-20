/**
 * @file WikiGolfScene.cpp
 * @brief WikiGolfScene の実装
*/

#include "WikiGolfScene.h"
#include "WikiGolfSceneSupport.h"
#include "../../core/Profiler.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../core/SceneManager.h"
#include "../../core/StringUtils.h"
#include "../../ecs/RunSystem.h"
#include "../../ecs/World.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../graphics/TextRenderer.h"
#include "../../graphics/WikiTextureGenerator.h"
#include "../components/Camera.h"
#include "../components/EnvironmentPresets.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/UIButton.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "../systems/AchievementEvent.h"
#include "../systems/AchievementEventBus.h"
#include "../systems/AchievementManager.h"
#include "../systems/GrassFieldRenderer.h"
#include "../systems/PhysicsFriction.h"
#include "../systems/PhysicsSystem.h"
#include "../systems/SkyboxRenderSystem.h"
#include "../systems/WikiClient.h"
#include "../utils/CameraProjection.h"
#include "../utils/JudgeFeedback.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "../utils/TrajectorySimulation.h"
#include "../utils/PageHistoryUtils.h"
#include "../utils/UIConstants.h"
#include "../utils/ProceduralFlag.h"
#include "PauseScene.h"
#include "CupInUtils.h"
#include "ResultScene.h"
#include <thread>
#include <limits>
#include "TitleScene.h"
#include "LoadingScene.h"
#include "../utils/SoundCues.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>

#undef min
#undef max

namespace game::scenes {

using namespace DirectX;
using namespace game::components;

WikiGolfScene::WikiGolfScene(bool isTutorial) : m_isTutorial(isTutorial) {}
WikiGolfScene::~WikiGolfScene() = default;

/**
 * @brief シーンの描画処理を行います。
*/
void WikiGolfScene::Render(core::GameContext &ctx) {
  PROFILE_SCOPE("WikiGolf.SceneOverlay");
  m_screenFade.Render(ctx.resource, ctx.graphics);
}

void WikiGolfScene::RenderOffscreen(core::GameContext &ctx) {
  if (m_minimapController) {
    m_minimapController->RenderPendingMinimap(
        ctx.graphics, ctx.resource,
        ecs::EntitiesWith<const game::components::Transform,
                          const game::components::MeshRenderer>(ctx.world));
  }
}

/**
 * @brief カップイン判定を行います。
 * @return 遷移が発生した場合はtrue
*/
bool WikiGolfScene::CheckCupIn(core::GameContext &ctx) {
  // チュートリアル中のカップイン音連続再生防止
  // gameCleared セット後はオーバーレイが Done になるまでこの関数をスキップする。
  if (m_isTutorial && m_tutorialCupInFired) return false;

  auto *rb = ctx.world.Get<RigidBody>(m_ballEntity);
  auto *t = ctx.world.Get<Transform>(m_ballEntity);
  if (!rb || !t)
    return false;

  float ballRadius = game::physics::kBallRadius;
  if (const auto *collider = ctx.world.Get<Collider>(m_ballEntity)) {
    ballRadius = collider->radius;
  }

  // カップ判定
  auto *state = ctx.world.GetGlobal<GolfGameState>();
  if (!state)
    return false;

  for (auto holeEntity : state->holes) {
    auto *holeT = ctx.world.Get<Transform>(holeEntity);
    auto *hole = ctx.world.Get<GolfHole>(holeEntity);
    if (!holeT || !hole)
      continue;

    bool readyForCupIn = cupin::IsBallReadyForCupIn(
        t->position, holeT->position, hole->radius, ballRadius);

    if (readyForCupIn) {
      if (m_isTutorial && m_tutorialOverlay &&
          !m_tutorialOverlay->CanAcceptCupIn(hole->linkTarget,
                                             hole->isTarget)) {
        LOG_INFO("WikiGolf", "[Tutorial] Locked cup ignored: {}",
                 hole->linkTarget);
        float terrainHeight = 0.0f;
        if (m_terrainSystem) {
          terrainHeight = m_terrainSystem->GetHeight(0.0f, -32.0f);
        }
        t->position = {
            0.0f,
            game::physics::ToVisualSurfaceHeight(terrainHeight) +
                game::physics::kBallRadius,
            -32.0f};
        rb->velocity = {0.0f, 0.0f, 0.0f};
        rb->angularVelocity = {0.0f, 0.0f, 0.0f};
        state->isBallGrounded = true;
        state->canShoot = true;
        if (auto* shot = ctx.world.GetGlobal<ShotState>()) shot->Reset();
        if (m_hud) m_hud->ResetShotUI();
        if (m_aimPinController) m_aimPinController->ClearPin(ctx.world);
        if (m_cameraController) {
          m_cameraController->ResetForTransition(scene_detail::kFieldScale);
        }
        // 黙って戻すと理由が分からないので、案内に出す。
        m_tutorialOverlay->NotifyWrongCupIn(
            ctx.audio, ctx.world.GetGlobal<game::components::GolfGameState>(),
            core::ToWString(hole->linkTarget));
        return true;
      }

      // カップイン！
      LOG_INFO("WikiGolf", "Cup In! Target: {}", hole->linkTarget);

      // カップの底に落ちたボールをその場で固定し、演出中に動かないようにする。
      rb->velocity = {0.0f, 0.0f, 0.0f};
      rb->angularVelocity = {0.0f, 0.0f, 0.0f};
      rb->acceleration = {0.0f, 0.0f, 0.0f};
      rb->isStatic = true;
      m_fastForwardTimer.Reset();
      m_fastForwardIndicator.Reset(
          game::controllers::BallFastForwardIndicator::Images(ctx.world));

      // 遷移前に地形判定UI/スイング判定UIを非表示にする（次のコースに持ち越さない）
      if (m_terrainImageEntity != UINT32_MAX) {
          auto* ui = ctx.world.Get<game::components::UIImage>(m_terrainImageEntity);
          if (ui) ui->visible = false;
      }
      m_terrainDisplayTimer = 0.0f;
      if (m_judgeImageEntity != UINT32_MAX) {
          auto* ui = ctx.world.Get<game::components::UIImage>(m_judgeImageEntity);
          if (ui) ui->visible = false;
      }
      m_judgeDisplayTimer = 0.0f;

      // カップイン時間進行 (1時間)
      m_timeOfDay.OnCupIn(1.0f);

      game::components::GrassImpulse cupInImpulse;
      cupInImpulse.kind = game::components::GrassImpulseKind::CupIn;
      cupInImpulse.position = holeT->position;
      cupInImpulse.strength = 1.0f;
      game::systems::AddGrassImpulse(game::systems::GetOrCreateGrassImpulseEvents(ctx.world), ctx.frame.time, cupInImpulse);

      // ホールインワン演出の実行
      if (m_gameJuice) {
        // 巨大カメラシェイク
        m_gameJuice->TriggerCameraShake(0.8f, 0.5f);

        // 複数回のパーティクル爆発（タイミングをずらして）
        XMFLOAT3 effectPos = holeT->position;
        effectPos.y += 0.5f; // ホールの上から発火

        m_gameJuice->TriggerSlowMotion(0.8f, 0.25f);

        // 1回目：中央大爆発
        m_gameJuice->TriggerImpactEffect(effectPos, 1.0f);

        // 2回目以降は高さを変えて（連続爆発風）
        effectPos.y += 1.0f;
        m_gameJuice->TriggerImpactEffect(effectPos, 0.8f);

        effectPos.y += 1.0f;
        m_gameJuice->TriggerImpactEffect(effectPos, 0.6f);

        // FOV変化（ズームイン→アウト）
        m_gameJuice->SetTargetFov(40.0f); // 一瞬ズームイン
        m_gameJuice->TriggerConfetti(effectPos, 1.0f);
      }

      // 音楽と効果音
      if (ctx.audio) {
        ctx.audio->PlaySE("se_cupin.mp3", game::sound_volume::kCupIn);

        // お祝いジングルはカップイン1回につき1曲だけ流す（重ねると二重に聞こえる）。
        // ゴール記事に入ったときは打数に関係なくゴール用の曲にする。
        const char *jinglePath = "Assets/sounds/se_goal.mp3";
        if (hole->isTarget) {
          jinglePath = "Assets/sounds/se_holeInOne.mp3";
          if (state->shotCount != 1) {
            ctx.audio->PlaySE("se_shot_hard.mp3", game::sound_volume::kTargetReached); // ターゲット到達音
          }
        }
        // チュートリアルのリンク穴は演出なしですぐ遷移するので流さない
        if (hole->isTarget || !m_isTutorial) {
          ctx.audio->PlayJingleWithBgmDuck("GoalJingle", jinglePath);
        }
      }

      // ターゲット到達時は超派手に追加演出
      if (hole->isTarget && m_gameJuice) {
        // 追加のカメラシェイク
        m_gameJuice->TriggerCameraShake(1.0f, 1.0f);

        // 四方向にパーティクル発射
        XMFLOAT3 pos = holeT->position;
        pos.y += 0.5f;
        for (int i = 0; i < 4; ++i) {
          XMFLOAT3 offset = {std::cos((float)i * XM_PIDIV2) * 2.0f, 0.0f,
                             std::sin((float)i * XM_PIDIV2) * 2.0f};
          XMFLOAT3 effectPosExtra = {pos.x + offset.x, pos.y + 1.5f,
                                     pos.z + offset.z};
          m_gameJuice->TriggerImpactEffect(effectPosExtra, 1.0f);
        }
        m_gameJuice->TriggerConfetti(pos, 1.2f);
      }

      // ターゲットホールに入った場合はリザルト画面へ遷移
      if (hole->isTarget) {
        LOG_INFO("WikiGolf", "GAME CLEAR! Reached target page!");

        // gameCleared をセット: TutorialStep::CupIn の完了判定が依存する
        state->gameCleared = true;

        // チュートリアル中はゴール検知をオーバーレイに委ねてリザルトへは進まない
        // フラグ設定により後続のカップイン判定をスキップ
        if (m_isTutorial) {
          m_tutorialCupInFired = true;
          if (ctx.achievementEvents) {
            game::systems::AchievementEvent tutorialCleared;
            tutorialCleared.type =
                game::systems::AchievementEventType::HoleCleared;
            tutorialCleared.isTutorial = true;
            ctx.achievementEvents->Publish(tutorialCleared);
          }
          return true;
        }

        const int clearTimeMs =
            static_cast<int>(state->elapsedTimeSeconds * 1000.0f + 0.5f);
        const int hopCount =
            std::max(0, static_cast<int>(state->pathHistory.size()) - 1);

        // ゴール記事はロードせず終了するため、ここで到達を記録する。
        if (state->pathHistory.empty() ||
            state->pathHistory.back() != state->targetPage) {
          state->pathHistory.push_back(state->targetPage);
        }
        game::utils::CompleteArticleRoute(state->visitedRoute, state->targetPage);

        // ResultSceneへ遷移
        ResultData data;
        data.targetPage = state->targetPage;
        data.shotCount = state->totalShotCount;
        data.clearTimeMs = clearTimeMs;
        data.isDailyChallenge = state->isDailyChallenge;
        data.dailyPracticeReason = state->dailyPracticeReason;
        data.isOniMode = state->isOniMode;
        data.par = state->roundPar;
        data.pathHistory = state->pathHistory;
        data.visitedRoute = state->visitedRoute;
        data.shortestRoute = std::make_shared<ResultRouteSearch>();
        const auto routeSearch = data.shortestRoute;
        const std::string source = data.pathHistory.front();
        const std::string target = data.targetPage;
        std::thread([routeSearch, source, target]() {
          game::systems::WikiShortestPath paths;
          if (paths.Initialize(game::systems::WikiShortestPath::kDefaultGraphPath,
                               false)) {
            routeSearch->result = paths.FindShortestPath(
                source, target, std::numeric_limits<int>::max(), false);
          }
          routeSearch->completed.store(true, std::memory_order_release);
        }).detach();
        data.isNewRecord = false;
        if (ctx.achievements) {
          const auto &progress = ctx.achievements->GetProgress();
          const bool betterStrokes = progress.bestStrokes <= 0 ||
                                     state->totalShotCount < progress.bestStrokes;
          const bool betterTime = state->isDailyChallenge &&
                                  (progress.bestClearTimeMs <= 0 ||
                                   clearTimeMs < progress.bestClearTimeMs);
          data.isNewRecord = betterStrokes || betterTime;
        }

        // ロボットの喜び演出が終わってからResultSceneへ遷移する
        m_pendingResultData = data;
        m_celebrationNext = CelebrationNext::Result;
        BeginCupInCelebration(ctx, holeT->position);

        if (ctx.achievementEvents) {
          game::systems::AchievementEvent holeCleared;
          holeCleared.type = game::systems::AchievementEventType::HoleCleared;
          holeCleared.isDailyChallenge = state->isDailyChallenge;
          holeCleared.isFreePlay = state->isFreePlay;
          holeCleared.isTutorial = false;
          holeCleared.shotCount = state->totalShotCount;
          holeCleared.par = state->roundPar;
          holeCleared.shortestHops = state->shortestHops;
          holeCleared.clearTimeMs = clearTimeMs;
          holeCleared.hopCount = hopCount;
          ctx.achievementEvents->Publish(holeCleared);
        }
        return true;
      }

      if (m_isTutorial) {
        m_tutorialOverlay->NotifyLinkCupIn(ctx.audio);
        ClearTutorialFlagSamples(ctx);
        if (m_pageLoader) {
          std::vector<game::WikiLink> links = {
              {"フェアウェイ", "フェアウェイ"},
              {"ラフ", "ラフ"},
              {"バンカー", "バンカー"},
              {"グリーン", "グリーン"},
              {"ウォーターハザード", "ウォーターハザード"},
              {"ゴール", "ゴール"},
          };
          m_pageLoader->SetPreloadedData(
              std::move(links),
              "「フェアウェイ」の記事へ移動しました！このようにカップインするたびに"
              "次の記事コースへと進んでいきます。"
              "正面奥に見える赤い「ゴール」の旗を目指してショットしましょう。",
              true);
        }
        // 粒子は今のページの地形に合わせて置くので、遷移を始める前に出す
        if (m_gameJuice) {
          ecs::RunSystem(ctx.world, game::systems::SpawnPendingEffects,
                         *m_gameJuice);
        }
        TransitionToPage(ctx, hole->linkTarget);
        return true;
      }

      // 喜び演出の間に次ページのデータ取得を裏で進め、演出後に遷移する
      m_celebrationTargetPage = hole->linkTarget;
      m_celebrationNext = CelebrationNext::TransitionPage;
      if (m_transitionController && m_pageLoader) {
        m_transitionController->PrefetchPage(m_celebrationTargetPage,
                                             m_pageLoader.get());
      }
      BeginCupInCelebration(ctx, holeT->position);
      return true; // 1フレームに1回だけ遷移
    }
  }
  return false;
}

void WikiGolfScene::BeginCupInCelebration(core::GameContext &ctx,
                                          const XMFLOAT3 &holePos) {
  m_phase = ScenePhase::Celebrating;
  m_celebrationElapsed = 0.0f;
  m_celebrationIrisStarted = false;
  m_pendingLaunchTimer = -1.0f;

  // 演出を見せるためHUD類は隠す（遷移完了時/リザルトで元に戻る）
  if (m_hud) m_hud->SetVisible(false);
  if (m_minimapController) m_minimapController->SetVisible(
      game::controllers::MinimapController::Parts(ctx.world), false);
  m_slopeVisualization.ForceHide(
        game::systems::SlopeOverlayRenderers(ctx.world));
  if (m_shotGuide) m_shotGuide->Hide(game::guide::GuideQuads(ctx.world));

  XMFLOAT3 cameraPos = holePos;
  if (auto *camT = ctx.world.Get<Transform>(m_cameraEntity)) {
    cameraPos = camT->position;
  }

  XMFLOAT3 golferSpot = holePos;
  float golferHeight = 2.0f;
  if (m_clubController) {
    golferSpot = m_clubController->BeginCelebration(holePos, cameraPos);
    golferHeight = m_clubController->GetGolferHeight();
  }
  if (m_cameraController) {
    ecs::RunSystem(ctx.world, game::controllers::StartCelebrationCamera,
                   *m_cameraController, holePos, golferSpot, golferHeight);
  }
}

void WikiGolfScene::UpdateCupInCelebration(core::GameContext &ctx) {
  if (m_celebrationNext == CelebrationNext::None) {
    return; // 遷移要求済み(シーン切替待ち)
  }

  const float dt = ctx.frame.dt;
  m_celebrationElapsed += dt;

  if (m_cameraController) {
    m_cameraController->UpdateCelebrationView(
        ctx.frame.dt, game::controllers::CameraTransforms(ctx.world));
  }
  XMFLOAT3 cameraPos{};
  if (auto *camT = ctx.world.Get<Transform>(m_cameraEntity)) {
    cameraPos = camT->position;
  }
  if (m_clubController) {
    m_clubController->UpdateCelebration(
        dt, ctx.graphics, ctx.resource, cameraPos,
        game::controllers::ClubController::ClubModels(ctx.world));
  }
  if (m_gameJuice) {
    ecs::RunSystem(ctx.world, game::systems::UpdateEffects, *m_gameJuice,
                   ctx.frame.dt, m_cameraEntity, m_ballEntity);
  }
  UpdateProceduralFlagEffects(ctx, dt);
  UpdateCameraOcclusionFade(ctx, dt);
  UpdateCelebrationIris(ctx);

  // 喜びモーションとアイリスが終わったら遷移（念のため一定時間で打ち切る）
  constexpr float kCelebrationTimeoutSeconds = 12.0f;
  const bool motionFinished =
      !m_clubController || m_clubController->IsCelebrationFinished();
  const bool irisFinished =
      !m_celebrationIrisStarted || m_screenFade.IsFadeOutComplete();
  const bool finished = (motionFinished && irisFinished) ||
                        m_celebrationElapsed >= kCelebrationTimeoutSeconds;
  if (!finished) {
    return;
  }

  if (m_clubController) {
    m_clubController->EndCelebration();
  }
  if (m_gameJuice) {
    m_gameJuice->ResetFov();
  }

  const CelebrationNext next = m_celebrationNext;
  m_celebrationNext = CelebrationNext::None;
  if (next == CelebrationNext::Result) {
    if (ctx.sceneManager) {
      ctx.sceneManager->ChangeScene(
          std::make_unique<ResultScene>(m_pendingResultData));
    }
    return;
  }

  m_phase = ScenePhase::Playing;
  TransitionToPage(ctx, m_celebrationTargetPage);
  if (m_celebrationIrisStarted) {
    m_screenFade.FadeIn(0.5f, game::utils::FadeType::Fade, {0, 0, 0});
    m_celebrationIrisStarted = false;
  }
}

void WikiGolfScene::UpdateCelebrationIris(core::GameContext &ctx) {
  if (!m_clubController) {
    return;
  }

  // モーション終了のこの秒数前からアイリスを閉じ始める
  constexpr float kIrisLeadSeconds = 0.9f;
  constexpr float kIrisDurationSeconds = 1.2f;
  // 顔の半径（身長比）と、溜める円を顔より少し大きくする倍率
  constexpr float kFaceRadiusRatio = 0.12f;
  constexpr float kIrisHoldScale = 1.8f;

  if (!m_celebrationIrisStarted) {
    float remaining = 0.0f;
    if (!m_clubController->GetCelebrateRemainingSeconds(remaining) ||
        remaining > kIrisLeadSeconds) {
      return;
    }
    m_celebrationIrisStarted = true;
    m_screenFade.FadeOut(kIrisDurationSeconds,
                         game::utils::FadeType::IrisClose, {0, 0, 0});
  }

  // 顔の画面位置へ中心を追従させる（取れなければ画面中央で閉じる）
  float centerU = 0.5f;
  float centerV = 0.5f;
  float holdRadius = 0.0f;
  XMFLOAT3 face{};
  XMMATRIX view, proj;
  if (m_clubController->GetGolferFaceWorldPosition(
          game::controllers::ClubController::ClubReadTransforms(ctx.world),
          face) &&
      game::utils::GetCameraMatrices(
          game::utils::CameraParts(ctx.world), ctx.graphics, m_cameraEntity,
          view, proj)) {
    const XMVECTOR viewPos =
        XMVector3TransformCoord(XMLoadFloat3(&face), view);
    const float depth = XMVectorGetZ(viewPos);
    if (depth > 0.01f) {
      const XMVECTOR clip = XMVector3TransformCoord(XMLoadFloat3(&face),
                                                    view * proj);
      centerU = XMVectorGetX(clip) * 0.5f + 0.5f;
      centerV = 0.5f - XMVectorGetY(clip) * 0.5f;
      XMFLOAT4X4 p;
      XMStoreFloat4x4(&p, proj);
      const float worldRadius =
          m_clubController->GetGolferHeight() * kFaceRadiusRatio;
      holdRadius = worldRadius * p._22 / (2.0f * depth) * kIrisHoldScale;
    }
  }
  m_screenFade.SetCenter(std::clamp(centerU, 0.0f, 1.0f),
                         std::clamp(centerV, 0.0f, 1.0f));
  m_screenFade.SetIrisHoldRadius(std::clamp(holdRadius, 0.0f, 0.5f));
}

} // namespace game::scenes
