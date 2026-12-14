/**
 * @file TitleCinematicDirector.cpp
 * @brief 経過時間と入力に応じて各オブジェクトを更新し、終了時にメニューの表示状態を設定する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../components/UIButton.h"
#include "../../components/UIImage.h"
#include "../../components/UIText.h"
#include "../../../core/ScreenConstants.h"
#include "../../../graphics/TextRenderer.h"
#include "../../../audio/AudioSystem.h"
#include "../../components/Camera.h"
#include "TitleCourseScenery.h"
#include "TitleFrameCapture.h"
#include "../../../core/Input.h"
#include "../../systems/PostProcessSystem.h"
#include "../../utils/SoundCues.h"
#include "../../components/Skybox.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::Initialize(core::GameContext &ctx,
                                        const TitleCinematicRefs &refs) {
  Shutdown(ctx);
  m_refs = refs;
  m_time = 0.0f;
  m_sceneClock = 0.0f;
  m_finished = false;
  m_clubTrailSamples.clear();
  m_approachLightSamples.clear();

  m_introCover = m_owner.Create(ctx.world);
  auto &cover = ctx.world.Add<components::UIText>(m_introCover);
  cover.style.bgColor = {0.0f, 0.0f, 0.0f, 1.0f};
  cover.fullScreenCover = true;
  cover.layer = 1000;

  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    renderer->isVisible = false;
  }
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    renderer->isVisible = false;
  }

  PrepareMenu(ctx);

  ConfigureArticles();
  m_motion.Build(ctx, m_refs.terrainLayout);
  CreateTeeAndBall(ctx);

  m_sceneryFoliageEntities.clear();
  ecs::Entity distantForest = 0;
  PopulateTitleCourseScenery(ctx, m_owner, m_refs.terrainLayout,
                             &m_sceneryFoliageEntities, &distantForest);
  bool prepareFlyover = !refs.startAtMenu;
#ifdef WIKIGOLF_DEBUG_TOOLS
  // 帰還後もデバッグ画面から導入のキーフレームを再生できる。
  prepareFlyover = true;
#endif
  if (prepareFlyover) {
    CreateGolfer(ctx);
    CreateArticlePages(ctx);
  }
  CreateRibbonsAndPond(ctx);
  CreateShardsAndParticles(ctx, prepareFlyover);
  auto biomeFoliage = m_sceneryFoliageEntities;
  if (distantForest) {
    biomeFoliage.push_back(distantForest);
  }
  m_biomes.Initialize(ctx, m_owner, m_refs.skyboxEntity, biomeFoliage,
                      m_refs.terrainLayout, m_refs.terrainEntity);
  CreateBirds(ctx);
  CreateLilyPads(ctx);
  CreateAzaleaPetals(ctx);
  CreateButterfliesAndLeaves(ctx);

  if (refs.startAtMenu) {
    SkipToEnd(ctx);
    return;
  }
  ctx.input.SetMouseCursorVisible(false);
#ifdef WIKIGOLF_DEBUG_TOOLS
  auto &capture = TitleFrameCapture::Instance();
  capture.BeginFlyoverTimeline();
  capture.RecordAudioEvent(0.0f, "bgm_title.mp3", 0.5f);
  capture.RecordAudioEvent(0.0f, "Assets/sounds/title_flyover_wind.mp3", 0.65f);
#endif
  Update(ctx, 0.0f);
  if (ctx.audio) {
    ctx.audio->PlayOneShotFile(ctx, "title_flyover_wind",
                               "Assets/sounds/title_flyover_wind.mp3", 0.65f);
  }
}

bool TitleCinematicDirector::Update(core::GameContext &ctx, float dt) {
  if (m_finished) {
    return true;
  }

  bool canSkip = m_time > 0.25f;
#ifdef WIKIGOLF_DEBUG_TOOLS
  canSkip = canSkip && !TitleFrameCapture::Instance().IsActive();
#endif
  if (canSkip) {
    const bool skipPressed =
        ctx.input.GetKeyDown(VK_SPACE) || ctx.input.GetKeyDown(VK_RETURN) ||
        ctx.input.GetKeyDown(VK_ESCAPE) || ctx.input.GetMouseButtonDown(0);
    if (skipPressed) {
      SkipToEnd(ctx);
      return true;
    }
  }

  const float previousTime = m_time - kLeadIn;
  m_time = std::min(m_time + dt, kDuration);
  m_sceneClock += dt;
#ifdef WIKIGOLF_DEBUG_TOOLS
  TitleFrameCapture::Instance().SetTimelineTime(m_time);
#endif
  ApplyFrame(ctx, previousTime, dt);

  if (m_time >= kDuration) {
    m_biomes.Reset(ctx);
    if (auto *globeRenderer =
            ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
      globeRenderer->articleOverlayUv = {0.0f, 0.0f, 0.0f, 0.0f};
    }
    ResetTitlePostProcess(ctx);
    UpdateMenuLayoutAndOpacity(ctx, kTimelineEnd, true);
    if (auto *gust = ctx.world.GetGlobal<components::TitleGrassGust>()) {
      gust->active = true;
      gust->current = {0.0f, 0.0f, 0.0f, 1.0f};
      gust->ballGust = {0.0f, 0.0f, 0.0f, 1.0f};
      gust->previous = gust->current;
      gust->previousBallGust = gust->ballGust;
    }
    ctx.input.SetMouseCursorVisible(true);
    m_finished = true;
    return true;
  }
  return false;
}

void TitleCinematicDirector::ApplyFrame(core::GameContext &ctx,
                                        float previousTime, float dt) {
  if (auto *cover = ctx.world.Get<components::UIText>(m_introCover)) {
    cover->opacity = 1.0f - Smooth(0.0f, 0.54f, m_time);
    cover->visible = cover->opacity > 0.0f;
  }
  const float t = m_time - kLeadIn;

  if (auto *skybox = ctx.world.Get<components::Skybox>(m_refs.skyboxEntity)) {
    skybox->time = m_sceneClock;
  }

  UpdateCamera(ctx, t);
  UpdateGolfer(ctx, t, dt);
  UpdateBirds(ctx, m_sceneClock, t);
  UpdateLilyPads(ctx, m_sceneClock, t);
  UpdateAzaleaPetals(ctx, m_sceneClock, t);

  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 cameraEye = CameraPosition(cameraTransform);
  m_biomes.Update(ctx, t, cameraEye, CameraRotation(cameraTransform));
  UpdateButterfliesAndLeaves(ctx, m_sceneClock, t, cameraEye, false);
  UpdateSceneryShockwave(ctx, t, false);
  const ShotState shot = UpdateShotBall(ctx, t);
  UpdateTrails(ctx, t, cameraEye);
  UpdateArticleBurst(ctx, t);
  UpdateArticleShell(ctx, t);
  UpdateGlobeNodesAndEdges(ctx, t, cameraEye);

  UpdateArticlePages(ctx, previousTime, t, dt);
  UpdateParticles(ctx, previousTime, t, dt, cameraEye, shot);

  UpdatePostProcess(ctx, t);
  UpdateAudioCues(ctx, previousTime, t);

  UpdateGlobeReveal(ctx, t);

  XMFLOAT3 cameraForward{0.0f, 0.0f, 1.0f};
  if (cameraTransform) {
    XMStoreFloat3(&cameraForward,
                  XMVector3Rotate(XMLoadFloat3(&cameraForward),
                                  XMLoadFloat4(&cameraTransform->rotation)));
    cameraForward.y = 0.0f;
  }
  const float fwdLen = std::sqrt(cameraForward.x * cameraForward.x +
                                 cameraForward.z * cameraForward.z);
  if (fwdLen > 1.0e-4f) {
    cameraForward.x /= fwdLen;
    cameraForward.z /= fwdLen;
  } else {
    cameraForward = {0.0f, 0.0f, 1.0f};
  }
  UpdateGrassWindAndImpulses(ctx, previousTime, t, dt, cameraEye, cameraForward,
                             shot.position, shot.active);

  if (auto *shadowFocusTransform =
          ctx.world.Get<components::Transform>(m_refs.shadowFocusEntity)) {
    const float focusMix = Smooth(11.0f, 13.5f, t);
    XMFLOAT3 trackFocus;
    if (shot.active) {
      trackFocus = shot.position;
    } else {
      trackFocus = m_motion.LookTarget(t);
    }

    shadowFocusTransform->position = {
        trackFocus.x + (0.0f - trackFocus.x) * focusMix,
        trackFocus.y + (2.70f - trackFocus.y) * focusMix,
        trackFocus.z + (0.0f - trackFocus.z) * focusMix};
  }

  UpdateMenuLayoutAndOpacity(ctx, t - kUiDelay, false);
}

void TitleCinematicDirector::UpdateCamera(core::GameContext &ctx, float t) {
  const auto pose = m_motion.EvaluateCamera(ctx, t);
  const XMVECTOR eye = XMLoadFloat3(&pose.eye);
  const XMVECTOR forward = XMLoadFloat3(&pose.forward);
  m_approachLightPos = pose.guide;
  if (auto *transform =
          ctx.world.Get<components::Transform>(m_refs.cameraEntity)) {
    XMStoreFloat3(&transform->position, eye);
    const auto view = XMMatrixLookToLH(eye, forward, XMVectorSet(0, 1, 0, 0));
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationMatrix(XMMatrixInverse(nullptr, view)));
  }

  if (auto *cam = ctx.world.Get<components::Camera>(m_refs.cameraEntity)) {
    const float fov = 64.0f + 4.0f * Smooth(-4.0f, -1.0f, t) -
                      15.0f * Smooth(1.00f, 3.95f, t) +
                      10.0f * Smooth(4.05f, 6.25f, t) -
                      18.0f * Smooth(9.60f, 14.85f, t);
    cam->fov = XMConvertToRadians(fov);
  }
}

void TitleCinematicDirector::UpdateAudioCues(core::GameContext &ctx,
                                             float previousTime, float t) {
  const auto fire = [&](float cueTime, const char *file, float volume) {
    if (previousTime < cueTime && t >= cueTime) {
      if (ctx.audio) {
        ctx.audio->PlaySE(ctx, file, volume);
      }
#ifdef WIKIGOLF_DEBUG_TOOLS
      TitleFrameCapture::Instance().RecordAudioEvent(t + kLeadIn, file, volume);
#endif
    }
  };
  fire(3.55f, "se_shot_charge.mp3", game::sound_volume::kShotChargeStart);
  fire(kShotImpactTime, "se_shot_hard.mp3", game::sound_volume::kShotHardHit);
  fire(kShotImpactTime, "se_judge_perfect.mp3",
       game::sound_volume::kTargetReached);
  fire(m_pages[0].typeEnd, "se_shot_soft.mp3", 0.22f);
  fire(5.80f, "se_warp.mp3", game::sound_volume::kWarp);
  fire(6.22f, "se_judge_nice.mp3", 0.32f);
  fire(kWaterSkip1Time, "se_Fairway.mp3", game::sound_volume::kTerrainLanding);
  fire(kWaterSkip2Time, "se_Green.mp3",
       game::sound_volume::kTerrainLanding * 0.9f);
  fire(m_pages[1].typeEnd, "se_shot_soft.mp3", 0.22f);
  fire(8.65f, "se_warp.mp3", game::sound_volume::kWarp);
  fire(9.07f, "se_judge_great.mp3", 0.36f);
  fire(m_pages[2].typeEnd, "se_shot_soft.mp3", 0.22f);
  fire(10.60f, "se_warp.mp3", game::sound_volume::kWarp);
  fire(12.60f, "se_shot_charge.mp3", 0.42f);
  fire(kGlobeAppearTime + 0.1f, "se_cupin.mp3", game::sound_volume::kCupIn);
  fire(kGlobeAppearTime + 0.25f, "se_holeInOne.mp3",
       game::sound_volume::kCupIn);
}

void TitleCinematicDirector::SkipToEnd(core::GameContext &ctx) {
  if (m_finished) {
    return;
  }
  m_skipped = true;
  m_time = kDuration;
  m_biomes.Reset(ctx);
  if (auto *cover = ctx.world.Get<components::UIText>(m_introCover)) {
    cover->visible = false;
  }
  HideIntroEffects(ctx);
#ifdef WIKIGOLF_DEBUG_TOOLS
  TitleFrameCapture::Instance().SetTimelineTime(m_time);
#endif

  UpdateCamera(ctx, kTimelineEnd);
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    globe->scale = {3.42f, 3.42f, 3.42f};
  }
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    renderer->isVisible = true;
    renderer->articleOverlayUv = {0.0f, 0.0f, 0.0f, 0.0f};
  }
  if (auto *tee = ctx.world.Get<components::Transform>(m_refs.teeLoEntity)) {
    tee->position = {0.0f, 0.5f, 0.0f};
  }
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    renderer->isVisible = true;
  }
  if (auto *shadowFocusTransform =
          ctx.world.Get<components::Transform>(m_refs.shadowFocusEntity)) {
    shadowFocusTransform->position = {0.0f, 2.70f, 0.0f};
  }
  if (auto *gust = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust->active = true;
    gust->current = {0.0f, 0.0f, 0.0f, 1.0f};
    gust->ballGust = {0.0f, 0.0f, 0.0f, 1.0f};
    gust->previous = gust->current;
    gust->previousBallGust = gust->ballGust;
  }

  UpdateBirds(ctx, m_sceneClock, kTimelineEnd);
  UpdateLilyPads(ctx, m_sceneClock, kTimelineEnd);
  UpdateAzaleaPetals(ctx, m_sceneClock, kTimelineEnd);
  const auto *endCameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 endCamPos = CameraPosition(endCameraTransform);
  const XMFLOAT4 endCamRot = CameraRotation(endCameraTransform);
  UpdateButterfliesAndLeaves(ctx, m_sceneClock, kTimelineEnd, endCamPos, true);
  UpdateSceneryShockwave(ctx, kTimelineEnd, true);
  UpdateSunShafts(ctx, kTimelineEnd, endCamPos, true);
  UpdateLensFlares(ctx, endCamPos, endCamRot, kTimelineEnd, true);
  ResetTitlePostProcess(ctx);
  UpdateMenuLayoutAndOpacity(ctx, kTimelineEnd, true);
  ctx.input.SetMouseCursorVisible(true);
  m_finished = true;
}

void TitleCinematicDirector::HideIntroEffects(core::GameContext &ctx) {
  const auto hide = [&](ecs::Entity entity) {
    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(entity)) {
      renderer->isVisible = false;
    }
  };
  const auto hideAll = [&](const auto &entities) {
    for (auto entity : entities) {
      hide(entity);
    }
  };
  const auto hideStrips = [&](const auto &strips) {
    for (const auto &strip : strips) {
      hide(strip.entity);
    }
  };
  hide(m_globeEdges.entity);
  hideAll(m_globeNodes);
  hideAll(m_extraArticles);
  hideAll(m_articleBurst);
  hideAll(m_flyoverMist);
  hideStrips(m_linkImpactRings);
  hideStrips(m_portalRings);
  hideStrips(m_orbitWake);
  hideStrips(m_speedLines);
  for (auto &page : m_pages) {
    page.mesh.ResetCloth();
    page.impactTriggered = false;
    hide(page.entity);
    hide(page.searchBarEntity);
    hide(page.previewEntity);
  }
  for (auto &shard : m_shards) {
    shard.active = false;
    hide(shard.entity);
  }
  m_clubTrailSamples.clear();
  m_approachLightSamples.clear();
  for (const auto e :
       {m_shotBallEntity, m_shotTeeEntity, m_golferEntity, m_ballRibbon.entity,
        m_approachLightTrail.entity, m_approachGlow, m_clubRibbon.entity,
        m_impactShockRing.entity, m_meadowShockRing.entity,
        m_birthSunburstEntity, m_ballGlintEntity, m_shotImpactFlash,
        m_ballBirthHalo}) {
    hide(e);
  }
  hideStrips(m_linkArches);
  hideStrips(m_windRibbons);
  hideStrips(m_orbitalRings);
  hideStrips(m_waterCrowns);
  hideAll(m_teeMarkers);
  hideAll(m_lensFlares);
  hideAll(m_sunShafts);
  hideAll(m_grassParticles);
  hideAll(m_divotParticles);
  hideAll(m_shotImpactStreaks);
  hideAll(m_motes);
  hideAll(m_waterDrops);
  hideAll(m_archPulses);
  hideAll(m_waterRings);
  hideAll(m_cupRings);
  for (const auto &burst : m_bursts) {
    hide(burst.halo);
    hideAll(burst.sparks);
  }
}

void TitleCinematicDirector::Shutdown(core::GameContext &ctx) {
  m_biomes.Reset(ctx);
  components::TitleGrassGust off{};
  off.active = false;
  ctx.world.SetGlobal(off);
  if (ctx.postProcess) {
    ctx.postProcess->ResetToDefaults();
  }
  m_owner.DestroyAll(ctx.world);
  for (auto mesh : m_dynamicMeshes) {
    ctx.resource.ReleaseDynamicMesh(mesh);
  }
  m_dynamicMeshes.clear();
  m_introCover = 0;
  m_globeEdges.entity = 0;
  m_globeNodes.fill(0);
  m_flyoverMist.fill(0);
  m_extraArticles.fill(0);
  m_articleBurst.fill(0);
  m_clubTrailSamples.clear();
  m_approachLightSamples.clear();
  m_teeMarkers.fill(0);
  m_birthSunburstEntity = 0;
  m_sunShafts.fill(0);
  m_lensFlares.fill(0);
  m_ballGlintEntity = 0;
  m_ballBirthHalo = 0;
  m_approachGlow = 0;
  m_shards.clear();
  m_grassParticles.clear();
  m_divotParticles.clear();
  m_motes.clear();
  m_waterDrops.clear();
  m_archPulses.clear();
  m_waterRings.fill(0);
  m_cupRings.fill(0);
  for (auto &bird : m_birds) {
    bird.entity = 0;
    bird.mesh = resources::MeshHandle{};
    bird.vertices.clear();
  }
  for (auto &pad : m_lilyPads) {
    pad.entity = 0;
  }
  m_azaleaPetals.fill(0);
  for (auto &bf : m_butterflies) {
    bf.entity = 0;
    bf.mesh = resources::MeshHandle{};
    bf.vertices.clear();
  }
  m_driftingLeaves.fill(0);
  m_sceneryFoliageEntities.clear();
  m_titleLetters.clear();
  m_animTexts.clear();
  m_animImages.clear();
  m_animButtons.clear();
  m_finished = false;
  m_clubTrailSamples.clear();
}

} // namespace game::scenes::title_cinematic
