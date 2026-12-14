/**
 * @file TitleScene.cpp
 * @brief TitleScene の実装
*/

#include "TitleScene.h"
#include "TitleSceneSupport.h"
#include "title_cinematic/TitleMenuRobot.h"
#include "title_cinematic/TitleCourseModels.h"
#include "title_cinematic/TitleMenuTouch.h"
#include "TitleMenuSheet.h"
#ifdef WIKIGOLF_DEBUG_TOOLS
#include "title_cinematic/TitleFrameCapture.h"
#endif
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../graphics/SkyboxTextureGenerator.h"
#include "../systems/GlobeModel.h"

namespace game::scenes {

/** @brief ロゴ再生とタイトルシーンの読み込みを開始する。 */
void TitleScene::OnEnter(core::GameContext &ctx) {
  LOG_INFO("TitleScene", "OnEnter (WIKI GOLF High-End UI Style)");

  m_time = 0.0f;
  m_nextStartupMesh = 0;
  m_introFadeTime = 0.0f;
  m_menuTouch.reset();
  m_menuRobot.reset();
  m_menuSheet.reset();
  m_oniMode = false;

  // マウスカーソル表示
  ctx.input.SetMouseCursorVisible(true);
  ctx.input.SetMouseCursorLocked(false);

  bool playLogo = m_entry == Entry::Opening;
#ifdef WIKIGOLF_DEBUG_TOOLS
  playLogo = playLogo && !title_cinematic::ShouldSkipTitleIntro();
#endif
  if (playLogo) {
    m_videoPlayer = std::make_unique<graphics::VideoPlayer>();
    if (!m_videoPlayer->Initialize(ctx.graphics.GetDevice(), "Assets/videos/aptma_intro.mp4")) {
      LOG_ERROR("TitleScene", "Failed to load intro video");
      m_videoPlayer.reset();
    } else if (ctx.audio) {
      ctx.audio->PlayOneShotFile(ctx, kIntroAudioLabel, "Assets/videos/aptma_intro.mp4",
                                 title_scene_detail::kIntroAudioVolume);
    }
  }

  m_startupLoadTask = std::async(std::launch::async, [&ctx]() {
    StartupData data;
    data.terrain = title_cinematic::BuildTitleCinematicTerrain(data.layout);
    data.robot = std::make_shared<title_cinematic::TitleMenuRobot>();
    const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    try {
      data.robot->LoadModel();
      graphics::SkyboxTextureGenerator gen;
      gen.LoadSeamlessSkyCubemapFromSideFile(
          ctx.graphics.GetDevice(), L"Assets/textures/skybox_default_px_1767953230432.png",
          data.sky);
      if (ctx.audio) {
        ctx.resource.LoadAudio("Assets/sounds/bgm_title.mp3");
      }
      ctx.resource.LoadModelTextures(systems::kGlobeLodModels[0]);
      LOG_INFO("TitleScene", "Async load finished");
    } catch (const std::exception &e) {
      LOG_ERROR("TitleScene", "Exception caught in async load task: {}", e.what());
    } catch (...) {
      LOG_ERROR("TitleScene", "Unknown exception caught in async load task!");
    }
    if (SUCCEEDED(hrCom)) {
      CoUninitialize();
    }
    return data;
  });
}

/** @brief ロゴの再生中にメインスレッドで1フレームに1モデルを読み込む。 */
void TitleScene::LoadNextStartupMesh(core::GameContext &ctx) {
  using namespace title_cinematic::models;
  static constexpr const char *paths[] = {
      systems::kGlobeLodModels[0], "Assets/models/golfball.glb",
      kTee, kOak, kCypress, kPine, kDistantForest, kAzalea, kMeadowFlower,
      kReeds, kRiverRockA, kRiverRockB, kRiverRockC, kLilyPad,
      kFloweringLilyPad, kAzaleaPetal};
  if (m_nextStartupMesh < std::size(paths)) {
    ctx.resource.LoadMesh(paths[m_nextStartupMesh]);
    ++m_nextStartupMesh;
  }
}

} // namespace game::scenes
