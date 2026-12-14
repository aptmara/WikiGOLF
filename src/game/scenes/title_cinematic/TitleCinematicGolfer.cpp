/**
 * @file TitleCinematicGolfer.cpp
 * @brief ティーと打球の表示、ゴルファーのスイング。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "TitleCourseScenery.h"
#include "../../../core/Logger.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::CreateTeeAndBall(core::GameContext &ctx) {
  const float teeX = m_refs.terrainLayout.teePositionXZ.x;
  const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float teeGroundY = SampleGroundY(ctx, teeX, teeZ);
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  m_shotTeeEntity = m_owner.Create(ctx.world);
  auto &teeTransform = ctx.world.Add<components::Transform>(m_shotTeeEntity);
  teeTransform.position = {teeX, teeGroundY + 0.062f, teeZ};
  teeTransform.scale = {0.13f, 0.22f, 0.13f};
  auto &teeRenderer = ctx.world.Add<components::MeshRenderer>(m_shotTeeEntity);
  teeRenderer.mesh = GetOrCreateHeroTeeMesh(ctx);
  teeRenderer.shader = sceneryShader;
  teeRenderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
  teeRenderer.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
  teeRenderer.castShadow = true;
  teeRenderer.isVisible = true;

  m_shotBallEntity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(m_shotBallEntity);
  auto &ballRenderer =
      ctx.world.Add<components::MeshRenderer>(m_shotBallEntity);
  ballRenderer.mesh = ctx.resource.LoadMesh("Assets/models/golfball.glb");
  ballRenderer.shader = ctx.resource.LoadShader(
      "TitleReflective", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleReflectivePS.hlsl");
  ballRenderer.normalMapSRV =
      ctx.resource.LoadTextureSRV("Assets/models/golfball_n.png");
  ballRenderer.hasNormalMap = static_cast<bool>(ballRenderer.normalMapSRV);
  ballRenderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
  ballRenderer.isVisible = true;
  if (const auto *mesh = ctx.resource.GetMesh(ballRenderer.mesh)) {
    m_shotBallScale = 0.12f / std::max(mesh->GetBounds().Radius, 0.0001f);
  }

  const float faceYaw = std::atan2(kFirstLink.x - teeX, kFirstLink.z - teeZ);
  auto sphereMesh = ctx.resource.LoadMesh("builtin/sphere");
  auto cylMesh = ctx.resource.LoadMesh("builtin/cylinder");
  for (int m = 0; m < 2; ++m) {
    float sideX;
    if (m == 0) {
      sideX = -1.15f;
    } else {
      sideX = 1.15f;
    }
    const XMVECTOR localM = XMVectorSet(sideX, 0.0f, -0.35f, 0.0f);
    XMFLOAT3 worldM{};
    XMStoreFloat3(&worldM,
                  XMVector3Transform(localM, XMMatrixRotationY(faceYaw)));
    const float mx = teeX + worldM.x;
    const float mz = teeZ + worldM.z;
    const float my = SampleGroundY(ctx, mx, mz);

    const auto peg = m_owner.Create(ctx.world);
    auto &pegTransform = ctx.world.Add<components::Transform>(peg);
    pegTransform.position = {mx, my + 0.08f, mz};
    pegTransform.scale = {0.025f, 0.16f, 0.025f};
    auto &pegRenderer = ctx.world.Add<components::MeshRenderer>(peg);
    pegRenderer.mesh = cylMesh;
    pegRenderer.shader = sceneryShader;
    pegRenderer.color = {0.88f, 0.72f, 0.26f, 1.0f};
    pegRenderer.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
    pegRenderer.castShadow = true;
    pegRenderer.isVisible = true;
    m_teeMarkers[m * 2] = peg;

    const auto head = m_owner.Create(ctx.world);
    auto &headTransform = ctx.world.Add<components::Transform>(head);
    headTransform.position = {mx, my + 0.19f, mz};
    headTransform.scale = {0.10f, 0.10f, 0.10f};
    auto &headRenderer = ctx.world.Add<components::MeshRenderer>(head);
    headRenderer.mesh = sphereMesh;
    headRenderer.shader = sceneryShader;
    headRenderer.color = {0.98f, 0.97f, 0.93f, 1.0f};
    headRenderer.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
    headRenderer.castShadow = true;
    headRenderer.isVisible = true;
    m_teeMarkers[m * 2 + 1] = head;
  }
}

void TitleCinematicDirector::CreateGolfer(core::GameContext &ctx) {
  const float teeX = m_refs.terrainLayout.teePositionXZ.x;
  const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float dx = m_pages[0].hitWorldPos.x - teeX;
  const float dz = m_pages[0].hitWorldPos.z - teeZ;
  const float facingYaw = std::atan2(dx, dz);

  const XMVECTOR localOffset = XMVectorSet(-0.9f, 0.0f, -0.4f, 0.0f);
  const XMVECTOR worldOffset =
      XMVector3Transform(localOffset, XMMatrixRotationY(facingYaw));
  XMFLOAT3 offset{};
  XMStoreFloat3(&offset, worldOffset);

  m_golferPos = {teeX + offset.x, 0.0f, teeZ + offset.z};
  m_golferPos.y = SampleGroundY(ctx, m_golferPos.x, m_golferPos.z);
  m_golferYaw = facingYaw + XMConvertToRadians(90.0f);

  m_golferEntity = m_owner.Create(ctx.world);
  auto &transform = ctx.world.Add<components::Transform>(m_golferEntity);
  transform.position = m_golferPos;
  transform.scale = {10.0f, 10.0f, 10.0f};
  XMStoreFloat4(&transform.rotation, XMQuaternionRotationRollPitchYaw(
                                         0.0f, m_golferYaw + XM_PI, 0.0f));

  auto &renderer = ctx.world.Add<components::MeshRenderer>(m_golferEntity);
  renderer.shader = ctx.resource.LoadShader(
      "Basic", L"Assets/shaders/BasicVS.hlsl", L"Assets/shaders/BasicPS.hlsl");
  renderer.hasTexture = false;
  renderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
  renderer.boundsScale = 6.0f;
  renderer.isVisible = true;

  m_golferValid =
      m_golferModel.LoadFromFile("Assets/models/G01_Robot_Golfer_Phases.glb");
  if (m_golferValid) {
    m_golferScratch = m_golferModel.GetBindPoseVertices();
    m_golferMesh = ctx.resource.CreateDynamicSkinnedMesh(
        m_golferScratch, m_golferModel.GetIndices());
    m_dynamicMeshes.push_back(m_golferMesh);
    renderer.mesh = m_golferMesh;
  } else {
    renderer.mesh = ctx.resource.LoadMesh("Assets/models/golf_club.glb");
    transform.scale = {0.5f, 0.5f, 0.5f};
  }
}

void TitleCinematicDirector::UpdateGolfer(core::GameContext &ctx, float t,
                                          float dt) {
  auto *renderer = ctx.world.Get<components::MeshRenderer>(m_golferEntity);
  auto *clubRenderer =
      ctx.world.Get<components::MeshRenderer>(m_clubRibbon.entity);
  if (!renderer) {
    return;
  }
  const bool visible = t < 9.5f;
  renderer->isVisible = visible;
  if (!visible) {
    if (clubRenderer) {
      clubRenderer->isVisible = false;
    }
    return;
  }

  const float fade = 1.0f - Smooth(6.2f, 8.8f, t);
  renderer->color.w = fade;

  if (!m_golferValid) {
    if (clubRenderer) {
      clubRenderer->isVisible = false;
    }
    return;
  }

  const char *clipName = "Address";
  float clipTime = t;
  if (t < 2.20f) {
    if (!m_golferModel.FindClip(clipName)) {
      clipName = "Idle";
    }
  } else if (t >= 2.20f && t < 3.45f) {
    clipName = "FullSwing_Charge";
    clipTime = t - 2.20f;
  } else if (t >= 3.45f && t < 3.65f) {
    clipName = "FullSwing_Hold";
    clipTime = t - 3.45f;
  } else if (t >= 3.65f && t < 5.35f) {
    clipName = "FullSwing_Hit";
    clipTime = t - 3.65f;
  } else {
    clipName = "Idle";
    clipTime = t - 5.35f;
  }

  const graphics::AnimationClip *clip = m_golferModel.FindClip(clipName);
  if (clip && clip->duration > 0.0f) {
    clipTime = std::clamp(clipTime, 0.0f, clip->duration);
  }
  m_golferModel.ComputePose(clip, clipTime, m_golferScratch);
  if (auto *mesh = ctx.resource.GetMesh(m_golferMesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), m_golferScratch);
  }

  if (t >= 3.65f && t <= 4.75f) {
    if (const auto *golferTransform =
            ctx.world.Get<components::Transform>(m_golferEntity)) {
      XMFLOAT3 localClub{}, localHand{};
      if (m_golferModel.ComputeBoneVertexCentroid("Club", m_golferScratch,
                                                  localClub)) {
        XMFLOAT3 localTip = localClub;
        if (m_golferModel.ComputeBoneVertexCentroid("Hand_R", m_golferScratch,
                                                    localHand)) {
          localTip = {localClub.x + (localClub.x - localHand.x) * 0.88f,
                      localClub.y + (localClub.y - localHand.y) * 0.88f,
                      localClub.z + (localClub.z - localHand.z) * 0.88f};
        }
        const XMVECTOR worldTip = XMVector3TransformCoord(
            XMLoadFloat3(&localTip), golferTransform->GetWorldMatrix());
        XMFLOAT3 tipPos{};
        XMStoreFloat3(&tipPos, worldTip);
        m_clubTrailSamples.emplace_back(t, tipPos);
      }
    }
    const float minTime = t - 0.30f;
    m_clubTrailSamples.erase(
        std::remove_if(m_clubTrailSamples.begin(), m_clubTrailSamples.end(),
                       [minTime](const auto &s) { return s.first < minTime; }),
        m_clubTrailSamples.end());
  } else if (t > 4.75f) {
    m_clubTrailSamples.clear();
  }

  if (clubRenderer) {
    const float trailAlpha =
        Smooth(3.68f, 3.82f, t) * (1.0f - Smooth(4.36f, 4.72f, t));
    clubRenderer->isVisible = trailAlpha > 0.01f && t >= 3.68f && t <= 4.72f &&
                              m_clubTrailSamples.size() >= 2;
    if (clubRenderer->isVisible) {
      const auto *cameraTransform =
          ctx.world.Get<components::Transform>(m_refs.cameraEntity);
      const XMFLOAT3 cameraEye = CameraPosition(cameraTransform);
      const size_t nOut = m_clubRibbon.segmentCount + 1;
      const size_t m = m_clubTrailSamples.size();
      std::vector<XMFLOAT3> points;
      points.reserve(nOut);
      for (size_t i = 0; i < nOut; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(nOut - 1);
        const float f = (1.0f - u) * static_cast<float>(m - 1);
        const size_t i0 = std::min(static_cast<size_t>(f), m - 1);
        const size_t i1 = std::min(i0 + 1, m - 1);
        const float frac = f - static_cast<float>(i0);
        const auto &a = m_clubTrailSamples[i0].second;
        const auto &b = m_clubTrailSamples[i1].second;
        points.push_back({a.x + (b.x - a.x) * frac, a.y + (b.y - a.y) * frac,
                          a.z + (b.z - a.z) * frac});
      }
      UpdateRibbonGeometry(ctx, m_clubRibbon, points, cameraEye, 0.14f, 0.015f,
                           {1.25f, 1.38f, 1.55f, trailAlpha * 0.85f},
                           {1.18f, 1.02f, 0.55f, 0.0f});
    }
  }
  (void)dt;
}

TitleCinematicDirector::ShotState
TitleCinematicDirector::UpdateShotBall(core::GameContext &ctx, float t) {
  ShotState shot{};
  shot.active = t >= kShotImpactTime && t <= 13.26f;
  if (auto *pondRenderer =
          ctx.world.Get<components::MeshRenderer>(m_pondEntity)) {
    pondRenderer->color.x =
        Smooth(5.80f, 6.60f, t) * (1.0f - Smooth(8.40f, 9.15f, t));
    float skip1Age;
    if (t >= kWaterSkip1Time) {
      skip1Age = (t - kWaterSkip1Time);
    } else {
      skip1Age = -1.0f;
    }

    float skip2Age;
    if (t >= kWaterSkip2Time) {
      skip2Age = (t - kWaterSkip2Time);
    } else {
      skip2Age = -1.0f;
    }

    pondRenderer->articleOverlayUv = {0.65f, -27.7f, skip1Age, skip2Age};
    pondRenderer->customFlags = {1.68f, -24.5f, 0.0f, 0.0f};
  }
  if (auto *teeRenderer =
          ctx.world.Get<components::MeshRenderer>(m_shotTeeEntity)) {
    teeRenderer->isVisible = t < 9.5f;
    teeRenderer->color.w = 1.0f - Smooth(6.5f, 9.0f, t);
  }
  for (const auto e : m_teeMarkers) {
    if (auto *markerRenderer = ctx.world.Get<components::MeshRenderer>(e)) {
      markerRenderer->isVisible = t < 9.5f;
      markerRenderer->color.w = 1.0f - Smooth(6.5f, 9.0f, t);
    }
  }

  shot.position = m_approachLightPos;
  shot.velocity = {0.0f, 0.0f, 0.0f};
  if (t >= kShotImpactTime) {
    const auto ballSample = m_motion.EvaluateShot(std::min(t, 13.25f));
    shot.position = ballSample.position;
    if (shot.active) {
      shot.velocity = ballSample.tangent;
    }
  }

  if (auto *ballRenderer =
          ctx.world.Get<components::MeshRenderer>(m_shotBallEntity)) {
    const bool showBall = t > 3.25f && t <= 13.32f;
    ballRenderer->isVisible = showBall;
    const float fade = 1.0f - Smooth(13.18f, 13.32f, t);
    ballRenderer->color = {1.0f, 1.0f, 1.0f, fade};
  }
  if (auto *ballTransform =
          ctx.world.Get<components::Transform>(m_shotBallEntity)) {
    ballTransform->position = shot.position;
    const float scaleMult = 0.78f - 0.22f * Smooth(1.0f, 2.80f, t) +
                            0.48f * Smooth(4.22f, 4.95f, t);
    const float birth = Smooth(3.25f, 3.75f, t);
    const float bs = m_shotBallScale * scaleMult * birth;
    ballTransform->scale = {bs, bs, bs};
    const float spin = std::max(0.0f, t - kShotImpactTime);
    XMStoreFloat4(
        &ballTransform->rotation,
        XMQuaternionRotationRollPitchYaw(spin * 14.0f, spin * 5.0f, 0.0f));
  }

  return shot;
}

} // namespace game::scenes::title_cinematic
