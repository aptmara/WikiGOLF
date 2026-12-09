/**
 * @file TitleSceneUpdate.cpp
 * @brief TitleSceneUpdate の実装
*/

#include "ResultScene.h"
#include "TitleScene.h"
#include "TitleSceneSupport.h"
#include "title_cinematic/TitleFrameCapture.h"
#include "../../core/BuildEdition.h"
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

using namespace DirectX;

void TitleScene::UpdateFlyover(core::GameContext &ctx, float dt) {
  constexpr float duration = 13.0f;
  const float previousTime = m_flyoverTime;
  m_flyoverTime = std::min(m_flyoverTime + dt, duration);
  title_cinematic::TitleFrameCapture::Instance().SetTimelineTime(m_flyoverTime);
  m_time += dt;
  if (auto *skybox = ctx.world.Get<components::Skybox>(m_skyboxEntity)) {
    skybox->time = m_time;
  }
  if (auto *globe = ctx.world.Get<components::Transform>(m_globeEntity)) {
    const XMVECTOR rotation = XMQuaternionRotationRollPitchYaw(
        XMConvertToRadians(15.0f), m_time * 0.25f, 0.0f);
    XMStoreFloat4(&globe->rotation, rotation);
  }
  const auto smooth = [](float a, float b, float value) {
    const float t = std::clamp((value - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
  };
  const float travel = smooth(0.0f, 12.0f, m_flyoverTime);
  const float rise = smooth(8.3f, 13.0f, m_flyoverTime);
  const float globeReveal = smooth(7.8f, 10.1f, m_flyoverTime);
  if (auto *globe = ctx.world.Get<components::Transform>(m_globeEntity)) {
    const float scale = 3.42f * globeReveal;
    globe->scale = {scale, scale, scale};
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_globeEntity)) mr->isVisible = globeReveal > 0.001f;
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_teeLoEntity)) mr->isVisible = globeReveal > 0.35f;
  const float z = -45.0f + 33.0f * travel;
  float ground = 0.0f;
  if (const auto *source = ctx.world.GetGlobal<components::GrassFieldSource>();
      source && source->data) {
    ground = game::systems::SampleGrassFieldHeight(*source->data, 0.0f, z);
  }
  if (auto *tr = ctx.world.Get<components::Transform>(m_cameraEntity)) {
    const float lowY = ground + 0.17f;
    tr->position = {0.0f, lowY + (4.2f - lowY) * rise, z};
    const XMVECTOR nearTarget = XMVectorSet(0.0f, lowY + 0.22f, z + 8.0f, 1.0f);
    const XMVECTOR finalTarget = XMVectorSet(0.0f, 2.5f, 0.0f, 1.0f);
    const XMVECTOR target = XMVectorLerp(nearTarget, finalTarget, rise);
    const XMMATRIX view = XMMatrixLookAtLH(XMLoadFloat3(&tr->position), target,
                                           XMVectorSet(0, 1, 0, 0));
    XMStoreFloat4(&tr->rotation, XMQuaternionRotationMatrix(XMMatrixInverse(nullptr, view)));
  }
  if (auto *camera = ctx.world.Get<components::Camera>(m_cameraEntity)) {
    const float shotWide = smooth(3.0f, 3.7f, m_flyoverTime) *
                           (1.0f - smooth(6.3f, 8.3f, m_flyoverTime));
    camera->fov = XMConvertToRadians(60.0f + 7.0f * shotWide - 15.0f * rise);
  }
  components::TitleGrassGust gust;
  gust.active = true;
  if (const auto *last = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust.previous = last->current;
    gust.previousDirection = last->direction;
    gust.previousBallGust = last->ballGust;
  }
  const float gustStrength = smooth(0.0f, 0.8f, m_flyoverTime) *
                             (1.0f - smooth(8.3f, 11.3f, m_flyoverTime));
  gust.current = {0.0f, z + 1.5f, gustStrength, 1.25f};
  gust.direction = {0.0f, 1.0f, 0.85f, 1.35f};
  if (dt == 0.0f) {
    gust.previous = gust.current;
    gust.previousDirection = gust.direction;
    gust.previousBallGust = gust.ballGust;
  }
  ctx.world.SetGlobal(gust);

  if (auto *shadowFocusTr = ctx.world.Get<components::Transform>(m_shadowFocusEntity)) {
    const float focusZ = z + 8.0f * (1.0f - rise);
    shadowFocusTr->position = {0.0f, 2.5f, focusZ * (1.0f - rise)};
  }

  if (ctx.audio && previousTime < 3.4f && m_flyoverTime >= 3.4f) {
    ctx.audio->PlaySE(ctx, "se_shot_hard.mp3", game::sound_volume::kShotHardHit);
    title_cinematic::TitleFrameCapture::Instance().RecordAudioEvent(
        m_flyoverTime, "se_shot_hard.mp3", game::sound_volume::kShotHardHit);
  }
  if (ctx.audio && previousTime < 8.0f && m_flyoverTime >= 8.0f) {
    ctx.audio->PlaySE(ctx, "se_warp.mp3", game::sound_volume::kWarp);
    title_cinematic::TitleFrameCapture::Instance().RecordAudioEvent(
        m_flyoverTime, "se_warp.mp3", game::sound_volume::kWarp);
  }
  const auto *cameraTr = ctx.world.Get<components::Transform>(m_cameraEntity);
  const auto *camera = ctx.world.Get<components::Camera>(m_cameraEntity);
  const float shotAge = m_flyoverTime - 3.4f;
  const auto screenPoint = [&](float x, float y, float depth) {
    const float halfHeight = depth * std::tan(camera->fov * 0.5f);
    const XMVECTOR local = XMVectorSet((x / 640.0f - 1.0f) * halfHeight * camera->aspectRatio,
                                      (1.0f - y / 360.0f) * halfHeight, depth, 0.0f);
    return XMVectorAdd(XMLoadFloat3(&cameraTr->position),
                       XMVector3Rotate(local, XMLoadFloat4(&cameraTr->rotation)));
  };
  const auto shotPoint = [&](float age) {
    const XMFLOAT2 points[] = {{150.0f, 620.0f}, {422.0f, 235.0f},
                               {632.0f, 235.0f}, {842.0f, 235.0f},
                               {640.0f, 350.0f}};
    const float phase = std::clamp(age / 1.15f, 0.0f, 4.0f);
    const int segment = std::min(static_cast<int>(phase), 3);
    const auto point = [&](int index) {
      const auto p = points[std::clamp(index, 0, 4)];
      return XMVectorSet(p.x, p.y, 0.0f, 0.0f);
    };
    const XMVECTOR p = XMVectorCatmullRom(point(segment - 1), point(segment),
                                          point(segment + 1), point(segment + 2),
                                          phase - segment);
    return screenPoint(XMVectorGetX(p), XMVectorGetY(p), 5.0f + phase * 0.35f);
  };
  if (cameraTr && camera) {
    const float atmosphere = smooth(0.4f, 1.4f, m_flyoverTime) *
                             (1.0f - smooth(8.3f, 10.8f, m_flyoverTime));
    for (size_t i = 0; i < m_flyoverMotes.size(); ++i) {
      const float seed = static_cast<float>(i);
      const float phase = std::fmod(m_flyoverTime * (0.10f + 0.012f * (i % 5)) + seed * 0.618034f, 1.0f);
      const float alpha = atmosphere * std::sin(phase * XM_PI) * 0.40f;
      const auto e = m_flyoverMotes[i];
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
        mr->isVisible = alpha > 0.01f; mr->color.w = alpha;
      }
      if (auto *tr = ctx.world.Get<components::Transform>(e)) {
        const float x = std::fmod(seed * 177.3f + 65.0f, 1200.0f) +
                        32.0f * std::sin(m_flyoverTime * 1.3f + seed);
        const float y = 665.0f - phase * (300.0f + 28.0f * (i % 5));
        XMStoreFloat3(&tr->position, screenPoint(x, y, 3.6f + 0.25f * (i % 6)));
        tr->rotation = cameraTr->rotation;
        const float size = 0.025f + 0.012f * (i % 4);
        tr->scale = {size, size, size};
      }
    }
    for (size_t i = 0; i < m_globeFragments.size(); ++i) {
      const float delay = 7.75f + 0.018f * static_cast<float>(i % 24);
      const float phase = (m_flyoverTime - delay) / 2.15f;
      const bool active = phase > 0.0f && phase < 1.0f;
      const float u = std::clamp(phase, 0.0f, 1.0f);
      const float eased = u * u * (3.0f - 2.0f * u);
      const float alpha = active ? std::sin(u * XM_PI) * 0.8f : 0.0f;
      const auto e = m_globeFragments[i];
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
        mr->isVisible = active; mr->color.w = alpha;
      }
      if (active) {
        if (auto *tr = ctx.world.Get<components::Transform>(e)) {
          const float originX = 422.0f + 210.0f * (i % 3);
          const float angle = static_cast<float>(i) * 2.399963f + u * 5.0f;
          const float swirl = 42.0f * std::sin(u * XM_PI) + 8.0f * (i % 4) * (1.0f - u);
          const float x = originX + (640.0f - originX) * eased + std::cos(angle) * swirl;
          const float y = 210.0f + 140.0f * eased + std::sin(angle) * swirl;
          XMStoreFloat3(&tr->position, screenPoint(x, y, 4.8f));
          tr->rotation = cameraTr->rotation;
          const float size = (0.045f + 0.015f * (i % 4)) * (1.0f - 0.45f * u);
          tr->scale = {size, size, size};
        }
      }
    }
    const bool flying = shotAge >= 0.0f && shotAge < 4.6f;
    const float ballFade = 1.0f - smooth(3.8f, 4.6f, shotAge);
    if (auto *ball = ctx.world.Get<components::MeshRenderer>(m_flyoverBall)) {
      ball->isVisible = flying;
    }
    if (flying) {
      if (auto *tr = ctx.world.Get<components::Transform>(m_flyoverBall)) {
        XMStoreFloat3(&tr->position, shotPoint(shotAge));
        const float scale = m_flyoverBallScale * ballFade;
        tr->scale = {scale, scale, scale};
        XMStoreFloat4(&tr->rotation, XMQuaternionRotationRollPitchYaw(shotAge * 8.0f, shotAge * 3.0f, 0.0f));
      }
    }
    for (size_t i = 0; i < m_flyoverTrail.size(); ++i) {
      const float age = shotAge - 0.05f * static_cast<float>(i + 1);
      const bool visible = flying && age >= 0.0f;
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_flyoverTrail[i])) {
        mr->isVisible = visible;
        mr->color.w = 0.6f * (1.0f - static_cast<float>(i) / m_flyoverTrail.size()) * ballFade;
      }
      if (visible) {
        if (auto *tr = ctx.world.Get<components::Transform>(m_flyoverTrail[i])) {
          const XMVECTOR a = shotPoint(age);
          const XMVECTOR b = shotPoint(std::max(0.0f, age - 0.05f));
          const XMVECTOR delta = XMVectorSubtract(a, b);
          XMFLOAT3 d;
          XMStoreFloat3(&d, delta);
          XMStoreFloat3(&tr->position, XMVectorScale(XMVectorAdd(a, b), 0.5f));
          const float length = XMVectorGetX(XMVector3Length(delta));
          const float yaw = std::atan2(d.x, d.z);
          const float pitch = -std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
          XMStoreFloat4(&tr->rotation, XMQuaternionRotationRollPitchYaw(pitch, yaw, 0.0f));
          const float size = 0.14f * (1.0f - static_cast<float>(i) / m_flyoverTrail.size()) * ballFade;
          tr->scale = {size, size, std::max(size, length * 1.3f)};
        }
      }
    }
  }
  const float pagesFade = 1.0f - smooth(8.4f, 9.6f, m_flyoverTime);
  for (int i = 0; i < 3; ++i) {
    const float start = 3.6f + i * 1.15f;
    const float opacity = smooth(start, start + 0.55f, m_flyoverTime) * pagesFade;
    const float impactAge = m_flyoverTime - (4.55f + i * 1.15f);
    const float spring = impactAge > 0.0f ?
        15.0f * std::exp(-impactAge * 4.0f) * std::sin(impactAge * 15.0f) : 0.0f;
    for (size_t j = 0; j < m_flyoverPages[i].size(); ++j) {
      if (auto *part = ctx.world.Get<components::UIText>(m_flyoverPages[i][j])) {
        part->opacity = opacity;
        part->y = m_flyoverPageY[i][j] + spring;
      }
    }
    if (cameraTr && camera) {
      const bool active = impactAge >= 0.0f && impactAge < 0.9f;
      const float fade = active ? (1.0f - smooth(0.15f, 0.9f, impactAge)) : 0.0f;
      const float centerX = 422.0f + i * 210.0f;
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_flyoverHalos[i])) {
        mr->isVisible = active; mr->color.w = fade * 0.8f;
      }
      if (auto *tr = ctx.world.Get<components::Transform>(m_flyoverHalos[i])) {
        XMStoreFloat3(&tr->position, screenPoint(centerX, 235.0f, 5.0f));
        tr->rotation = cameraTr->rotation;
        const float radius = 0.25f + std::max(impactAge, 0.0f) * 1.6f;
        tr->scale = {radius, radius, radius};
      }
      for (size_t j = 0; j < m_flyoverSparks[i].size(); ++j) {
        const auto e = m_flyoverSparks[i][j];
        if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
          mr->isVisible = active; mr->color.w = fade * (0.55f + 0.4f * (j % 3) / 2.0f);
        }
        if (active) {
          if (auto *tr = ctx.world.Get<components::Transform>(e)) {
            const float angle = static_cast<float>(j) * 2.399963f;
            const float speed = 55.0f + static_cast<float>(j % 5) * 20.0f;
            const float x = centerX + std::cos(angle) * speed * impactAge;
            const float y = 235.0f + std::sin(angle) * speed * impactAge + 45.0f * impactAge * impactAge;
            XMStoreFloat3(&tr->position, screenPoint(x, y, 4.9f));
            tr->rotation = cameraTr->rotation;
            const float size = (0.07f + 0.025f * (j % 3)) * fade;
            tr->scale = {size, size, size};
          }
        }
      }
    }
    if (i < 2) {
      if (auto *link = ctx.world.Get<components::UIText>(m_flyoverLinks[i])) {
        link->opacity = smooth(start + 0.7f, start + 1.15f, m_flyoverTime) * pagesFade;
        link->width = 66.0f * smooth(start + 0.7f, start + 1.15f, m_flyoverTime);
      }
    }
  }

  const float reveal = smooth(11.3f, 13.0f, m_flyoverTime);
  for (const auto e : m_flyoverTexts) {
    if (auto *ui = ctx.world.Get<components::UIText>(e)) ui->opacity = reveal;
  }
  for (const auto e : m_flyoverImages) {
    if (auto *ui = ctx.world.Get<components::UIImage>(e)) ui->opacity = reveal;
  }
  if (m_flyoverTime >= duration) {
    for (const auto e : m_flyoverButtons) {
      if (auto *button = ctx.world.Get<components::UIButton>(e)) button->visible = true;
    }
    gust.previous = gust.current;
    gust.current.z = 0.0f;
    ctx.world.SetGlobal(gust);
    ctx.input.SetMouseCursorVisible(true);
    m_state = TitleState::MainMenu;
  }
}

/**
 * @brief シーンの毎フレーム更新処理を行います。
*/
void TitleScene::OnUpdate(core::GameContext &ctx) {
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
      m_flyoverTime + m_postFlyoverTime);

  m_time += ctx.dt;

  auto *skybox = ctx.world.Get<components::Skybox>(m_skyboxEntity);
  if (skybox) {
    skybox->time = m_time;
  }

  auto *globeTr = ctx.world.Get<components::Transform>(m_globeEntity);
  if (globeTr) {
    XMVECTOR gq = XMQuaternionRotationRollPitchYaw(XMConvertToRadians(15.0f), m_time * 0.25f, 0.0f);
    XMStoreFloat4(&globeTr->rotation, gq);
  }

  // UIButton の状態をポーリングしてアクションを処理
  bool newGame = false;
  bool startDailyChallenge = false;
  bool startTutorial = false;
  bool exitGame = false;
  bool prevHoveredAny = false;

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
  if (m_state == TitleState::MainMenu && !newGame) {
    TryDebugCourseAutoStart(ctx);
  }
#endif

  if (m_state == TitleState::CourseSelect) {
    UpdateCourseSelect(ctx);
  } else if (!newGame) {
    // メインメニュー状態の更新
    ctx.world.Query<components::UIButton>().Each([&](ecs::Entity, components::UIButton &btn) {
    if (!btn.visible) return;

    bool isHovered = (btn.state == components::ButtonState::Hovered ||
                     btn.state == components::ButtonState::Pressed);

    // ホバー内入時にSE
    if (isHovered && !prevHoveredAny) {
      prevHoveredAny = true;
    }

    // ホバー状態に応じてリンクのテキスト色を変更
    if (btn.action == "wikipedia") {
      if (isHovered) {
        btn.textStyle.color = DirectX::XMFLOAT4{0.2f, 0.5f, 1.0f, 1.0f}; // ホバー時: 明るい青
      } else {
        btn.textStyle.color = DirectX::XMFLOAT4{0.4f, 0.6f, 0.9f, 1.0f}; // 通常時: 青
      }
    } else if (btn.noHintToggle) {
      btn.textStyle.color = DirectX::XMFLOAT4{0.95f, 0.95f, 0.95f, 1.0f};
    } else if (btn.action == "feedback") {
      // 他のボタンと逆: 通常時は金地に黒文字、ホバー時は暗い地に金文字
      if (isHovered && btn.state != components::ButtonState::Pressed) {
        btn.textStyle.color = DirectX::XMFLOAT4{1.0f, 0.88f, 0.45f, 1.0f}; // 金
      } else {
        btn.textStyle.color = DirectX::XMFLOAT4{0.05f, 0.05f, 0.05f, 1.0f}; // 黒
      }
    } else {
      // ホバー時は黒文字、通常時は白文字
      if (isHovered) {
        btn.textStyle.color = DirectX::XMFLOAT4{0.05f, 0.05f, 0.05f, 1.0f}; // 黒
      } else {
        btn.textStyle.color = DirectX::XMFLOAT4{0.95f, 0.95f, 0.95f, 1.0f}; // 白
      }
    }

    // クリック判定 (Pressed 状態の瞬間をトリガーとする)
    if (btn.state == components::ButtonState::Pressed && ctx.input.GetMouseButtonDown(0)) {
      if (m_startConnectionChecking && btn.action != "new_game") {
        return;
      }

      if (btn.action == "new_game") {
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
          auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity);
          if (ptxt) {
            ptxt->text = L"Connecting...\n\nWikiへの接続を確認中です";
          }
          m_popupTimer = 0.8f;
        } else {
          auto *ptxt = ctx.world.Get<components::UIText>(m_popupTextEntity);
          if (ptxt) {
            ptxt->text = L"Connecting...\n\nWikiへの接続を確認中です";
          }
          m_popupTimer = std::max(m_popupTimer, 0.8f);
        }
      } else if (btn.action == "oni_mode") {
        m_oniMode = !m_oniMode;
        btn.toggleOn = m_oniMode;
        if (ctx.audio)
          ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
      } else if (btn.action == "daily") {
        if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_hard.mp3", game::sound_volume::kUiHard);
        startDailyChallenge = true;
      } else if (btn.action == "tutorial") {
        if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
        startTutorial = true;
      } else if (btn.action == "course") {
        if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
        m_state = TitleState::CourseSelect;
        SetMainMenuVisible(ctx, false);
        SetCourseSelectVisible(ctx, true);
        m_focusIndex = 0;
      } else if (btn.action == "option") {
        if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
        ctx.sceneManager->PushScene(std::make_unique<SettingsScene>());
      } else if (btn.action == "ranking") {
        if constexpr (!core::kTrialBuild) {
          if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
          ctx.sceneManager->PushScene(std::make_unique<RankingScene>());
        }
      } else if (btn.action == "achievement") {
        if constexpr (!core::kTrialBuild) {
          if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
          ctx.sceneManager->PushScene(std::make_unique<AchievementScene>());
        }
      } else if (btn.action == "exit") {
        exitGame = true;
      } else if (btn.action == "wikipedia") {
        if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoftQuiet);
        ShellExecuteA(nullptr, "open", "https://ja.wikipedia.org/wiki/%E3%82%B4%E3%83%AB%E3%83%95",
                      nullptr, nullptr, SW_SHOW);
      } else if (btn.action == "feedback") {
        if (ctx.audio) ctx.audio->PlaySE(ctx, "se_shot_soft.mp3", game::sound_volume::kUiSoft);
        ShellExecuteA(nullptr, "open",
                      "https://docs.google.com/forms/d/e/1FAIpQLSfWLEiK-PTaRcCkLC96uWThzZsgaZfn1CZ2SCJgcKT41T3CIA/viewform",
                      nullptr, nullptr, SW_SHOW);
      }
    }
  });
  } // else (MainMenu)

  if (newGame) {
    StopIntroAudio(ctx);
    title_scene_detail::ResetStandardStartData(ctx, m_oniMode);
    auto loadingScene = std::make_unique<LoadingScene>([]() { return std::make_unique<WikiGolfScene>(false); });
    ctx.sceneManager->ChangeScene(std::move(loadingScene));
  }
  if (startDailyChallenge) {
    StopIntroAudio(ctx);
    title_scene_detail::ResetDailyChallengeStartData(ctx);
    auto loadingScene = std::make_unique<LoadingScene>(
        []() { return std::make_unique<WikiGolfScene>(false); });
    ctx.sceneManager->ChangeScene(std::move(loadingScene));
  }
  if (startTutorial) {
    StopIntroAudio(ctx);
    ctx.sceneManager->ChangeScene(std::make_unique<WikiGolfScene>(true));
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

} // namespace game::scenes
