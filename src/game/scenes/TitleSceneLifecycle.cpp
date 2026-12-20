/**
 * @file TitleSceneLifecycle.cpp
 * @brief TitleSceneLifecycle の実装
*/

#include "ResultScene.h"
#include "TitleScene.h"
#include "TitleMenuSheet.h"
#include "TitleMenuLayout.h"
#include "title_cinematic/TitleMenuTouch.h"
#include "title_cinematic/TitleMenuRobot.h"
#ifdef WIKIGOLF_DEBUG_TOOLS
#include "title_cinematic/TitleFrameCapture.h"
#endif
#include "TitleSceneSupport.h"
#include "title_cinematic/TitleCinematicDirector.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../core/SceneManager.h"
#include "../../core/StringUtils.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../graphics/VideoPlayer.h"
#include "../../graphics/TextRenderer.h"
#include "../../graphics/SkyboxTextureGenerator.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/UIButton.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "../systems/GrassFieldRenderer.h"
#include "../systems/SkyboxRenderSystem.h"
#include "../systems/TerrainGenerator.h"
#include "../systems/WikiClient.h"
#include "../../core/StringUtils.h"
#include "LoadingScene.h"
#include "SettingsScene.h"
#include "WikiGolfScene.h"
#include <filesystem>
#include <fstream>
#include <thread>
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <windows.h>
#include <shellapi.h> // ShellExecuteA用


namespace game::scenes {

using namespace DirectX;

TitleScene::TitleScene() = default;
TitleScene::TitleScene(Entry entry) : m_entry(entry) {}
TitleScene::TitleScene(std::wstring startupNotice)
    : m_startupNotice(std::move(startupNotice)), m_entry(Entry::ReturnToMenu) {}
TitleScene::~TitleScene() = default;

/**
 * @brief シーンの描画処理を行います。
*/
void TitleScene::RenderOffscreen(core::GameContext &ctx) {
  if (m_cinematicDirector && !m_cinematicDirector->IsFinished()) {
    m_cinematicDirector->RenderPortal(ctx);
  }
}

void TitleScene::Render(core::GameContext &ctx) {
  if (m_state != TitleState::IntroVideo || !m_videoPlayer || !ctx.textRenderer) {
    return;
  }

  auto *srv = m_videoPlayer->GetSRV();
  if (!srv) {
    return;
  }

  ctx.textRenderer->BeginDraw();
  D2D1_RECT_F rect = {0, 0, ctx.textRenderer->GetWidth(), ctx.textRenderer->GetHeight()};
  ctx.textRenderer->RenderImage(srv, rect);
  const float fade = std::clamp(m_introFadeTime / 0.35f, 0.0f, 1.0f);
  const float easedFade = fade * fade * (3.0f - 2.0f * fade);
  ctx.textRenderer->FillFullScreenRect({0.0f, 0.0f, 0.0f, easedFade});
  ctx.textRenderer->EndDraw();
}

/**
 * @brief シーンを抜ける際の後処理を行います。
*/
void TitleScene::OnExit(core::GameContext &ctx) {
  LOG_INFO("TitleScene", "OnExit");
  if (m_startupLoadTask.valid()) {
    m_startupLoadTask.wait();
  }
#ifdef WIKIGOLF_DEBUG_TOOLS
  title_cinematic::TitleFrameCapture::Instance().EndTimeline(ctx);
#endif
  if (m_state == TitleState::Flyover) ctx.input.SetMouseCursorVisible(true);
  if (ctx.audio) {
    ctx.audio->StopBGM();
  }
  StopIntroAudio(ctx);
  if (ctx.audio) ctx.audio->StopOneShot(kFlyoverAudioLabel);
  if (m_videoPlayer) {
    m_videoPlayer->Stop();
    m_videoPlayer.reset();
  }
  if (m_cinematicDirector) {
    m_cinematicDirector->Shutdown(ctx);
    m_cinematicDirector.reset();
  }
  if (m_menuRobot) {
    m_menuRobot->ReleaseMesh(ctx);
    m_menuRobot.reset();
  }
  if (const auto *floor = ctx.world.Get<components::MeshRenderer>(m_floorEntity)) {
    ctx.resource.ReleaseDynamicMesh(floor->mesh);
  }
  DestroyAllEntities(ctx);
  game::systems::ClearGrassField(ctx.world);
  m_pendingLaunch = PendingLaunch::None;
  m_launchElapsed = 0.0f;
  m_menuTouch.reset();
  m_menuSheet.reset();
  if (ctx.textRenderer) {
    ctx.textRenderer->ClearPerspectiveGroup(title_menu::kSheetPerspectiveGroup);
  }
}

void TitleScene::StopIntroAudio(core::GameContext &ctx) {
  if (ctx.audio) {
    ctx.audio->StopOneShot(kIntroAudioLabel);
  }
}

} // namespace game::scenes

