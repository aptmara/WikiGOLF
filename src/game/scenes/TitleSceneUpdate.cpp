/**
 * @file TitleSceneUpdate.cpp
 * @brief TitleSceneUpdate の実装
*/

#include "ResultScene.h"
#include "TitleScene.h"
#include <utility>
#include "TitleMenuSheet.h"
#include "title_cinematic/TitleMenuTouch.h"
#include "title_cinematic/TitleMenuRobot.h"
#include "title_cinematic/TitleGlobeSpin.h"
#include "TitleSceneSupport.h"
#include "title_cinematic/TitleCinematicDirector.h"
#include "title_cinematic/TitleFrameCapture.h"
#include "../../core/BuildEdition.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../core/ScreenConstants.h"
#include "../../core/SceneManager.h"
#include "../../core/StringUtils.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../graphics/VideoPlayer.h"
#include "../../graphics/TextRenderer.h"
#include "../../graphics/SkyboxTextureGenerator.h"
#include "../components/Camera.h"
#include "../components/GrassField.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/UIButton.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "../systems/SkyboxRenderSystem.h"
#include "../systems/GrassFieldBuilder.h"
#include "../systems/SkyGlobeLayout.h"
#include "../systems/TerrainGenerator.h"
#include "../systems/WikiClient.h"
#include "../../core/StringUtils.h"
#include "LoadingScene.h"
#include "SettingsScene.h"
#include "AchievementScene.h"
#include "RankingScene.h"
#include "WikiGolfScene.h"
#include "../utils/SoundCues.h"
#include <filesystem>
#include <fstream>
#include <thread>
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <windows.h>
#include <shellapi.h> // ShellExecuteA用


namespace game::scenes {

namespace {
/** @brief 撮影用に、マウスの代わりに芝と木の上をなぞる動きを入れるか */
bool IsDebugTouchEnabled() {
  static const bool enabled = [] {
    char value[8] = {};
    return GetEnvironmentVariableA("WIKIGOLF_TITLE_DEBUG_TOUCH", value, sizeof(value)) > 0;
  }();
  return enabled;
}

/** @brief 撮影用に、マウスの代わりに地球儀の上を横切ってなでる動きを入れるか */
bool IsDebugGlobeEnabled() {
  static const bool enabled = [] {
    char value[8] = {};
    return GetEnvironmentVariableA("WIKIGOLF_TITLE_DEBUG_GLOBE", value, sizeof(value)) > 0;
  }();
  return enabled;
}
} // namespace

using namespace DirectX;

void TitleScene::UpdateFlyover(core::GameContext &ctx, float dt) {
  if (m_firstFlyoverFrame) {
    dt = 0.0f;
    m_firstFlyoverFrame = false;
  }
  m_time += dt;
  const bool finished = !m_cinematicDirector || m_cinematicDirector->Update(ctx, dt);
  // メニューの紙は、ロゴが退く頃から検索欄で始まる自分の時計で開く。ディレクターの時刻に合わせる
  if (m_menuSheet && m_cinematicDirector) {
    // kIntroAnchor は UI の入場の時刻（ロゴが退く頃）。UI の時刻は演出より kUiDelay 遅れる
    using Director = title_cinematic::TitleCinematicDirector;
    const float uiTime = m_cinematicDirector->GetElapsedTime() - Director::kLeadIn - Director::kUiDelay;
    m_menuSheet->SyncIntro(ctx, uiTime - TitleMenuSheet::kIntroAnchor,
                           m_cinematicDirector->WasSkipped());
  }
  if (finished) {
    m_state = TitleState::MainMenu;
    // 導入を飛ばしたときは、導入用の風の音がメニューの曲に重なって残らないよう消す
    if (m_cinematicDirector && m_cinematicDirector->WasSkipped() && ctx.audio) {
      ctx.audio->FadeOutOneShot(kFlyoverAudioLabel, 0.5f);
    }
  }
}

/**
 * @brief 打ち出し演出を経たあとの、実際のシーン切り替えを行います。
*/
void TitleScene::ExecuteLaunch(core::GameContext &ctx, PendingLaunch launch) {
  StopIntroAudio(ctx);
  switch (launch) {
  case PendingLaunch::NewGame: {
    title_scene_detail::ResetStandardStartData(ctx, m_oniMode);
    auto loadingScene = std::make_unique<LoadingScene>(
        []() { return std::make_unique<WikiGolfScene>(false); });
    ctx.sceneManager->ChangeScene(std::move(loadingScene));
    break;
  }
  case PendingLaunch::Daily: {
    title_scene_detail::ResetDailyChallengeStartData(ctx);
    auto loadingScene = std::make_unique<LoadingScene>(
        []() { return std::make_unique<WikiGolfScene>(false); });
    ctx.sceneManager->ChangeScene(std::move(loadingScene));
    break;
  }
  case PendingLaunch::Tutorial:
    ctx.sceneManager->ChangeScene(std::make_unique<WikiGolfScene>(true));
    break;
  case PendingLaunch::None:
    break;
  }
}

/**
 * @brief メニューの action を実行します（クリックと Enter キーの共通処理）。
 * @details 打ち出しを伴う決定（デイリー・チュートリアル）はフラグを立てるだけで、
 *          切り替えは OnUpdate の最後でまとめて行う。「はじめから」は先に接続を確かめる。
*/
void TitleScene::HandleMenuAction(core::GameContext &ctx, const std::string &action,
                                  bool &startDailyChallenge, bool &startTutorial,
                                  bool &exitGame) {
  if (m_startConnectionChecking && action != "new_game") {
    return;
  }
  auto pushOver = [&](std::unique_ptr<core::Scene> scene) {
    if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
    // 重ねた画面の間はタイトルの更新が止まるので、選択と輪を消しておく
    if (m_menuSheet) m_menuSheet->ResetHighlight(ctx);
    m_globeSpin.ReleaseGrab();
    ctx.sceneManager->PushScene(std::move(scene));
  };

  if (action == "new_game") {
    auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity);
    if (ptxt) {
      ptxt->text = L"Connecting...\n\nWikiへの接続を確認中です";
    }
    if (!m_startConnectionChecking) {
      LOG_INFO("TitleScene", "Testing Wikipedia connection...");
      m_startConnectionChecking = true;
      m_startConnectionElapsed = 0.0f;
      m_startConnectionState = std::make_shared<StartConnectionState>();
      auto state = m_startConnectionState;
      std::thread([state]() {
        game::systems::WikiClient client;
        state->title = client.FetchRandomPageTitle();
        state->completed.store(true, std::memory_order_release);
      }).detach();
      if (ctx.audio)
        ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
      m_popupTimer = 0.8f;
    } else {
      m_popupTimer = std::max(m_popupTimer, 0.8f);
    }
  } else if (action == "oni_mode") {
    m_oniMode = !m_oniMode;
    if (m_menuSheet) m_menuSheet->SetNoHint(ctx, m_oniMode);
    if (ctx.audio)
      ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
  } else if (action == "daily") {
    if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_hard.mp3", game::sound_volume::kUiHard);
    startDailyChallenge = true;
  } else if (action == "tutorial") {
    if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_hard.mp3", game::sound_volume::kUiHard);
    startTutorial = true;
  } else if (action == "course") {
    if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
    m_state = TitleState::CourseSelect;
    SetMainMenuVisible(ctx, false);
    SetCourseSelectVisible(ctx, true);
    m_focusIndex = 0;
  } else if (action == "option") {
    pushOver(std::make_unique<SettingsScene>());
  } else if (action == "ranking") {
    if constexpr (!core::kTrialBuild) {
      pushOver(std::make_unique<RankingScene>());
    }
  } else if (action == "achievement") {
    if constexpr (!core::kTrialBuild) {
      pushOver(std::make_unique<AchievementScene>());
    }
  } else if (action == "exit") {
    exitGame = true;
  } else if (action == "feedback") {
    if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
    ShellExecuteA(nullptr, "open",
                  "https://docs.google.com/forms/d/e/1FAIpQLSfWLEiK-PTaRcCkLC96uWThzZsgaZfn1CZ2SCJgcKT41T3CIA/viewform",
                  nullptr, nullptr, SW_SHOW);
  }
}

/**
 * @brief シーンの毎フレーム更新処理を行います。
*/
void TitleScene::OnUpdate(core::GameContext &ctx) {
#ifdef WIKIGOLF_DEBUG_TOOLS
  if (m_titleInspector.UpdatePreview(ctx, *this)) {
    return;
  }
#endif
  // Cheat code to force transition to ResultScene (体験版では無効)
  if (!core::kTrialBuild &&
      ctx.input.GetKey(VK_CONTROL) &&
      ctx.input.GetKey('Z') &&
      ctx.input.GetKey('X') &&
      ctx.input.GetKey('C') &&
      ctx.input.GetKey('V'))
  {
      ResultData debugData;
      debugData.targetPage = "Debug forced transition page";
      debugData.shotCount = 5;
      debugData.par = 4;
      debugData.pathHistory = { "TitleScene", "CheatJumper" };
      debugData.isNewRecord = true;
      ctx.sceneManager->ChangeScene(std::make_unique<ResultScene>(debugData));
      return;
  }

  if (m_state == TitleState::IntroVideo) {
    if (m_videoPlayer) {
      m_videoPlayer->Update(ctx.graphics.GetContext(), ctx.dt);

      // 動画再生とロードが完了したか確認
      bool loadReady = true;
      if (m_startupLoadTask.valid()) {
        loadReady = m_startupLoadTask.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
      }
      if (m_videoPlayer->IsFinished() && loadReady) {
        m_introFadeTime = std::min(m_introFadeTime + ctx.dt, 0.35f);
        if (m_introFadeTime < 0.35f) {
          return;
        }
        m_state = TitleState::MainMenu;
        StopIntroAudio(ctx);
        m_videoPlayer->Stop();
        m_videoPlayer.reset();
        FinalizeStartupLoad(ctx);
      }
    } else {
      // 動画再生に失敗した場合のフォールバック
      bool loadReady = true;
      if (m_startupLoadTask.valid()) {
        loadReady = m_startupLoadTask.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
      }
      if (loadReady) {
        m_state = TitleState::MainMenu;
        StopIntroAudio(ctx);
        FinalizeStartupLoad(ctx);
      }
    }
    return;
  }

  if (m_state == TitleState::Flyover) {
    UpdateFlyover(ctx, ctx.dt);
    return;
  }

  m_postFlyoverTime += ctx.dt;
  title_cinematic::TitleFrameCapture::Instance().SetTimelineTime(
      title_cinematic::TitleCinematicDirector::kDuration + m_postFlyoverTime);

  m_time += ctx.dt;

  auto *skybox = ctx.world.Get<components::Skybox>(m_skyboxEntity);
  if (skybox) {
    skybox->time = m_time;
  }

  // 地球儀の向きは UpdateMenuTouch（TitleGlobeSpin）が毎フレーム書く
  if (m_cinematicDirector) {
    m_cinematicDirector->UpdateMenuIdle(ctx, ctx.dt);
  }
  // 演出のあとも、検索から紙が開く導入が続いていれば進める（クリックかキーで飛ばせる）
  // 飛ばしたクリック・キーは、そのフレームではメニューの操作にしない
  const bool introSkipped = m_menuSheet && m_menuSheet->AdvanceIntro(ctx, ctx.dt);

  // 決定後の打ち出し演出中: Wiki 球を打ち出し、白い光で覆ってから切り替える。
  // ボタンは受け付けない
  if (m_pendingLaunch != PendingLaunch::None) {
    m_launchElapsed += ctx.dt;
    if (m_cinematicDirector) {
      m_cinematicDirector->UpdateMenuLaunch(ctx, ctx.dt);
    }
    UpdateMenuTouch(ctx, false);
    if (m_menuSheet) {
      m_menuSheet->Update(ctx, ctx.dt, false);
      m_menuSheet->UpdateLaunch(ctx, m_launchElapsed);
    }
    if (m_launchElapsed >= TitleMenuSheet::kLaunchChangeTime) {
      ExecuteLaunch(ctx, m_pendingLaunch);
    }
    return;
  }

  // UIButton の状態をポーリングしてアクションを処理
  bool newGame = false;
  bool startDailyChallenge = false;
  bool startTutorial = false;
  bool exitGame = false;

  if (m_startConnectionChecking) {
    m_startConnectionElapsed += ctx.dt;
  }

  const bool startConnectionCompleted =
      m_startConnectionChecking && m_startConnectionState &&
      m_startConnectionState->completed.load(std::memory_order_acquire);
  const bool startConnectionTimedOut =
      m_startConnectionChecking &&
      m_startConnectionElapsed >= title_scene_detail::kStartConnectionTimeoutSeconds;

  if (startConnectionCompleted || startConnectionTimedOut) {
    std::string res;
    if (startConnectionCompleted) {
      res = m_startConnectionState->title;
    }
    m_startConnectionState.reset();
    m_startConnectionChecking = false;
    m_startConnectionElapsed = 0.0f;

    if (startConnectionCompleted && res != "Error" && !res.empty()) {
      LOG_INFO("TitleScene", "Wikipedia connection test passed. Title: {}",
               res);
      if (ctx.audio)
        ctx.audio->PlaySE(ctx, "se_shot_hard.mp3", game::sound_volume::kUiHard);
      newGame = true;
    } else {
      if (startConnectionTimedOut) {
        LOG_WARN("TitleScene", "Wikipedia connection test timed out.");
      } else {
        LOG_WARN("TitleScene", "Wikipedia connection test failed.");
      }
      if (ctx.audio)
        ctx.audio->PlaySE(ctx, "se_cancel.mp3", game::sound_volume::kCancel);
      auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity);
      if (ptxt) {
        ptxt->text = title_scene_detail::kConnectionFailedMessage;
      }
      m_popupDuration = 2.0f;
      m_popupTimer = m_popupDuration;
    }
  }

#ifdef WIKIGOLF_DEBUG_TOOLS
  // 打ち出し演出の確認用: メニューに入って 1.5 秒後にチュートリアルと同じ扱いで打ち出す
  if (m_state == TitleState::MainMenu && !m_debugLaunchChecked &&
      m_postFlyoverTime >= 1.5f) {
    m_debugLaunchChecked = true; // 環境変数は一度だけ読む
    char value[8] = {};
    // 撮影用: WIKIGOLF_TITLE_DEBUG_SELECT=N でリンク N を選んだ状態（白い帯と輪）にする
    if (GetEnvironmentVariableA("WIKIGOLF_TITLE_DEBUG_SELECT", value, sizeof(value)) > 0 &&
        m_menuSheet) {
      m_menuSheet->SelectLink(ctx, std::atoi(value));
    }
    value[0] = 0;
    // 撮影用: WIKIGOLF_TITLE_DEBUG_HOVER=N でプレビュー札を出しっぱなしにする
    // （0〜4 がリンク、5 がノーヒント。メニューが操作可能になってから出る）
    if (GetEnvironmentVariableA("WIKIGOLF_TITLE_DEBUG_HOVER", value, sizeof(value)) > 0 &&
        m_menuSheet) {
      m_menuSheet->PinPreview(ctx, std::atoi(value));
    }
    value[0] = 0;
    if (GetEnvironmentVariableA("WIKIGOLF_TITLE_DEBUG_LAUNCH", value, sizeof(value)) > 0 &&
        value[0] == '1') {
      startTutorial = true;
    }
  }
  if (m_state == TitleState::MainMenu && !newGame) {
    TryDebugCourseAutoStart(ctx);
  }
#endif

  if (m_state == TitleState::CourseSelect) {
    UpdateCourseSelect(ctx);
    UpdateMenuTouch(ctx, false);
  } else if (!newGame) {
    // メインメニュー: 紙のリンク・タグ・ノーヒントは透明な UIButton で当たりを取る
    std::string action;
    ctx.world.Query<components::UIButton>().Each(
        [&](ecs::Entity, components::UIButton &btn) {
          if (introSkipped || !btn.visible || !action.empty()) return;
          if (btn.state == components::ButtonState::Pressed &&
              ctx.input.GetMouseButtonDown(0)) {
            action = btn.action;
          }
        });
    // 選択（ホバー・上下キー）と白い輪。Enter / Space で選んだリンクを決定する
    // お知らせや接続確認の表示中は、選択とキー操作を止める。クリックは前の版と同じく
    // 通す（接続確認中は HandleMenuAction が new_game 以外を弾く）
    const bool interactive =
        m_popupTimer <= 0.0f && !m_startConnectionChecking && !introSkipped;
    std::string keyAction;
    if (m_menuSheet) {
      // 地球儀をつかんでいる間は、紙の上を通ってもリンクを選ばない
      keyAction = m_menuSheet->Update(ctx, ctx.dt, interactive && !m_globeSpin.IsGrabbed());
    }
    if (action.empty()) {
      action = std::move(keyAction);
    }
    if (!action.empty()) {
      HandleMenuAction(ctx, action, startDailyChallenge, startTutorial, exitGame);
    }
    // 紙の外では、マウスで芝を押し倒したり木を揺らしたりできる
    const bool onTop = !ctx.sceneManager || ctx.sceneManager->Current() == this;
    // 地球儀をつかんでいる間は、紙の上へ出ても回し続ける
    const bool debugPointer = IsDebugTouchEnabled() || IsDebugGlobeEnabled();
    UpdateMenuTouch(ctx,
                    interactive && onTop && action.empty() &&
                        (debugPointer || !(m_menuSheet && m_menuSheet->ContainsPointer(ctx))),
                    onTop && !introSkipped);
  }

  // 決定: 打ち出し演出を挟んでから切り替える (演出がなければすぐ切り替える)
  {
    PendingLaunch requested = PendingLaunch::None;
    if (newGame) {
      requested = PendingLaunch::NewGame;
    } else if (startDailyChallenge) {
      requested = PendingLaunch::Daily;
    } else if (startTutorial) {
      requested = PendingLaunch::Tutorial;
    }
    if (requested != PendingLaunch::None) {
      if (m_cinematicDirector && m_menuSheet &&
          !m_cinematicDirector->IsMenuLaunchActive()) {
        m_pendingLaunch = requested;
        m_launchElapsed = 0.0f;
        m_cinematicDirector->BeginMenuLaunch(ctx);
        m_menuSheet->BeginLaunch(ctx);
        // 打ち出し中はポップアップの更新まで進まないので、ここで消しておく
        m_popupTimer = 0.0f;
        if (auto *pbg = ctx.world.Get<components::UIText>(m_popupBgEntity)) pbg->visible = false;
        if (auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity)) ptxt->visible = false;
      } else {
        ExecuteLaunch(ctx, requested);
      }
    }
  }
  if (exitGame) {
    StopIntroAudio(ctx);
    ctx.shouldClose = true;
  }

  if (m_startConnectionChecking) {
    m_popupTimer = std::max(m_popupTimer, 0.8f);
  }

  // ポップアップの更新
  if (m_popupTimer > 0.0f) {
    m_popupTimer -= ctx.dt;
    float alpha = std::min(m_popupTimer * 2.0f, 1.0f); // 残り0.5秒でフェードアウト
    if (m_popupTimer > m_popupDuration - 0.5f) {
      alpha = (m_popupDuration - m_popupTimer) * 2.0f; // 最初の0.5秒でフェードイン
    }
    alpha = std::clamp(alpha, 0.0f, 1.0f);

    auto *pbg = ctx.world.Get<components::UIText>(m_popupBgEntity);
    auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity);
    if (pbg && ptxt) {
      pbg->visible = true;
      ptxt->visible = true;
      pbg->style.bgColor.w = alpha * 0.95f;
      pbg->style.borderColor.w = alpha;
      ptxt->style.color.w = alpha;
    }
  } else {
    auto *pbg = ctx.world.Get<components::UIText>(m_popupBgEntity);
    auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity);
    if (pbg && ptxt) {
      pbg->visible = false;
      ptxt->visible = false;
    }
  }
}


void TitleScene::UpdateMenuTouch(core::GameContext &ctx, bool pointerActive, bool grabAllowed) {
  if (!m_menuTouch) {
    if (!m_cinematicDirector) return;
    // メニューの姿勢になった木を「まっすぐ」として覚える
    m_menuTouch = std::make_unique<title_cinematic::TitleMenuTouch>();
    m_menuTouch->Initialize(ctx, m_cameraEntity,
                            m_cinematicDirector->GetSceneryFoliageEntities());
    m_globeSpin.Reset();
  }
  // 撮影用: WIKIGOLF_TITLE_DEBUG_TOUCH=1 で、芝と右手の木の上をなぞる動きを入れる
  if (IsDebugTouchEnabled() && pointerActive) {
    const float t = m_time;
    m_menuTouch->OverridePointer(880.0f + 330.0f * std::sin(t * 1.7f),
                                 520.0f + 140.0f * std::sin(t * 0.83f));
  }
  // 撮影用: WIKIGOLF_TITLE_DEBUG_GLOBE=1 で、地球儀の左端から右端へ斜めになでる動きを入れる
  if (IsDebugGlobeEnabled() && pointerActive) {
    float px = 0.0f, py = 0.0f;
    if (DebugGlobePointer(ctx, px, py)) m_menuTouch->OverridePointer(px, py);
  }

  // 右下のロボット: 紙が操作できるようになったら入ってくる。ロボットの上のクリックは
  // 地球儀・芝・木には回さない（地球儀のつかみ中と紙の上では反応しない）
  if (!m_menuRobot) m_menuRobot = std::make_shared<title_cinematic::TitleMenuRobot>();
  {
    title_cinematic::TitleMenuRobot::Input robotIn;
    robotIn.menuReady = m_menuSheet && m_menuSheet->IsReady();
    robotIn.hasRay = m_menuTouch->PointerRay(ctx, robotIn.rayOrigin, robotIn.rayDir);
    robotIn.clickAllowed = pointerActive && !m_menuTouch->IsGrabbingTree() &&
                           !m_globeSpin.IsGrabbed() && !m_globeSpin.IsTouching() &&
                           ctx.input.GetMouseButtonDown(0);
    robotIn.launching = m_pendingLaunch != PendingLaunch::None;
    if (const auto *globeTr = ctx.world.Get<components::Transform>(m_globeEntity)) {
      robotIn.globePos = globeTr->position;
    }
    if (m_menuRobot->Update(ctx, m_entityOwner, m_cameraEntity, ctx.dt, robotIn)) {
      pointerActive = false;
      grabAllowed = false;
    }
  }

  // 地球儀: 打ち出し中は演出が向きを書くので触らない
  bool globeTouching = false;
  if (m_pendingLaunch != PendingLaunch::None) {
    m_globeSpin.Reset();
  } else if (auto *globeTr = ctx.world.Get<components::Transform>(m_globeEntity)) {
    title_cinematic::TitleGlobeSpin::Pointer in;
    in.hasRay = m_menuTouch->PointerRay(ctx, in.origin, in.dir);
    // 木をつかんでいる間は、地球儀には触れない
    in.hoverAllowed = pointerActive && !m_menuTouch->IsGrabbingTree();
    in.grabAllowed = grabAllowed;
    in.buttonDown = ctx.input.GetMouseButtonDown(0);
    // ウィンドウの外で離したときも解けるよう、OS のボタンの状態も見る（撮影用の差し替え中は除く）
    in.buttonHeld = ctx.input.GetMouseButton(0) &&
                    (IsDebugGlobeEnabled() || IsDebugTouchEnabled() ||
                     (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
    m_globeSpin.Update(ctx.dt, in, globeTr->position,
                       game::systems::kSkyGlobeModelRadius * globeTr->scale.x,
                       globeTr->rotation);
    globeTouching = m_globeSpin.IsTouching();
  }
  // 地球儀に触れている間は、その後ろの芝を倒さず木も揺らさない
  m_menuTouch->Update(ctx, ctx.dt, pointerActive && !globeTouching);
}

/** @brief 撮影用の、地球儀をなでるマウス位置（仮想解像度の画面座標）。 */
bool TitleScene::DebugGlobePointer(core::GameContext &ctx, float &outX, float &outY) const {
  const auto *camTr = ctx.world.Get<components::Transform>(m_cameraEntity);
  const auto *globeTr = ctx.world.Get<components::Transform>(m_globeEntity);
  if (!camTr || !globeTr) return false;
  float fovY = XM_PIDIV4;
  if (const auto *cam = ctx.world.Get<components::Camera>(m_cameraEntity)) fovY = cam->fov;
  const float ty = std::tan(fovY * 0.5f);
  const float tx = ty * (core::kVirtualScreenWidth / core::kVirtualScreenHeight);
  const float radius = game::systems::kSkyGlobeModelRadius * globeTr->scale.x;

  // 4 秒周期: 前半 1 秒に球の左端の外から斜めになでて球の上で止め、残りはそこで待つ
  // （止めたあとも、慣性で回り続けるかを見るため）
  const float phase = std::fmod(m_postFlyoverTime, 4.0f);
  const float u = std::min(phase / 1.0f, 1.0f);
  const float sx = radius * (-1.35f + 1.65f * u);
  const float sy = radius * (-0.20f + 0.30f * u);

  const XMMATRIX m = XMMatrixRotationQuaternion(XMLoadFloat4(&camTr->rotation));
  const XMVECTOR point = XMVectorAdd(
      XMLoadFloat3(&globeTr->position),
      XMVectorAdd(XMVectorScale(m.r[0], sx), XMVectorScale(m.r[1], sy)));
  const XMVECTOR v = XMVectorSubtract(point, XMLoadFloat3(&camTr->position));
  const float z = XMVectorGetX(XMVector3Dot(v, m.r[2]));
  if (z < 0.1f) return false;
  const float ndcX = XMVectorGetX(XMVector3Dot(v, m.r[0])) / (z * tx);
  const float ndcY = XMVectorGetX(XMVector3Dot(v, m.r[1])) / (z * ty);
  outX = (ndcX + 1.0f) * 0.5f * core::kVirtualScreenWidth;
  outY = (1.0f - ndcY) * 0.5f * core::kVirtualScreenHeight;
  return true;
}

} // namespace game::scenes
