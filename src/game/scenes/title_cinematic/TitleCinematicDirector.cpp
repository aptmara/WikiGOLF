/**
 * @file TitleCinematicDirector.cpp
 * @brief TitleCinematicDirector の実装
 */

#include "TitleCinematicDirector.h"
#include "TitleCourseScenery.h"
#include "TitleFrameCapture.h"
#include "../../../audio/AudioSystem.h"
#include "../../../core/GameContext.h"
#include "../../../core/Input.h"
#include "../../../core/Logger.h"
#include "../../../ecs/World.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../components/Camera.h"
#include "../../components/GrassField.h"
#include "../../components/MeshRenderer.h"
#include "../../components/Skybox.h"
#include "../../components/Transform.h"
#include "../../components/UIButton.h"
#include "../../components/UIImage.h"
#include "../../components/UIText.h"
#include "../../components/WikiComponents.h"
#include "../../systems/GrassFieldBuilder.h"
#include "../../systems/GrassFieldRenderer.h"
#include "../../systems/ParticleShapes.h"
#include "../../systems/PostProcessSystem.h"
#include "../../utils/SoundCues.h"
#include <algorithm>
#include <cmath>

namespace game::scenes::title_cinematic {
namespace {

using namespace DirectX;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kShotImpactTime = 4.15f;
constexpr float kWaterSkip1Time = 6.82f;
constexpr float kWaterSkip2Time = 7.46f;
constexpr float kGlobeAppearTime = 13.30f;

float Smooth(float a, float b, float value) {
  const float t = std::clamp((value - a) / std::max(b - a, 1.0e-4f), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float SampleGroundY(core::GameContext &ctx, float x, float z) {
  if (const auto *source = ctx.world.GetGlobal<components::GrassFieldSource>();
      source && source->data) {
    return game::systems::SampleGrassFieldHeight(*source->data, x, z);
  }
  return 0.0f;
}

float PathCenterX(float z, float teeX, float teeZ) {
  return teeX + 2.4f * std::sin((z - teeZ) * 0.14f);
}

} // namespace

TitleCinematicDirector::RibbonStrip TitleCinematicDirector::CreateRibbonStrip(
    core::GameContext &ctx, size_t segmentCount,
    resources::ShaderHandle shader) {
  RibbonStrip ribbon;
  ribbon.segmentCount = segmentCount;
  const size_t vertCount = (segmentCount + 1) * 2;
  ribbon.vertices.resize(vertCount);
  for (size_t i = 0; i <= segmentCount; ++i) {
    const float v = static_cast<float>(i) / static_cast<float>(segmentCount);
    const float spread = (i == 0) ? -45.0f : ((i == segmentCount) ? 45.0f : 0.0f);
    ribbon.vertices[i * 2 + 0].position = {spread, spread * 0.4f, spread};
    ribbon.vertices[i * 2 + 1].position = {spread, spread * 0.4f, spread};
    ribbon.vertices[i * 2 + 0].texCoord = {0.0f, v};
    ribbon.vertices[i * 2 + 1].texCoord = {1.0f, v};
    ribbon.vertices[i * 2 + 0].normal = {0.0f, 1.0f, 0.0f};
    ribbon.vertices[i * 2 + 1].normal = {0.0f, 1.0f, 0.0f};
  }
  std::vector<uint32_t> indices;
  indices.reserve(segmentCount * 6);
  for (size_t i = 0; i < segmentCount; ++i) {
    const uint32_t a = static_cast<uint32_t>(i * 2);
    const uint32_t b = a + 1u;
    const uint32_t c = a + 2u;
    const uint32_t d = a + 3u;
    indices.push_back(a);
    indices.push_back(c);
    indices.push_back(b);
    indices.push_back(b);
    indices.push_back(c);
    indices.push_back(d);
  }
  ribbon.mesh = ctx.resource.CreateDynamicSkinnedMesh(ribbon.vertices, indices);
  ribbon.entity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(ribbon.entity);
  auto &mr = ctx.world.Add<components::MeshRenderer>(ribbon.entity);
  mr.mesh = ribbon.mesh;
  mr.shader = shader;
  mr.isTransparent = true;
  mr.blendMode = components::BlendMode::Add;
  mr.twoSided = true;
  mr.boundsScale = 60.0f;
  mr.keepsVisibleAtDistance = true;
  mr.isVisible = false;
  return ribbon;
}

void TitleCinematicDirector::Initialize(core::GameContext &ctx,
                                        const TitleCinematicRefs &refs) {
  Shutdown(ctx);
  m_refs = refs;
  m_time = 0.0f;
  m_sceneClock = 0.0f;
  m_finished = false;
  m_clubTrailSamples.clear();

  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    mr->isVisible = false;
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    mr->isVisible = false;
  }
  ApplyUiReveal(ctx, 0.0f);
  for (const auto e : m_refs.menuButtons) {
    if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
      btn->visible = false;
    }
  }

  BuildTimelines(ctx);
  PopulateTitleCourseScenery(ctx, m_owner, m_refs.terrainLayout);
  CreateGolfer(ctx);
  CreateArticlePages(ctx);
  CreateRibbonsAndPond(ctx);
  CreateShardsAndParticles(ctx);
  CreateBirds(ctx);
  CreateLilyPads(ctx);
  CreateAzaleaPetals(ctx);

  ctx.input.SetMouseCursorVisible(false);
  auto &capture = TitleFrameCapture::Instance();
  capture.BeginFlyoverTimeline();
  capture.RecordAudioEvent(0.0f, "bgm_title.mp3", 0.5f);
  capture.RecordAudioEvent(0.0f, "Assets/sounds/title_flyover_wind.mp3", 0.65f);

  Update(ctx, 0.0f);
  if (ctx.audio) {
    ctx.audio->PlayOneShotFile(ctx, "title_flyover_wind",
                               "Assets/sounds/title_flyover_wind.mp3", 0.65f);
  }
}

void TitleCinematicDirector::BuildTimelines(core::GameContext &ctx) {
  const float teeX = m_refs.terrainLayout.teePositionXZ.x;
  const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float teeGroundY = SampleGroundY(ctx, teeX, teeZ);
  const XMFLOAT3 ballTeePos{teeX, teeGroundY + 0.24f, teeZ};

  const XMFLOAT3 hit0{-0.4f, 2.95f, -30.6f};
  const XMFLOAT3 skip1Pos{0.65f, m_refs.terrainLayout.pondWaterLevelY + 0.07f,
                          -27.7f};
  const XMFLOAT3 skip2Pos{1.68f, m_refs.terrainLayout.pondWaterLevelY + 0.07f,
                          -24.5f};
  const XMFLOAT3 hit1{2.6f, 3.45f, -19.8f};
  const XMFLOAT3 hit2{0.2f, 4.55f, -10.2f};
  const XMFLOAT3 globeCenter{0.0f, 2.70f, 0.0f};

  m_pages[0].hitWorldPos = hit0;
  m_pages[0].hitTime = 5.80f;
  m_pages[0].width = 4.4f;
  m_pages[0].height = 5.5f;
  m_pages[0].yaw = -0.32f;
  m_pages[0].flipDirection = 1.0f;
  m_pages[0].appearStart = -1.0f;
  m_pages[0].appearDuration = 1.0f;
  m_pages[0].impactTriggered = false;

  m_pages[1].hitWorldPos = hit1;
  m_pages[1].hitTime = 8.65f;
  m_pages[1].width = 5.0f;
  m_pages[1].height = 6.25f;
  m_pages[1].yaw = 0.28f;
  m_pages[1].flipDirection = -1.0f;
  m_pages[1].appearStart = 6.20f;
  m_pages[1].appearDuration = 0.95f;
  m_pages[1].impactTriggered = false;

  m_pages[2].hitWorldPos = hit2;
  m_pages[2].hitTime = 10.60f;
  m_pages[2].width = 5.4f;
  m_pages[2].height = 6.75f;
  m_pages[2].yaw = -0.18f;
  m_pages[2].flipDirection = 1.0f;
  m_pages[2].appearStart = 9.05f;
  m_pages[2].appearDuration = 0.90f;
  m_pages[2].impactTriggered = false;

  m_ballSpline.Clear();
  m_ballSpline.AddKey(kShotImpactTime, ballTeePos);
  m_ballSpline.AddKey(4.32f, {teeX + 0.14f, teeGroundY + 0.58f, teeZ + 0.65f});
  m_ballSpline.AddKey(5.05f, {-1.35f, 2.25f, -35.4f});
  m_ballSpline.AddKey(5.80f, hit0);
  m_ballSpline.AddKey(6.36f, {0.15f, 1.48f, -29.2f});
  m_ballSpline.AddKey(kWaterSkip1Time, skip1Pos);
  m_ballSpline.AddKey(7.14f,
                      {1.18f, m_refs.terrainLayout.pondWaterLevelY + 0.52f, -26.1f});
  m_ballSpline.AddKey(kWaterSkip2Time, skip2Pos);
  m_ballSpline.AddKey(8.05f, {2.25f, 2.05f, -22.2f});
  m_ballSpline.AddKey(8.65f, hit1);
  m_ballSpline.AddKey(9.60f, {1.5f, 4.95f, -15.0f});
  m_ballSpline.AddKey(10.60f, hit2);
  m_ballSpline.AddKey(11.15f, {-2.45f, 3.95f, -3.60f});
  m_ballSpline.AddKey(11.70f, {2.35f, 3.45f, 1.25f});
  m_ballSpline.AddKey(12.22f, {-1.85f, 3.05f, 1.95f});
  m_ballSpline.AddKey(12.74f, {1.15f, 2.82f, -1.45f});
  m_ballSpline.AddKey(13.25f, globeCenter);

  m_camPosSpline.Clear();
  for (int i = 0; i <= 8; ++i) {
    const float t = static_cast<float>(i) * 0.40f;
    const float u = static_cast<float>(i) / 8.0f;
    const float z = -62.0f + 18.5f * u;
    const float x = PathCenterX(z, teeX, teeZ);
    const float y = SampleGroundY(ctx, x, z) + 0.21f + 0.08f * u;
    m_camPosSpline.AddKey(t, {x, y, z});
  }
  m_camPosSpline.AddKey(3.85f, {teeX - 2.45f, teeGroundY + 0.92f, teeZ - 2.95f});
  m_camPosSpline.AddKey(4.55f, {teeX - 2.15f, teeGroundY + 1.12f, teeZ - 1.80f});
  m_camPosSpline.AddKey(5.55f, {-4.05f, 2.55f, -38.8f});
  m_camPosSpline.AddKey(6.35f, {-3.3f, 1.75f, -32.2f});
  m_camPosSpline.AddKey(
      7.15f, {-1.85f, m_refs.terrainLayout.pondWaterLevelY + 0.72f, -31.1f});
  m_camPosSpline.AddKey(
      7.75f, {-1.25f, m_refs.terrainLayout.pondWaterLevelY + 0.96f, -27.6f});
  m_camPosSpline.AddKey(8.45f, {-1.2f, 2.55f, -27.2f});
  m_camPosSpline.AddKey(9.40f, {-2.3f, 3.60f, -21.2f});
  m_camPosSpline.AddKey(10.25f, {0.4f, 3.05f, -16.8f});
  m_camPosSpline.AddKey(11.95f, {1.8f, 3.95f, -13.8f});
  m_camPosSpline.AddKey(13.35f, {1.6f, 3.92f, -12.4f});
  m_camPosSpline.AddKey(15.50f, {0.0f, 4.20f, -12.0f});
  m_camPosSpline.AddKey(kDuration, {0.0f, 4.20f, -12.0f});

  m_camLookSpline.Clear();
  for (int i = 0; i <= 6; ++i) {
    const float t = static_cast<float>(i) * 0.40f;
    const float z = -62.0f + 18.5f * (static_cast<float>(i) / 8.0f) + 6.5f;
    const float x = PathCenterX(z, teeX, teeZ);
    const float y = SampleGroundY(ctx, x, z) + 0.55f;
    m_camLookSpline.AddKey(t, {x, y, z});
  }
  m_camLookSpline.AddKey(3.20f, {teeX, teeGroundY + 0.50f, teeZ + 0.6f});
  m_camLookSpline.AddKey(4.20f, {teeX + 0.3f, teeGroundY + 0.78f, teeZ + 1.2f});
  m_camLookSpline.AddKey(5.65f, {hit0.x, hit0.y + 1.25f, hit0.z});
  m_camLookSpline.AddKey(kWaterSkip1Time, skip1Pos);
  m_camLookSpline.AddKey(kWaterSkip2Time, skip2Pos);
  m_camLookSpline.AddKey(8.55f, {hit1.x, hit1.y + 0.75f, hit1.z});
  m_camLookSpline.AddKey(10.45f, {hit2.x, hit2.y + 0.75f, hit2.z});
  m_camLookSpline.AddKey(11.80f, {0.2f, 3.05f, -2.5f});
  m_camLookSpline.AddKey(12.60f, {0.0f, 2.72f, 0.0f});
  m_camLookSpline.AddKey(14.60f, {0.0f, 2.60f, 0.0f});
  m_camLookSpline.AddKey(15.60f, {0.0f, 2.50f, 0.0f});
  m_camLookSpline.AddKey(kDuration, {0.0f, 2.50f, 0.0f});

  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  m_shotTeeEntity = m_owner.Create(ctx.world);
  auto &teeTr = ctx.world.Add<components::Transform>(m_shotTeeEntity);
  teeTr.position = {teeX, teeGroundY + 0.062f, teeZ};
  teeTr.scale = {0.13f, 0.22f, 0.13f};
  auto &teeMr = ctx.world.Add<components::MeshRenderer>(m_shotTeeEntity);
  teeMr.mesh = GetOrCreateHeroTeeMesh(ctx);
  teeMr.shader = sceneryShader;
  teeMr.color = {1.0f, 1.0f, 1.0f, 1.0f};
  teeMr.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
  teeMr.castShadow = true;
  teeMr.isVisible = true;

  m_shotBallEntity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(m_shotBallEntity);
  auto &ballMr = ctx.world.Add<components::MeshRenderer>(m_shotBallEntity);
  ballMr.mesh = ctx.resource.LoadMesh("Assets/models/golfball.glb");
  ballMr.shader = ctx.resource.LoadShader(
      "TitleReflective", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleReflectivePS.hlsl");
  ballMr.normalMapSRV =
      ctx.resource.LoadTextureSRV("Assets/models/golfball_n.png");
  ballMr.hasNormalMap = static_cast<bool>(ballMr.normalMapSRV);
  ballMr.color = {1.0f, 1.0f, 1.0f, 1.0f};
  ballMr.isVisible = true;
  if (const auto *mesh = ctx.resource.GetMesh(ballMr.mesh)) {
    m_shotBallScale = 0.12f / std::max(mesh->GetBounds().Radius, 0.0001f);
  }

  const float faceYaw = std::atan2(hit0.x - teeX, hit0.z - teeZ);
  auto sphereMesh = ctx.resource.LoadMesh("builtin/sphere");
  auto cylMesh = ctx.resource.LoadMesh("builtin/cylinder");
  for (int m = 0; m < 2; ++m) {
    const float sideX = (m == 0) ? -1.15f : 1.15f;
    const XMVECTOR localM = XMVectorSet(sideX, 0.0f, -0.35f, 0.0f);
    XMFLOAT3 worldM{};
    XMStoreFloat3(&worldM,
                  XMVector3Transform(localM, XMMatrixRotationY(faceYaw)));
    const float mx = teeX + worldM.x;
    const float mz = teeZ + worldM.z;
    const float my = SampleGroundY(ctx, mx, mz);

    const auto peg = m_owner.Create(ctx.world);
    auto &pegTr = ctx.world.Add<components::Transform>(peg);
    pegTr.position = {mx, my + 0.08f, mz};
    pegTr.scale = {0.025f, 0.16f, 0.025f};
    auto &pegMr = ctx.world.Add<components::MeshRenderer>(peg);
    pegMr.mesh = cylMesh;
    pegMr.shader = sceneryShader;
    pegMr.color = {0.88f, 0.72f, 0.26f, 1.0f};
    pegMr.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
    pegMr.castShadow = true;
    pegMr.isVisible = true;
    m_teeMarkers[m * 2] = peg;

    const auto head = m_owner.Create(ctx.world);
    auto &headTr = ctx.world.Add<components::Transform>(head);
    headTr.position = {mx, my + 0.19f, mz};
    headTr.scale = {0.10f, 0.10f, 0.10f};
    auto &headMr = ctx.world.Add<components::MeshRenderer>(head);
    headMr.mesh = sphereMesh;
    headMr.shader = sceneryShader;
    headMr.color = {0.98f, 0.97f, 0.93f, 1.0f};
    headMr.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
    headMr.castShadow = true;
    headMr.isVisible = true;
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
  auto &tr = ctx.world.Add<components::Transform>(m_golferEntity);
  tr.position = m_golferPos;
  tr.scale = {10.0f, 10.0f, 10.0f};
  XMStoreFloat4(&tr.rotation,
                XMQuaternionRotationRollPitchYaw(0.0f, m_golferYaw + XM_PI, 0.0f));

  auto &mr = ctx.world.Add<components::MeshRenderer>(m_golferEntity);
  mr.shader = ctx.resource.LoadShader(
      "Basic", L"Assets/shaders/BasicVS.hlsl", L"Assets/shaders/BasicPS.hlsl");
  mr.hasTexture = false;
  mr.color = {1.0f, 1.0f, 1.0f, 1.0f};
  mr.boundsScale = 6.0f;
  mr.isVisible = true;

  m_golferValid =
      m_golferModel.LoadFromFile("Assets/models/G01_Robot_Golfer_Phases.glb");
  if (m_golferValid) {
    m_golferScratch = m_golferModel.GetBindPoseVertices();
    m_golferMesh = ctx.resource.CreateDynamicSkinnedMesh(
        m_golferScratch, m_golferModel.GetIndices());
    mr.mesh = m_golferMesh;
  } else {
    mr.mesh = ctx.resource.LoadMesh("Assets/models/golf_club.glb");
    tr.scale = {0.5f, 0.5f, 0.5f};
  }
}

void TitleCinematicDirector::CreateArticlePages(core::GameContext &ctx) {
  auto textures = BuildTitleArticleTextures(ctx);
  auto pageShader = ctx.resource.LoadShader(
      "TitleArticlePage", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleArticlePagePS.hlsl");

  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    if (i < textures.size()) {
      page.texture = std::move(textures[i]);
    }
    page.restCenter = TitleArticlePageMesh::ComputeCenterForLinkPoint(
        page.hitWorldPos, page.yaw, page.texture.linkCenterUv, page.width,
        page.height);

    page.mesh.Initialize(ctx, page.width, page.height, 1.745f,
                         page.flipDirection);
    page.mesh.ResetCloth();
    page.impactTriggered = false;
    page.entity = m_owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(page.entity);
    tr.position = page.restCenter;
    XMStoreFloat4(&tr.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));

    auto &mr = ctx.world.Add<components::MeshRenderer>(page.entity);
    mr.mesh = page.mesh.GetMeshHandle();
    mr.shader = pageShader;
    mr.textureSRV = page.texture.srv;
    mr.hasTexture = static_cast<bool>(page.texture.srv);
    mr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isTransparent = false;
    mr.boundsScale = 24.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = page.appearStart < 0.0f;
  }
}

void TitleCinematicDirector::CreateRibbonsAndPond(core::GameContext &ctx) {
  auto ribbonShader = ctx.resource.LoadShader(
      "TitleRibbon", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleRibbonPS.hlsl");

  m_ballRibbon = CreateRibbonStrip(ctx, 64, ribbonShader);
  m_clubRibbon = CreateRibbonStrip(ctx, 20, ribbonShader);
  m_impactShockRing = CreateRibbonStrip(ctx, 32, ribbonShader);
  m_meadowShockRing = CreateRibbonStrip(ctx, 96, ribbonShader);
  for (auto &arch : m_linkArches) {
    arch = CreateRibbonStrip(ctx, 32, ribbonShader);
  }
  for (auto &windRibbon : m_windRibbons) {
    windRibbon = CreateRibbonStrip(ctx, 28, ribbonShader);
  }
  for (auto &orb : m_orbitalRings) {
    orb = CreateRibbonStrip(ctx, 48, ribbonShader);
  }
  for (auto &crown : m_waterCrowns) {
    crown = CreateWaterCrown(ctx, ribbonShader);
  }

  constexpr int kPondRes = 48;
  const int pondStride = kPondRes + 1;
  std::vector<graphics::Vertex> pondVerts(static_cast<size_t>(pondStride) *
                                          pondStride);
  for (int rz = 0; rz <= kPondRes; ++rz) {
    const float v = static_cast<float>(rz) / static_cast<float>(kPondRes);
    for (int cx = 0; cx <= kPondRes; ++cx) {
      const float u = static_cast<float>(cx) / static_cast<float>(kPondRes);
      const size_t idx = static_cast<size_t>(rz) * pondStride + cx;
      auto &vert = pondVerts[idx];
      vert.position = {u - 0.5f, 0.0f, 0.5f - v};
      vert.normal = {0.0f, 1.0f, 0.0f};
      vert.texCoord = {u, v};
      vert.color = {1.0f, 1.0f, 1.0f, 1.0f};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, 0.0f, -1.0f};
    }
  }
  std::vector<uint32_t> pondIndices;
  pondIndices.reserve(static_cast<size_t>(kPondRes) * kPondRes * 6);
  for (int rz = 0; rz < kPondRes; ++rz) {
    for (int cx = 0; cx < kPondRes; ++cx) {
      const uint32_t i00 = static_cast<uint32_t>(rz * pondStride + cx);
      const uint32_t i10 = i00 + 1u;
      const uint32_t i01 = i00 + static_cast<uint32_t>(pondStride);
      const uint32_t i11 = i01 + 1u;
      pondIndices.push_back(i00);
      pondIndices.push_back(i10);
      pondIndices.push_back(i01);
      pondIndices.push_back(i10);
      pondIndices.push_back(i11);
      pondIndices.push_back(i01);
    }
  }

  m_pondEntity = m_owner.Create(ctx.world);
  auto &pondTr = ctx.world.Add<components::Transform>(m_pondEntity);
  pondTr.position = {m_refs.terrainLayout.pondCenterXZ.x,
                     m_refs.terrainLayout.pondWaterLevelY,
                     m_refs.terrainLayout.pondCenterXZ.y};
  pondTr.scale = {m_refs.terrainLayout.pondRadiusX * 2.30f, 1.0f,
                  m_refs.terrainLayout.pondRadiusZ * 2.30f};
  auto &pondMr = ctx.world.Add<components::MeshRenderer>(m_pondEntity);
  pondMr.mesh =
      ctx.resource.CreateDynamicMesh("TitlePondWater", pondVerts, pondIndices);
  pondMr.shader = ctx.resource.LoadShader("TitleWater",
                                          L"Assets/shaders/TitleWaterVS.hlsl",
                                          L"Assets/shaders/TitleWaterPS.hlsl");
  pondMr.color = {1.0f, 1.0f, 1.0f, 1.0f};
  pondMr.isTransparent = true;
  pondMr.blendMode = components::BlendMode::Alpha;
  pondMr.castShadow = false;
  pondMr.boundsScale = 2.0f;
  pondMr.articleOverlayUv = {0.65f, -27.7f, -1.0f, -1.0f};
  pondMr.customFlags = {1.68f, -24.5f, 0.0f, 0.0f};
  pondMr.isVisible = true;

  std::vector<graphics::Vertex> rayVerts;
  std::vector<uint32_t> rayIndices;
  rayVerts.reserve(72);
  rayIndices.reserve(144);
  for (int k = 0; k < 12; ++k) {
    const float ang =
        static_cast<float>(k) * (2.0f * kPi / 12.0f) +
        0.14f * std::sin(static_cast<float>(k) * 2.3f);
    const float ca = std::cos(ang);
    const float sa = std::sin(ang);
    const float tx = -sa;
    const float ty = ca;

    const float rIn = 1.56f;
    const float rMid = 2.15f;
    const float rOut = (k % 2 == 0) ? 6.9f : 5.0f;
    const float wIn = 0.045f;
    const float wMid = (k % 2 == 0) ? 0.105f : 0.082f;
    const float wOut = (k % 2 == 0) ? 0.165f : 0.120f;
    const XMFLOAT3 col = (k % 2 == 0) ? XMFLOAT3{1.28f, 0.98f, 0.36f}
                                      : XMFLOAT3{0.40f, 0.90f, 1.40f};

    const auto makeRayVert = [&](float x, float y, float u, float v, float a) {
      graphics::Vertex vert{};
      vert.position = {x, y, 0.0f};
      vert.normal = {0.0f, 0.0f, -1.0f};
      vert.texCoord = {u, v};
      vert.color = {col.x, col.y, col.z, a};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, -1.0f, 0.0f};
      rayVerts.push_back(vert);
    };

    const uint32_t base = static_cast<uint32_t>(rayVerts.size());
    makeRayVert(ca * rIn - tx * wIn, sa * rIn - ty * wIn, 0.0f, 0.0f, 0.0f);
    makeRayVert(ca * rIn + tx * wIn, sa * rIn + ty * wIn, 1.0f, 0.0f, 0.0f);
    makeRayVert(ca * rMid - tx * wMid, sa * rMid - ty * wMid, 0.0f, 0.25f, 0.36f);
    makeRayVert(ca * rMid + tx * wMid, sa * rMid + ty * wMid, 1.0f, 0.25f, 0.36f);
    makeRayVert(ca * rOut - tx * wOut, sa * rOut - ty * wOut, 0.0f, 1.0f, 0.0f);
    makeRayVert(ca * rOut + tx * wOut, sa * rOut + ty * wOut, 1.0f, 1.0f, 0.0f);
    rayIndices.insert(rayIndices.end(),
                      {base + 0, base + 2, base + 3, base + 0, base + 3, base + 1,
                       base + 2, base + 4, base + 5, base + 2, base + 5, base + 3});
  }
  m_birthSunburstMesh =
      ctx.resource.CreateDynamicMesh("TitleBirthSunburst", rayVerts, rayIndices);
  m_birthSunburstEntity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(m_birthSunburstEntity);
  auto &rayMr = ctx.world.Add<components::MeshRenderer>(m_birthSunburstEntity);
  rayMr.mesh = m_birthSunburstMesh;
  rayMr.shader = ribbonShader;
  rayMr.color = {1.0f, 1.0f, 1.0f, 0.0f};
  rayMr.isTransparent = true;
  rayMr.blendMode = components::BlendMode::Add;
  rayMr.twoSided = true;
  rayMr.castShadow = false;
  rayMr.boundsScale = 12.0f;
  rayMr.keepsVisibleAtDistance = true;
  rayMr.isVisible = false;

  std::vector<graphics::Vertex> shaftVerts;
  std::vector<uint32_t> shaftIndices;
  constexpr float kShaftY[4] = {6.2f, 2.0f, -2.0f, -5.0f};
  constexpr float kShaftA[4] = {0.0f, 0.44f, 0.38f, 0.0f};
  shaftVerts.reserve(8);
  shaftIndices.reserve(18);
  for (int row = 0; row < 4; ++row) {
    for (int col = 0; col < 2; ++col) {
      graphics::Vertex v{};
      v.position = {col == 0 ? -2.10f : 2.10f, kShaftY[row], 0.0f};
      v.normal = {0.0f, 0.0f, -1.0f};
      v.texCoord = {col == 0 ? 0.0f : 1.0f, 0.25f};
      v.color = {1.0f, 1.0f, 1.0f, kShaftA[row]};
      v.tangent = {1.0f, 0.0f, 0.0f};
      v.bitangent = {0.0f, 1.0f, 0.0f};
      shaftVerts.push_back(v);
    }
  }
  for (int row = 0; row < 3; ++row) {
    const uint32_t topL = static_cast<uint32_t>(row * 2);
    const uint32_t topR = topL + 1u;
    const uint32_t botL = topL + 2u;
    const uint32_t botR = topL + 3u;
    shaftIndices.insert(shaftIndices.end(),
                        {topL, topR, botR, topL, botR, botL});
  }
  m_sunShaftMesh = ctx.resource.CreateDynamicMesh("TitleMorningSunShaft",
                                                  shaftVerts, shaftIndices);
  for (size_t s = 0; s < m_sunShafts.size(); ++s) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = m_sunShaftMesh;
    mr.shader = ribbonShader;
    mr.color = {1.18f, 1.02f, 0.68f, 0.0f};
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Add;
    mr.twoSided = true;
    mr.castShadow = false;
    mr.boundsScale = 12.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
    m_sunShafts[s] = e;
  }
}

void TitleCinematicDirector::CreateShardsAndParticles(core::GameContext &ctx) {
  auto pageShader = ctx.resource.LoadShader(
      "TitleArticlePage", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleArticlePagePS.hlsl");
  auto particleShader = ctx.resource.LoadShader(
      "Particle", L"Assets/shaders/ParticleVS.hlsl",
      L"Assets/shaders/ParticlePS.hlsl");
  auto quadMesh = ctx.resource.LoadMesh("builtin/quad");

  m_shards.clear();
  for (int p = 0; p < 3; ++p) {
    const auto &page = m_pages[p];
    const XMFLOAT3 hitDir =
        p == 0 ? XMFLOAT3{0.2f, 0.1f, 1.0f}
               : (p == 1 ? XMFLOAT3{0.3f, 0.2f, 1.0f}
                         : XMFLOAT3{-0.1f, 0.3f, 1.0f});
    for (int j = 0; j < 32; ++j) {
      const float angle = static_cast<float>(j) * 2.399963f;
      const float radial = 0.45f + 0.28f * static_cast<float>(j % 4);
      const float fwdPush = (j % 2 == 0)
                                ? (-0.28f + 0.10f * static_cast<float>(j % 3))
                                : (0.30f + 0.14f * static_cast<float>(j % 3));
      const XMFLOAT3 offset{std::cos(angle) * radial, std::sin(angle) * radial,
                            fwdPush};
      const XMFLOAT3 cardPos{page.hitWorldPos.x + offset.x,
                             page.hitWorldPos.y + offset.y,
                             page.hitWorldPos.z + offset.z};
      XMFLOAT3 outBallVel{}, outShardVel{};
      SolveMomentumCollision(page.hitWorldPos,
                             {hitDir.x * 22.0f, hitDir.y * 22.0f, hitDir.z * 22.0f},
                             1.0f, cardPos, {0.0f, 0.5f, 0.0f}, 0.22f, 0.85f,
                             outBallVel, outShardVel);

      const float du =
          0.16f + 0.12f * std::fmod(static_cast<float>(j) * 0.381966f, 1.0f);
      const float dv =
          0.14f + 0.10f * std::fmod(static_cast<float>(j) * 0.723606f + 0.19f, 1.0f);
      const float u0 =
          (1.0f - du) *
          std::fmod(static_cast<float>(j + p * 7) * 0.6180339f, 1.0f);
      const float v0 =
          (1.0f - dv) *
          std::fmod(static_cast<float>(j * 3 + p * 5) * 0.4142135f, 1.0f);

      PaperShard shard;
      shard.pageIndex = p;
      shard.spawnTime = page.hitTime;
      shard.origin = cardPos;
      shard.position = cardPos;
      const float radialSpeed = 4.0f + static_cast<float>(j % 6) * 0.82f;
      shard.initialVelocity = {
          outShardVel.x * 0.28f + std::cos(angle) * radialSpeed,
          outShardVel.y * 0.28f + 2.4f + (j % 4) * 0.70f,
          outShardVel.z * 0.24f + 2.4f + std::sin(angle) * 1.50f};
      shard.velocity = shard.initialVelocity;
      shard.spinAxis = {std::sin(angle), std::cos(angle * 0.7f),
                        std::cos(angle * 1.3f)};
      shard.uvRect = {u0, v0, du, dv};
      shard.spinSpeed = 5.4f + static_cast<float>(j % 5) * 1.9f;
      shard.angle = 0.0f;
      shard.mass = 0.22f;
      shard.scale = 0.24f + 0.05f * static_cast<float>(j % 4);
      shard.radius = shard.scale * 0.65f;
      shard.active = false;
      shard.entity = m_owner.Create(ctx.world);
      ctx.world.Add<components::Transform>(shard.entity);
      auto &mr = ctx.world.Add<components::MeshRenderer>(shard.entity);
      mr.mesh = quadMesh;
      mr.shader = pageShader;
      mr.textureSRV = page.texture.srv;
      mr.hasTexture = static_cast<bool>(page.texture.srv);
      mr.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
      mr.articleOverlayUv = shard.uvRect;
      mr.twoSided = true;
      mr.castShadow = false;
      mr.isTransparent = false;
      mr.boundsScale = 6.0f;
      mr.isVisible = false;
      m_shards.push_back(shard);
    }
  }

  const auto makeParticle = [&](float shape, float variant, XMFLOAT4 color) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = quadMesh;
    mr.shader = particleShader;
    mr.customFlags = {shape, variant, 0.0f, 0.0f};
    mr.color = color;
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Add;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
    return e;
  };

  m_grassParticles.clear();
  for (int i = 0; i < 36; ++i) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = quadMesh;
    mr.shader = particleShader;
    mr.customFlags = {game::particle::shape::kGrassBlade, 0.0f, 0.0f, 0.0f};
    mr.color = {0.46f, 0.78f, 0.26f, 0.92f};
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Alpha;
    mr.isVisible = false;
    m_grassParticles.push_back(e);
  }

  m_motes.clear();
  for (int i = 0; i < 72; ++i) {
    const XMFLOAT4 moteColor =
        (i < 48)
            ? XMFLOAT4{1.0f, 0.90f, 0.58f, 0.0f}
            : ((i % 2 == 0) ? XMFLOAT4{1.40f, 1.12f, 0.46f, 0.0f}
                            : XMFLOAT4{0.48f, 1.02f, 1.50f, 0.0f});
    m_motes.push_back(makeParticle(game::particle::shape::kNone,
                                   game::particle::variant::kCrossStar,
                                   moteColor));
  }

  m_waterDrops.clear();
  for (int i = 0; i < 64; ++i) {
    const int localIdx = i % 32;
    const bool isMist = (localIdx % 5 == 0);
    const bool isSparkle = (!isMist && (localIdx % 2 == 0));
    const float shape =
        isMist ? game::particle::shape::kSoftCloud
               : (isSparkle ? game::particle::shape::kIceShard
                            : game::particle::shape::kWaterDrop);
    const XMFLOAT4 dropColor =
        isMist ? XMFLOAT4{0.92f, 0.97f, 1.0f, 0.0f}
               : (isSparkle ? XMFLOAT4{1.18f, 1.28f, 1.40f, 0.0f}
                            : XMFLOAT4{0.88f, 1.05f, 1.22f, 0.0f});
    const auto e = makeParticle(shape, 0.0f, dropColor);
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->blendMode = isMist ? components::BlendMode::Alpha
                             : components::BlendMode::Add;
    }
    m_waterDrops.push_back(e);
  }
  m_divotParticles.clear();
  for (int i = 0; i < 32; ++i) {
    const bool isMist = (i >= 22);
    const auto e = makeParticle(
        isMist ? game::particle::shape::kSoftCloud
               : game::particle::shape::kGrassBlade,
        0.0f,
        isMist ? XMFLOAT4{0.92f, 0.94f, 0.86f, 0.0f}
               : XMFLOAT4{0.38f, 0.68f, 0.22f, 0.0f});
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->blendMode = components::BlendMode::Alpha;
    }
    m_divotParticles.push_back(e);
  }

  m_archPulses.clear();
  for (int i = 0; i < 8; ++i) {
    m_archPulses.push_back(makeParticle(game::particle::shape::kNone,
                                        game::particle::variant::kCrossStar,
                                        {0.85f, 1.15f, 1.45f, 0.0f}));
  }

  auto cylMesh = ctx.resource.LoadMesh("builtin/cylinder");
  for (size_t r = 0; r < m_waterRings.size(); ++r) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = cylMesh;
    mr.shader = particleShader;
    mr.customFlags = {game::particle::shape::kGroundRing, 0.90f, 0.0f, 0.0f};
    mr.color = {0.85f, 0.95f, 1.0f, 0.0f};
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Alpha;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
    m_waterRings[r] = e;
  }
  for (size_t r = 0; r < m_cupRings.size(); ++r) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = cylMesh;
    mr.shader = particleShader;
    mr.customFlags = {game::particle::shape::kGroundRing, 0.58f, 0.0f, 0.0f};
    mr.color = (r == 0) ? XMFLOAT4{1.15f, 0.96f, 0.42f, 0.0f}
                        : XMFLOAT4{0.48f, 0.95f, 1.35f, 0.0f};
    mr.isTransparent = true;
    mr.blendMode = components::BlendMode::Add;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
    m_cupRings[r] = e;
  }

  const XMFLOAT3 burstCenters[5] = {
      {m_refs.terrainLayout.teePositionXZ.x,
       SampleGroundY(ctx, m_refs.terrainLayout.teePositionXZ.x,
                     m_refs.terrainLayout.teePositionXZ.y) +
           0.24f,
       m_refs.terrainLayout.teePositionXZ.y},
      m_pages[0].hitWorldPos,
      m_pages[1].hitWorldPos,
      m_pages[2].hitWorldPos,
      {0.0f, 2.70f, 0.0f},
  };
  const float burstTimes[5] = {kShotImpactTime, 5.80f, 8.65f, 10.60f,
                               kGlobeAppearTime};
  const XMFLOAT4 burstColors[5] = {
      {1.05f, 0.90f, 0.38f, 0.0f}, {0.38f, 0.78f, 1.15f, 0.0f},
      {0.38f, 0.78f, 1.15f, 0.0f}, {1.05f, 0.88f, 0.38f, 0.0f},
      {0.72f, 1.05f, 1.25f, 0.0f},
  };
  for (int b = 0; b < 5; ++b) {
    m_bursts[b].center = burstCenters[b];
    m_bursts[b].triggerTime = burstTimes[b];
    m_bursts[b].color = burstColors[b];
    m_bursts[b].halo =
        makeParticle(game::particle::shape::kImpactHalo, 0.0f, burstColors[b]);
    m_bursts[b].sparks.clear();
    const int sparkCount = (b == 4) ? 24 : 16;
    for (int s = 0; s < sparkCount; ++s) {
      m_bursts[b].sparks.push_back(makeParticle(
          game::particle::shape::kEmber, 0.0f, burstColors[b]));
    }
  }

  m_lensFlares[0] = makeParticle(game::particle::shape::kIceShard, 0.0f,
                                 {1.18f, 1.06f, 0.76f, 0.0f});
  m_lensFlares[1] = makeParticle(game::particle::shape::kImpactHalo, 0.0f,
                                 {1.05f, 0.86f, 0.42f, 0.0f});
  m_lensFlares[2] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {0.45f, 0.92f, 1.16f, 0.0f});
  m_lensFlares[3] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {1.10f, 0.78f, 0.40f, 0.0f});
  m_lensFlares[4] = makeParticle(game::particle::shape::kImpactHalo, 0.0f,
                                 {0.58f, 0.82f, 1.14f, 0.0f});
  m_lensFlares[5] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {0.88f, 1.06f, 0.58f, 0.0f});

  m_ballGlintEntity = makeParticle(game::particle::shape::kNone,
                                   game::particle::variant::kCrossStar,
                                   {1.35f, 1.18f, 0.62f, 0.0f});
}

void TitleCinematicDirector::CreateBirds(core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  constexpr XMFLOAT3 kBasePos[12] = {
      {0.0f, 0.02f, 0.38f},   {0.0f, 0.05f, 0.04f},   {0.0f, 0.03f, -0.20f},
      {0.0f, 0.02f, -0.34f},  {-0.13f, 0.03f, -0.45f}, {0.13f, 0.03f, -0.45f},
      {-0.34f, 0.05f, 0.14f}, {-0.28f, 0.03f, -0.12f}, {-0.74f, 0.06f, -0.08f},
      {0.34f, 0.05f, 0.14f},  {0.28f, 0.03f, -0.12f},  {0.74f, 0.06f, -0.08f},
  };
  constexpr XMFLOAT4 kWhite{0.96f, 0.97f, 0.99f, 1.0f};
  constexpr XMFLOAT4 kTipBlue{0.62f, 0.72f, 0.84f, 1.0f};
  const std::vector<uint32_t> indices = {
      0, 6, 1, 1, 6, 7, 1, 7, 2, 6, 8, 7,
      0, 1, 9, 1, 10, 9, 1, 2, 10, 9, 10, 11,
      2, 4, 3, 2, 3, 5,
  };

  for (size_t i = 0; i < m_birds.size(); ++i) {
    auto &bird = m_birds[i];
    bird.phase = static_cast<float>(i) * 1.37f;
    bird.vertices.resize(12);
    for (size_t v = 0; v < 12; ++v) {
      auto &vert = bird.vertices[v];
      vert.position = kBasePos[v];
      vert.normal = {0.0f, 1.0f, 0.0f};
      vert.texCoord = {0.5f, 0.5f};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, 0.0f, 1.0f};
      const bool isTipOrTail = (v >= 3 && v <= 5) || v == 8 || v == 11;
      vert.color = isTipOrTail ? kTipBlue : kWhite;
    }
    bird.mesh = ctx.resource.CreateDynamicSkinnedMesh(bird.vertices, indices);
    bird.entity = m_owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(bird.entity);
    tr.scale = {1.25f, 1.25f, 1.25f};
    auto &mr = ctx.world.Add<components::MeshRenderer>(bird.entity);
    mr.mesh = bird.mesh;
    mr.shader = sceneryShader;
    mr.color = {1.0f, 1.0f, 1.0f, 1.0f};
    mr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isTransparent = false;
    mr.boundsScale = 4.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
  }
}

void TitleCinematicDirector::UpdateBirds(core::GameContext &ctx, float clock,
                                         float timelineT) {
  const float phaseBlend = Smooth(4.2f, 11.0f, timelineT);
  const auto evalPos = [&](size_t idx, float clk, float tlT) -> XMFLOAT3 {
    const float phase = m_birds[idx].phase;
    const float shootClear = 3.6f * Smooth(2.2f, 4.2f, tlT);
    XMFLOAT3 act1{};
    if (idx < 3) {
      const float fi = static_cast<float>(idx);
      act1 = {-10.5f + tlT * 3.4f + (fi - 1.0f) * 2.4f,
              8.0f + fi * 0.85f + 0.42f * std::sin(clk * 1.1f + phase) +
                  shootClear,
              -22.0f + fi * 3.2f};
    } else {
      const float fi = static_cast<float>(idx - 3);
      act1 = {11.0f + tlT * 2.2f + fi * 3.0f,
              9.6f + fi * 0.8f + 0.35f * std::sin(clk + phase) + shootClear,
              -17.5f + fi * 3.0f};
    }

    const bool isLeft = (idx % 2 == 0);
    const XMFLOAT3 center =
        isLeft ? XMFLOAT3{-23.0f, 10.2f, 36.0f} : XMFLOAT3{25.0f, 11.0f, 39.0f};
    const float rx = isLeft ? 7.5f : 8.5f;
    const float rz = 5.5f;
    const float speed = isLeft ? 0.28f : -0.25f;
    const float ang = clk * speed + phase + (isLeft ? 0.0f : 1.8f);
    const XMFLOAT3 orbit{
        center.x + rx * std::cos(ang),
        center.y + 0.55f * static_cast<float>(idx / 2) +
            0.48f * std::sin(ang * 2.0f + phase),
        center.z + rz * std::sin(ang)};

    const float b = Smooth(4.2f, 11.0f, tlT);
    return {act1.x + (orbit.x - act1.x) * b, act1.y + (orbit.y - act1.y) * b,
            act1.z + (orbit.z - act1.z) * b};
  };

  for (size_t i = 0; i < m_birds.size(); ++i) {
    auto &bird = m_birds[i];
    auto *tr = ctx.world.Get<components::Transform>(bird.entity);
    auto *mr = ctx.world.Get<components::MeshRenderer>(bird.entity);
    if (!tr || !mr) {
      continue;
    }

    const float fi = static_cast<float>(i);
    const float flapRate = 4.0f + fi * 0.35f;
    const float glide = 0.55f + 0.45f * std::sin(clock * 0.65f + bird.phase);
    const float flap = std::sin(clock * flapRate + bird.phase) * glide;
    const float tipFlap =
        std::sin(clock * flapRate + bird.phase - 0.55f) * glide;

    const float elbowY = 0.05f + flap * 0.16f;
    const float tipY = 0.06f + tipFlap * 0.34f;
    bird.vertices[6].position.y = elbowY;
    bird.vertices[7].position.y = elbowY - 0.015f;
    bird.vertices[8].position.y = tipY;
    bird.vertices[9].position.y = elbowY;
    bird.vertices[10].position.y = elbowY - 0.015f;
    bird.vertices[11].position.y = tipY;
    if (auto *mesh = ctx.resource.GetMesh(bird.mesh)) {
      mesh->UpdateVertices(ctx.graphics.GetContext(), bird.vertices);
    }

    const XMFLOAT3 pos = evalPos(i, clock, timelineT);
    const float dtStep = 0.08f;
    const XMFLOAT3 posAhead = evalPos(
        i, clock + dtStep, std::min(kDuration, timelineT + (phaseBlend > 0.01f && phaseBlend < 0.99f ? dtStep : 0.0f)));
    const float vx = posAhead.x - pos.x;
    const float vy = posAhead.y - pos.y;
    const float vz = posAhead.z - pos.z;
    const float yaw =
        (vx * vx + vz * vz) > 1.0e-6f ? std::atan2(vx, vz) : 0.0f;
    const float pitch = -std::atan2(vy, std::max(std::sqrt(vx * vx + vz * vz), 0.1f)) * 0.6f;
    const float bank = ((i % 2 == 0) ? -0.22f : 0.22f) * phaseBlend;
    tr->position = pos;
    const float sc = 1.15f + 0.20f * phaseBlend + 0.06f * static_cast<float>(i % 3);
    tr->scale = {sc, sc, sc};
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationRollPitchYaw(pitch, yaw, bank));
    mr->isVisible = true;
  }
}

namespace {

float EvalPondSkipWave(float wx, float wz, float cx, float cz, float age,
                       float speed, float strength) {
  if (age < 0.0f || age >= 6.5f) {
    return 0.0f;
  }
  const float dx = wx - cx;
  const float dz = wz - cz;
  const float r = std::sqrt(dx * dx + dz * dz);
  const float d1 = r - age * speed;
  const float w1 = std::exp(-d1 * d1 * 1.45f) * std::cos(d1 * 5.2f) *
                   std::exp(-age * 0.40f);
  const float age2 = std::max(age - 0.22f, 0.0f);
  const float d2 = r - age2 * (speed * 0.88f);
  const float w2 =
      (age > 0.22f) ? std::exp(-d2 * d2 * 1.65f) * std::cos(d2 * 4.8f) *
                          std::exp(-age2 * 0.46f) * 0.65f
                    : 0.0f;
  return (w1 + w2) * strength;
}

float EvalPondKelvinWake(float wx, float wz, float p1x, float p1z, float p2x,
                         float p2z, float age1, float age2, float clock) {
  if (age1 < 0.0f || age1 >= 5.5f) {
    return 0.0f;
  }
  const float segX = p2x - p1x;
  const float segZ = p2z - p1z;
  const float segLen = std::max(std::sqrt(segX * segX + segZ * segZ), 0.001f);
  const float dirX = segX / segLen;
  const float dirZ = segZ / segLen;
  const float relX = wx - p1x;
  const float relZ = wz - p1z;
  const float along = relX * dirX + relZ * dirZ;
  const float u = std::clamp(along / segLen, 0.0f, 1.0f);
  const float travel =
      (age2 >= 0.0f) ? 1.0f : std::clamp(age1 / 0.64f, 0.0f, 1.0f);
  if (u > travel + 0.02f) {
    return 0.0f;
  }
  const float clampedAlong = std::clamp(along, 0.0f, segLen);
  const float px = relX - dirX * clampedAlong;
  const float pz = relZ - dirZ * clampedAlong;
  const float perp = std::sqrt(px * px + pz * pz);
  const float fade = 1.0f - std::clamp((age1 - 0.5f) / 5.0f, 0.0f, 1.0f);
  const float env = std::exp(-perp * perp * 2.4f) * (fade * fade * (3.0f - 2.0f * fade));
  return std::sin(perp * 11.0f - along * 3.8f - clock * 7.0f) * 0.024f * env;
}

float EvalPondSurfaceOffset(float wx, float wz, float clock, float skip1Age,
                            float skip2Age) {
  float h =
      std::sin(wx * 1.15f + clock * 1.45f) * 0.0055f +
      std::cos(wz * 1.35f - clock * 1.15f) * 0.0045f +
      std::sin((wx * 0.7f - wz * 0.8f) * 1.6f + clock * 2.1f) * 0.0028f;
  h += EvalPondSkipWave(wx, wz, 0.65f, -27.7f, skip1Age, 6.0f, 0.095f);
  h += EvalPondSkipWave(wx, wz, 1.68f, -24.5f, skip2Age, 5.6f, 0.088f);
  h += EvalPondKelvinWake(wx, wz, 0.65f, -27.7f, 1.68f, -24.5f, skip1Age,
                          skip2Age, clock);
  return h;
}

resources::MeshHandle GetOrCreateLilyPadMesh(core::GameContext &ctx,
                                             bool withFlower) {
  const char *name =
      withFlower ? "TitlePondLilyPadFlower" : "TitlePondLilyPad";
  if (const auto cached = ctx.resource.FindMesh(name); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;
  const auto pushVert = [&](const XMFLOAT3 &pos, const XMFLOAT3 &nrm,
                            const XMFLOAT3 &col) {
    graphics::Vertex v{};
    v.position = pos;
    v.normal = nrm;
    v.texCoord = {0.5f, 0.5f};
    v.color = {col.x, col.y, col.z, 1.0f};
    v.tangent = {1.0f, 0.0f, 0.0f};
    v.bitangent = {0.0f, 0.0f, 1.0f};
    verts.push_back(v);
    return static_cast<uint32_t>(verts.size() - 1);
  };

  constexpr int kSlices = 18;
  constexpr float kNotchHalf = kPi / 12.0f;
  const float angSpan = 2.0f * kPi - 2.0f * kNotchHalf;
  const XMFLOAT3 colCenter{0.10f, 0.34f, 0.12f};
  const XMFLOAT3 colMid{0.17f, 0.45f, 0.15f};
  const XMFLOAT3 colRim{0.24f, 0.54f, 0.19f};

  const uint32_t centerIdx =
      pushVert({0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, colCenter);
  const uint32_t midStart = static_cast<uint32_t>(verts.size());
  for (int s = 0; s <= kSlices; ++s) {
    const float a = kNotchHalf + (static_cast<float>(s) / kSlices) * angSpan;
    pushVert({std::cos(a) * 0.22f, 0.005f, std::sin(a) * 0.22f},
             {0.0f, 1.0f, 0.0f}, colMid);
  }
  const uint32_t rimStart = static_cast<uint32_t>(verts.size());
  for (int s = 0; s <= kSlices; ++s) {
    const float a = kNotchHalf + (static_cast<float>(s) / kSlices) * angSpan;
    pushVert({std::cos(a) * 0.34f, 0.024f, std::sin(a) * 0.34f},
             {-std::cos(a) * 0.12f, 0.99f, -std::sin(a) * 0.12f}, colRim);
  }

  for (int s = 0; s < kSlices; ++s) {
    const uint32_t m0 = midStart + static_cast<uint32_t>(s);
    const uint32_t m1 = m0 + 1u;
    const uint32_t r0 = rimStart + static_cast<uint32_t>(s);
    const uint32_t r1 = r0 + 1u;
    indices.insert(indices.end(),
                   {centerIdx, m1, m0, m0, m1, r1, m0, r1, r0});
  }

  if (withFlower) {
    const auto addPetalRing = [&](int count, float phaseOff, float tilt,
                                  float len, float halfW, float baseY,
                                  const XMFLOAT3 &cBase, const XMFLOAT3 &cTip) {
      const float cosT = std::cos(tilt);
      const float sinT = std::sin(tilt);
      for (int p = 0; p < count; ++p) {
        const float yaw =
            (static_cast<float>(p) / static_cast<float>(count)) * 2.0f * kPi +
            phaseOff;
        const float cy = std::cos(yaw);
        const float sy = std::sin(yaw);
        const auto toWorld = [&](float lx, float ly, float lz) -> XMFLOAT3 {
          return {lx * cy + lz * sy, baseY + ly, -lx * sy + lz * cy};
        };
        const XMFLOAT3 pBase = toWorld(0.0f, 0.0f, 0.022f);
        const XMFLOAT3 pMidL =
            toWorld(-halfW, sinT * len * 0.56f, 0.022f + cosT * len * 0.52f);
        const XMFLOAT3 pMidR =
            toWorld(halfW, sinT * len * 0.56f, 0.022f + cosT * len * 0.52f);
        const XMFLOAT3 pTip =
            toWorld(0.0f, sinT * len, 0.022f + cosT * len);
        const XMFLOAT3 nrm{sy * 0.25f, 0.96f, cy * 0.25f};
        const uint32_t b = pushVert(pBase, nrm, cBase);
        const uint32_t ml = pushVert(pMidL, nrm, cBase);
        const uint32_t mr = pushVert(pMidR, nrm, cBase);
        const uint32_t tp = pushVert(pTip, nrm, cTip);
        indices.insert(indices.end(), {b, tp, mr, b, ml, tp});
      }
    };
    addPetalRing(8, 0.0f, 0.42f, 0.135f, 0.036f, 0.022f,
                 {0.98f, 0.88f, 0.92f}, {1.00f, 0.96f, 0.98f});
    addPetalRing(6, 0.38f, 0.82f, 0.095f, 0.028f, 0.030f,
                 {0.98f, 0.84f, 0.90f}, {1.00f, 0.95f, 0.97f});

    constexpr int kStamenSlices = 8;
    const XMFLOAT3 cGold{0.96f, 0.82f, 0.24f};
    const uint32_t sCenter =
        pushVert({0.0f, 0.068f, 0.0f}, {0.0f, 1.0f, 0.0f}, cGold);
    const uint32_t sRimStart = static_cast<uint32_t>(verts.size());
    for (int s = 0; s <= kStamenSlices; ++s) {
      const float a =
          (static_cast<float>(s) / static_cast<float>(kStamenSlices)) * 2.0f * kPi;
      pushVert({std::cos(a) * 0.036f, 0.038f, std::sin(a) * 0.036f},
               {std::cos(a) * 0.35f, 0.93f, std::sin(a) * 0.35f}, cGold);
    }
    for (int s = 0; s < kStamenSlices; ++s) {
      indices.insert(indices.end(), {sCenter, sRimStart + static_cast<uint32_t>(s) + 1u,
                                     sRimStart + static_cast<uint32_t>(s)});
    }
  }

  return ctx.resource.CreateDynamicMesh(name, verts, indices);
}

} // namespace

void TitleCinematicDirector::CreateLilyPads(core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  const auto leafMesh = GetOrCreateLilyPadMesh(ctx, false);
  const auto flowerMesh = GetOrCreateLilyPadMesh(ctx, true);

  struct PadSpec {
    float x;
    float z;
    float yaw;
    float scale;
    bool hasFlower;
  };
  constexpr std::array<PadSpec, 10> kPadSpecs = {{
      {-1.3f, -24.5f, 0.4f, 1.05f, true},
      {-2.3f, -25.6f, 2.1f, 0.94f, false},
      {-0.9f, -26.3f, 3.7f, 0.88f, false},
      {-3.1f, -26.9f, 5.1f, 1.10f, true},
      {-2.0f, -27.8f, 1.3f, 0.96f, false},
      {4.3f, -27.5f, 2.8f, 1.08f, true},
      {5.1f, -26.0f, 4.4f, 0.96f, false},
      {4.5f, -24.4f, 0.9f, 0.92f, false},
      {6.1f, -26.8f, 5.7f, 1.02f, false},
      {5.6f, -24.8f, 3.3f, 0.88f, false},
  }};

  for (size_t i = 0; i < m_lilyPads.size(); ++i) {
    const auto &spec = kPadSpecs[i];
    if (std::abs(spec.x - m_refs.terrainLayout.pondCenterXZ.x) < 2.2f) {
      m_lilyPads[i].entity = 0;
      continue;
    }
    auto &pad = m_lilyPads[i];
    pad.xz = {spec.x, spec.z};
    pad.baseYaw = spec.yaw;
    pad.scale = spec.scale;
    pad.hasFlower = spec.hasFlower;
    pad.entity = m_owner.Create(ctx.world);

    auto &tr = ctx.world.Add<components::Transform>(pad.entity);
    tr.position = {spec.x, m_refs.terrainLayout.pondWaterLevelY + 0.014f, spec.z};
    tr.scale = {spec.scale, spec.scale, spec.scale};
    XMStoreFloat4(&tr.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, spec.yaw, 0.0f));

    auto &mr = ctx.world.Add<components::MeshRenderer>(pad.entity);
    mr.mesh = spec.hasFlower ? flowerMesh : leafMesh;
    mr.shader = sceneryShader;
    mr.color = {1.0f, 1.0f, 1.0f, 1.0f};
    mr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isTransparent = false;
    mr.boundsScale = 2.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
  }
}

void TitleCinematicDirector::UpdateLilyPads(core::GameContext &ctx, float clock,
                                            float timelineT) {
  const float skip1Age = timelineT - kWaterSkip1Time;
  const float skip2Age = timelineT - kWaterSkip2Time;
  for (const auto &pad : m_lilyPads) {
    if (pad.entity == 0) {
      continue;
    }
    auto *tr = ctx.world.Get<components::Transform>(pad.entity);
    auto *mr = ctx.world.Get<components::MeshRenderer>(pad.entity);
    if (!tr || !mr) {
      continue;
    }
    const float h0 = EvalPondSurfaceOffset(pad.xz.x, pad.xz.y, clock, skip1Age,
                                           skip2Age);
    const float hx = EvalPondSurfaceOffset(pad.xz.x + 0.16f, pad.xz.y, clock,
                                           skip1Age, skip2Age);
    const float hz = EvalPondSurfaceOffset(pad.xz.x, pad.xz.y + 0.16f, clock,
                                           skip1Age, skip2Age);
    const float slopeX = (hx - h0) / 0.16f;
    const float slopeZ = (hz - h0) / 0.16f;

    tr->position = {pad.xz.x,
                    m_refs.terrainLayout.pondWaterLevelY + h0 + 0.014f,
                    pad.xz.y};
    tr->scale = {pad.scale, pad.scale, pad.scale};

    const XMVECTOR upVec =
        XMVector3Normalize(XMVectorSet(-slopeX, 1.0f, -slopeZ, 0.0f));
    const XMVECTOR heading = XMVectorSet(std::sin(pad.baseYaw), 0.0f,
                                         std::cos(pad.baseYaw), 0.0f);
    const XMVECTOR rightVec =
        XMVector3Normalize(XMVector3Cross(upVec, heading));
    const XMVECTOR fwdVec = XMVector3Normalize(XMVector3Cross(rightVec, upVec));
    XMMATRIX basis = XMMatrixIdentity();
    basis.r[0] = rightVec;
    basis.r[1] = upVec;
    basis.r[2] = fwdVec;
    XMStoreFloat4(&tr->rotation, XMQuaternionRotationMatrix(basis));
    mr->isVisible = true;
  }
}

void TitleCinematicDirector::CreateAzaleaPetals(core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  constexpr const char *kPetalMeshName = "TitleAzaleaPetal";
  m_azaleaPetalMesh = ctx.resource.FindMesh(kPetalMeshName);
  if (!m_azaleaPetalMesh.IsValid()) {
    std::vector<graphics::Vertex> verts(4);
    verts[0].position = {0.0f, -0.0675f, 0.0f};
    verts[0].color = {0.96f, 0.72f, 0.80f, 1.0f};
    verts[0].texCoord = {0.5f, 0.0f};
    verts[1].position = {-0.041f, 0.0f, 0.016f};
    verts[1].color = {0.99f, 0.84f, 0.89f, 1.0f};
    verts[1].texCoord = {0.0f, 0.5f};
    verts[2].position = {0.041f, 0.0f, 0.016f};
    verts[2].color = {0.99f, 0.84f, 0.89f, 1.0f};
    verts[2].texCoord = {1.0f, 0.5f};
    verts[3].position = {0.0f, 0.0675f, 0.0f};
    verts[3].color = {1.00f, 0.94f, 0.96f, 1.0f};
    verts[3].texCoord = {0.5f, 1.0f};
    for (auto &v : verts) {
      v.normal = {0.0f, 0.0f, -1.0f};
      v.tangent = {1.0f, 0.0f, 0.0f};
      v.bitangent = {0.0f, 1.0f, 0.0f};
    }
    const std::vector<uint32_t> indices = {0, 1, 2, 1, 3, 2};
    m_azaleaPetalMesh =
        ctx.resource.CreateDynamicMesh(kPetalMeshName, verts, indices);
  }

  constexpr XMFLOAT4 kTints[3] = {
      {1.00f, 0.88f, 0.92f, 1.0f},
      {1.00f, 0.93f, 0.95f, 1.0f},
      {1.00f, 0.96f, 0.91f, 1.0f},
  };
  for (size_t i = 0; i < m_azaleaPetals.size(); ++i) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = m_azaleaPetalMesh;
    mr.shader = sceneryShader;
    mr.color = kTints[i % 3];
    mr.customFlags = {1.0f, 1.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isTransparent = false;
    mr.boundsScale = 2.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
    m_azaleaPetals[i] = e;
  }
}

void TitleCinematicDirector::UpdateAzaleaPetals(core::GameContext &ctx,
                                                float clock, float tlT) {
  const float env = (tlT >= 13.50f) ? Smooth(13.50f, 15.10f, tlT) : 0.0f;
  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 camPos =
      camTr ? camTr->position : XMFLOAT3{0.0f, 4.2f, -12.0f};

  for (size_t i = 0; i < m_azaleaPetals.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_azaleaPetals[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_azaleaPetals[i]);
    if (!mr || !tr) {
      continue;
    }
    if (env <= 0.01f) {
      mr->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(seed * 17.31f + 0.5f) * 8421.7f, 1.0f);
    const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
    const float h2 = std::fmod(std::sin(seed * 43.87f + 1.2f) * 5193.3f, 1.0f);
    const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;

    const float cycle = std::fmod(
        clock * (0.045f + 0.009f * static_cast<float>(i % 4)) + seed * 0.21f,
        1.0f);
    float px = -10.5f + cycle * 21.0f;
    float py = 1.05f + 2.85f * u1 + 0.38f * std::sin(clock * 1.15f + seed * 1.7f);
    float pz = (i < 8 ? (-4.2f + 5.7f * u2) : (-2.2f + 10.2f * u2)) +
               0.45f * std::cos(clock * 0.85f + seed);

    if (py > 4.00f && std::abs(px) < 5.2f) {
      py = 3.95f;
    }
    const float gdx = px;
    const float gdy = py - 2.70f;
    const float gdz = pz;
    const float globeDistSq = gdx * gdx + gdy * gdy + gdz * gdz;
    if (globeDistSq < 2.55f * 2.55f) {
      const float gDist = std::sqrt(std::max(globeDistSq, 1.0e-4f));
      const float push = 2.55f / gDist;
      px = gdx * push;
      py = 2.70f + gdy * push;
      pz = gdz * push;
    }
    const float cdx = px - camPos.x;
    const float cdy = py - camPos.y;
    const float cdz = pz - camPos.z;
    const float distToCam = std::sqrt(cdx * cdx + cdy * cdy + cdz * cdz);
    if (distToCam < 5.00f) {
      mr->isVisible = false;
      continue;
    }

    const float edgeFade = std::sin(cycle * kPi);
    const float s = env * edgeFade * (0.88f + 0.28f * static_cast<float>(i % 3));
    if (s <= 0.02f) {
      mr->isVisible = false;
      continue;
    }
    mr->isVisible = true;
    tr->position = {px, py, pz};
    tr->scale = {s, s, s};
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationRollPitchYaw(
                      clock * 1.45f + seed * 1.1f,
                      clock * 1.90f + seed * 1.7f,
                      clock * 1.10f + seed * 0.7f));
  }
}

bool TitleCinematicDirector::Update(core::GameContext &ctx, float dt) {
  if (m_finished) {
    return true;
  }

  if (!TitleFrameCapture::Instance().ShouldSuppressUserSkip()) {
    const bool skipPressed =
        ctx.input.GetKeyDown(VK_SPACE) || ctx.input.GetKeyDown(VK_RETURN) ||
        ctx.input.GetKeyDown(VK_ESCAPE) || ctx.input.GetMouseButtonDown(0);
    if (skipPressed && m_time > 0.25f) {
      SkipToEnd(ctx);
      return true;
    }
  }

  const float prevT = m_time;
  m_time = std::min(m_time + dt, kDuration);
  m_sceneClock += dt;
  TitleFrameCapture::Instance().SetTimelineTime(m_time);

  if (auto *skybox = ctx.world.Get<components::Skybox>(m_refs.skyboxEntity)) {
    skybox->time = m_sceneClock;
  }

  UpdateCamera(ctx, m_time);
  UpdateGolfer(ctx, m_time, dt);
  UpdateBirds(ctx, m_sceneClock, m_time);
  UpdateLilyPads(ctx, m_sceneClock, m_time);
  UpdateAzaleaPetals(ctx, m_sceneClock, m_time);

  XMFLOAT3 ballPos{};
  XMFLOAT3 ballVel{};
  bool ballActive = false;
  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 camPos = camTr ? camTr->position : XMFLOAT3{0.0f, 4.2f, -12.0f};
  UpdateBallAndRibbons(ctx, m_time, camPos, ballPos, ballVel, ballActive);

  UpdateArticlePages(ctx, prevT, m_time, dt);
  UpdateShardsAndParticles(ctx, prevT, m_time, dt, camPos, ballPos, ballVel,
                           ballActive);
  UpdatePostProcess(ctx, m_time);
  UpdateAudioCues(ctx, prevT, m_time);

  const float globeReveal = Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.95f, m_time);
  const float teeRise = Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.72f, m_time);
  const float birthGlow =
      0.78f * Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.30f, m_time) *
      (1.0f - Smooth(kGlobeAppearTime + 1.15f, kGlobeAppearTime + 2.55f, m_time));
  const float sweepProgress =
      Smooth(kGlobeAppearTime, kGlobeAppearTime + 1.35f, m_time);
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    const float s = 3.42f * (0.93f + 0.07f * globeReveal);
    globe->scale = {s, s, s};
    XMStoreFloat4(&globe->rotation, XMQuaternionRotationRollPitchYaw(
                                        XMConvertToRadians(15.0f),
                                        m_sceneClock * 0.25f, 0.0f));
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    mr->isVisible = globeReveal > 0.001f;
    mr->articleOverlayUv = {birthGlow, sweepProgress, 0.0f, 0.0f};
  }
  if (auto *tee = ctx.world.Get<components::Transform>(m_refs.teeLoEntity)) {
    tee->position = {0.0f, -0.75f + 1.25f * teeRise, 0.0f};
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    mr->isVisible = teeRise > 0.01f;
  }

  const auto camSample = m_camPosSpline.Evaluate(m_time);
  const auto camLookSample = m_camLookSpline.Evaluate(m_time);
  XMFLOAT3 camFwd{camLookSample.position.x - camSample.position.x, 0.0f,
                  camLookSample.position.z - camSample.position.z};
  const float fwdLen = std::sqrt(camFwd.x * camFwd.x + camFwd.z * camFwd.z);
  if (fwdLen > 1.0e-4f) {
    camFwd.x /= fwdLen;
    camFwd.z /= fwdLen;
  } else {
    camFwd = {0.0f, 0.0f, 1.0f};
  }
  UpdateGrassWindAndImpulses(ctx, prevT, m_time, dt, camPos, camFwd, ballPos,
                             ballActive);

  if (auto *shadowFocusTr =
          ctx.world.Get<components::Transform>(m_refs.shadowFocusEntity)) {
    const float focusMix = Smooth(11.0f, 13.5f, m_time);
    const XMFLOAT3 trackFocus =
        ballActive ? ballPos : camLookSample.position;
    shadowFocusTr->position = {
        trackFocus.x + (0.0f - trackFocus.x) * focusMix,
        trackFocus.y + (2.70f - trackFocus.y) * focusMix,
        trackFocus.z + (0.0f - trackFocus.z) * focusMix};
  }

  const float uiReveal = Smooth(15.60f, 17.35f, m_time);
  ApplyUiReveal(ctx, uiReveal);

  if (m_time >= kDuration) {
    if (auto *globeMr = ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
      globeMr->articleOverlayUv = {0.0f, 0.0f, 0.0f, 0.0f};
    }
    ResetTitlePostProcess(ctx);
    for (const auto e : m_refs.menuButtons) {
      if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
        btn->visible = true;
      }
    }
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

void TitleCinematicDirector::UpdateCamera(core::GameContext &ctx, float t) {
  const auto posSample = m_camPosSpline.Evaluate(t);
  const auto lookSample = m_camLookSpline.Evaluate(t);

  XMFLOAT3 eye = posSample.position;
  if (t < 3.20f) {
    const float minGroundY = SampleGroundY(ctx, eye.x, eye.z) + 0.18f;
    eye.y = std::max(eye.y, minGroundY);
  }
  if (t >= kShotImpactTime && t < kShotImpactTime + 0.28f) {
    const float impactAge = t - kShotImpactTime;
    const float shakeAmp =
        0.032f * std::exp(-impactAge * 11.0f) *
        (1.0f - Smooth(0.18f, 0.28f, impactAge));
    eye.x += std::sin(impactAge * 68.0f) * shakeAmp;
    eye.y += std::cos(impactAge * 84.0f) * shakeAmp * 0.75f;
  }

  const XMVECTOR eyeVec = XMLoadFloat3(&eye);
  const XMVECTOR targetVec = XMLoadFloat3(&lookSample.position);
  XMVECTOR fwd = XMVectorSubtract(targetVec, eyeVec);
  if (XMVectorGetX(XMVector3LengthSq(fwd)) < 1.0e-6f) {
    fwd = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  } else {
    fwd = XMVector3Normalize(fwd);
  }

  const XMVECTOR worldUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
  const XMVECTOR right = XMVector3Normalize(XMVector3Cross(worldUp, fwd));
  const XMVECTOR acc = XMLoadFloat3(&posSample.acceleration);
  const float lateralAccel = XMVectorGetX(XMVector3Dot(acc, right));
  const float bankMask = (1.0f - Smooth(12.2f, 15.0f, t));
  const float glideRoll =
      std::sin(t * 2.15f) * 0.055f * Smooth(0.15f, 0.65f, t) *
      (1.0f - Smooth(2.35f, 3.15f, t));
  const float bankAngle =
      std::clamp(-lateralAccel * 0.028f, -0.16f, 0.16f) * bankMask + glideRoll;
  const XMVECTOR bankedUp = XMVector3Rotate(
      worldUp, XMQuaternionRotationAxis(fwd, bankAngle));

  if (auto *tr = ctx.world.Get<components::Transform>(m_refs.cameraEntity)) {
    tr->position = eye;
    const XMMATRIX view = XMMatrixLookAtLH(eyeVec, targetVec, bankedUp);
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationMatrix(XMMatrixInverse(nullptr, view)));
  }

  if (auto *cam = ctx.world.Get<components::Camera>(m_refs.cameraEntity)) {
    const float fGlide = 68.0f - 26.0f * Smooth(2.60f, 4.05f, t);
    const float fPunch = 18.0f * Smooth(4.12f, 5.55f, t);
    const float fMid = fGlide + fPunch;
    const float fEnd = fMid + (45.0f - fMid) * Smooth(12.60f, 15.60f, t);
    cam->fov = XMConvertToRadians(fEnd);
  }
}

void TitleCinematicDirector::UpdateGolfer(core::GameContext &ctx, float t,
                                          float dt) {
  auto *mr = ctx.world.Get<components::MeshRenderer>(m_golferEntity);
  auto *clubMr = ctx.world.Get<components::MeshRenderer>(m_clubRibbon.entity);
  if (!mr) {
    return;
  }
  const bool visible = t < 9.5f;
  mr->isVisible = visible;
  if (!visible) {
    if (clubMr) {
      clubMr->isVisible = false;
    }
    return;
  }

  const float fade = 1.0f - Smooth(6.2f, 8.8f, t);
  mr->color.w = fade;

  if (!m_golferValid) {
    if (clubMr) {
      clubMr->isVisible = false;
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
    if (const auto *golferTr =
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
            XMLoadFloat3(&localTip), golferTr->GetWorldMatrix());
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

  if (clubMr) {
    const float trailAlpha =
        Smooth(3.68f, 3.82f, t) * (1.0f - Smooth(4.36f, 4.72f, t));
    clubMr->isVisible =
        trailAlpha > 0.01f && t >= 3.68f && t <= 4.72f &&
        m_clubTrailSamples.size() >= 2;
    if (clubMr->isVisible) {
      const auto *camTr =
          ctx.world.Get<components::Transform>(m_refs.cameraEntity);
      const XMFLOAT3 camPos =
          camTr ? camTr->position : XMFLOAT3{0.0f, 4.2f, -12.0f};
      const size_t nOut = m_clubRibbon.segmentCount + 1;
      const size_t m = m_clubTrailSamples.size();
      std::vector<XMFLOAT3> pts;
      pts.reserve(nOut);
      for (size_t i = 0; i < nOut; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(nOut - 1);
        const float f = (1.0f - u) * static_cast<float>(m - 1);
        const size_t i0 = std::min(static_cast<size_t>(f), m - 1);
        const size_t i1 = std::min(i0 + 1, m - 1);
        const float frac = f - static_cast<float>(i0);
        const auto &a = m_clubTrailSamples[i0].second;
        const auto &b = m_clubTrailSamples[i1].second;
        pts.push_back({a.x + (b.x - a.x) * frac, a.y + (b.y - a.y) * frac,
                       a.z + (b.z - a.z) * frac});
      }
      UpdateRibbonGeometry(ctx, m_clubRibbon, pts, camPos, 0.14f, 0.015f,
                           {1.25f, 1.38f, 1.55f, trailAlpha * 0.85f},
                           {1.18f, 1.02f, 0.55f, 0.0f});
    }
  }
  (void)dt;
}

void TitleCinematicDirector::UpdateBallAndRibbons(
    core::GameContext &ctx, float t, const XMFLOAT3 &camPos,
    XMFLOAT3 &outBallPos, XMFLOAT3 &outBallVel, bool &outBallActive) {
  outBallActive = t >= kShotImpactTime && t <= 13.26f;
  if (auto *pondMr = ctx.world.Get<components::MeshRenderer>(m_pondEntity)) {
    const float skip1Age =
        (t >= kWaterSkip1Time) ? (t - kWaterSkip1Time) : -1.0f;
    const float skip2Age =
        (t >= kWaterSkip2Time) ? (t - kWaterSkip2Time) : -1.0f;
    pondMr->articleOverlayUv = {0.65f, -27.7f, skip1Age, skip2Age};
    pondMr->customFlags = {1.68f, -24.5f, 0.0f, 0.0f};
  }
  if (auto *teeMr = ctx.world.Get<components::MeshRenderer>(m_shotTeeEntity)) {
    teeMr->isVisible = t < 9.5f;
    teeMr->color.w = 1.0f - Smooth(6.5f, 9.0f, t);
  }
  for (const auto e : m_teeMarkers) {
    if (auto *markerMr = ctx.world.Get<components::MeshRenderer>(e)) {
      markerMr->isVisible = t < 9.5f;
      markerMr->color.w = 1.0f - Smooth(6.5f, 9.0f, t);
    }
  }

  const float teeX = m_refs.terrainLayout.teePositionXZ.x;
  const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float teeGroundY = SampleGroundY(ctx, teeX, teeZ);
  outBallPos = {teeX, teeGroundY + 0.24f, teeZ};
  outBallVel = {0.0f, 0.0f, 0.0f};
  if (t >= kShotImpactTime) {
    const auto ballSample = m_ballSpline.Evaluate(std::min(t, 13.25f));
    outBallPos = ballSample.position;
    if (outBallActive) {
      outBallVel = ballSample.tangent;
    }
  }

  if (auto *ballMr = ctx.world.Get<components::MeshRenderer>(m_shotBallEntity)) {
    const bool showBall = t <= 13.32f;
    ballMr->isVisible = showBall;
    const float fade = 1.0f - Smooth(12.95f, 13.32f, t);
    ballMr->color = {1.0f, 1.0f, 1.0f, fade};
  }
  if (auto *ballTr = ctx.world.Get<components::Transform>(m_shotBallEntity)) {
    ballTr->position = outBallPos;
    const float scaleMult = 0.56f + 0.48f * Smooth(4.22f, 4.95f, t);
    const float bs = m_shotBallScale * scaleMult;
    ballTr->scale = {bs, bs, bs};
    const float spin = std::max(0.0f, t - kShotImpactTime);
    XMStoreFloat4(&ballTr->rotation,
                  XMQuaternionRotationRollPitchYaw(spin * 14.0f, spin * 5.0f, 0.0f));
  }

  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_ballRibbon.entity)) {
    const float ribbonAlpha =
        Smooth(kShotImpactTime, kShotImpactTime + 0.15f, t) *
        (1.0f - Smooth(12.85f, 13.65f, t));
    mr->isVisible = ribbonAlpha > 0.01f;
    if (mr->isVisible) {
      std::vector<XMFLOAT3> pts;
      pts.reserve(m_ballRibbon.segmentCount + 1);
      const float span = 1.35f;
      for (size_t i = 0; i <= m_ballRibbon.segmentCount; ++i) {
        const float u =
            static_cast<float>(i) / static_cast<float>(m_ballRibbon.segmentCount);
        const float sampleT =
            std::clamp(t - span * u, kShotImpactTime, 13.25f);
        pts.push_back(m_ballSpline.Evaluate(sampleT).position);
      }
      UpdateRibbonGeometry(ctx, m_ballRibbon, pts, camPos, 0.24f, 0.02f,
                           {1.45f, 1.25f, 0.65f, ribbonAlpha * 0.92f},
                           {0.35f, 0.78f, 1.35f, 0.0f});
    }
  }

  for (size_t a = 0; a < 2; ++a) {
    const float startT = m_pages[a].hitTime;
    const float grow = Smooth(startT, startT + 0.58f, t);
    const float nextHit = m_pages[a + 1].hitTime;
    const float fade = 1.0f - Smooth(nextHit - 1.15f, nextHit - 0.45f, t);
    const float alpha = grow * fade;
    if (auto *mr =
            ctx.world.Get<components::MeshRenderer>(m_linkArches[a].entity)) {
      mr->isVisible = alpha > 0.01f;
      if (mr->isVisible) {
        const XMFLOAT3 pA = m_pages[a].hitWorldPos;
        const XMFLOAT3 pB = m_pages[a + 1].hitWorldPos;
        std::vector<XMFLOAT3> pts;
        pts.reserve(m_linkArches[a].segmentCount + 1);
        for (size_t i = 0; i <= m_linkArches[a].segmentCount; ++i) {
          const float u =
              static_cast<float>(i) /
              static_cast<float>(m_linkArches[a].segmentCount) * grow;
          XMFLOAT3 p{pA.x + (pB.x - pA.x) * u,
                     pA.y + (pB.y - pA.y) * u + std::sin(u * kPi) * 2.1f,
                     pA.z + (pB.z - pA.z) * u};
          pts.push_back(p);
        }
        UpdateRibbonGeometry(ctx, m_linkArches[a], pts, camPos, 0.16f, 0.16f,
                             {0.42f, 0.92f, 1.55f, alpha * 0.75f},
                             {1.35f, 1.15f, 0.52f, alpha * 0.85f});
      }
    }
  }

  const float windAlpha =
      Smooth(0.15f, 0.65f, t) * (1.0f - Smooth(2.65f, 3.40f, t));
  const float convAlpha =
      Smooth(10.95f, 11.45f, t) * (1.0f - Smooth(12.95f, 13.48f, t));
  constexpr float kLateralBase[3] = {0.56f, 1.18f, 1.95f};
  constexpr float kHeightBase[3] = {0.14f, 0.42f, 0.72f};
  constexpr float kHeightRise[3] = {0.26f, 0.40f, 0.52f};
  constexpr float kHeadWidth[3] = {0.115f, 0.090f, 0.072f};
  constexpr float kPhaseOffset[3] = {0.0f, 2.1f, 4.3f};
  for (size_t k = 0; k < m_windRibbons.size(); ++k) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_windRibbons[k].entity);
    if (!mr) {
      continue;
    }
    const bool showAct1Wind = windAlpha > 0.01f && t < 3.45f;
    const bool showAct4Conv =
        !showAct1Wind && k < 3 && convAlpha > 0.01f && t >= 10.95f && t < 13.52f;
    mr->isVisible = showAct1Wind || showAct4Conv;
    if (showAct1Wind) {
      const size_t layer = k / 2;
      const float sideSign = (k % 2 == 0) ? 1.0f : -1.0f;
      const float phaseOffset = kPhaseOffset[layer];
      std::vector<XMFLOAT3> pts;
      pts.reserve(m_windRibbons[k].segmentCount + 1);
      for (size_t i = 0; i <= m_windRibbons[k].segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_windRibbons[k].segmentCount);
        const float sampleT =
            std::clamp(t + 0.55f + 0.08f * static_cast<float>(layer) - 0.50f * u,
                       0.0f, 3.50f);
        const auto sPos = m_camPosSpline.Evaluate(sampleT);
        XMVECTOR tang = XMLoadFloat3(&sPos.tangent);
        if (XMVectorGetX(XMVector3LengthSq(tang)) < 1.0e-5f) {
          tang = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
        } else {
          tang = XMVector3Normalize(XMVectorSet(sPos.tangent.x, 0.0f,
                                                sPos.tangent.z, 0.0f));
        }
        const XMVECTOR rightVec = XMVector3Normalize(
            XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), tang));
        const float lateralWave =
            (0.24f + 0.04f * static_cast<float>(layer)) *
            std::sin(sampleT * 5.2f + u * 3.8f + phaseOffset +
                     static_cast<float>(k) * 1.4f);
        const float lateral = sideSign * (kLateralBase[layer] + lateralWave);
        XMFLOAT3 rightOffset{};
        XMStoreFloat3(&rightOffset, XMVectorScale(rightVec, lateral));
        const float px = sPos.position.x + rightOffset.x;
        const float pz = sPos.position.z + rightOffset.z;
        const float py = SampleGroundY(ctx, px, pz) + kHeightBase[layer] +
                         kHeightRise[layer] * (1.0f - u) +
                         0.09f * std::sin(sampleT * 5.0f + u * kPi + phaseOffset);
        pts.push_back({px, py, pz});
      }
      const XMFLOAT4 headCol =
          (layer == 2)
              ? XMFLOAT4{1.08f, 1.04f, 0.86f, windAlpha * 0.40f}
              : XMFLOAT4{0.92f, 1.06f, 1.18f,
                         windAlpha * (layer == 0 ? 0.58f : 0.46f)};
      const XMFLOAT4 tailCol =
          (layer == 2) ? XMFLOAT4{0.92f, 0.98f, 0.84f, 0.0f}
                       : XMFLOAT4{0.65f, 0.92f, 1.10f, 0.0f};
      UpdateRibbonGeometry(ctx, m_windRibbons[k], pts, camPos, kHeadWidth[layer],
                           0.012f, headCol, tailCol);
    } else if (showAct4Conv) {
      const auto *pageTr =
          ctx.world.Get<components::Transform>(m_pages[k].entity);
      const XMFLOAT3 pStart =
          pageTr ? pageTr->position : XMFLOAT3{0.0f, 2.70f, 0.0f};
      const XMFLOAT3 pEnd{0.0f, 2.70f, 0.0f};
      const float tightScale = 1.0f - 0.55f * Smooth(11.6f, 13.2f, t);
      std::vector<XMFLOAT3> pts;
      pts.reserve(m_windRibbons[k].segmentCount + 1);
      for (size_t i = 0; i <= m_windRibbons[k].segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_windRibbons[k].segmentCount);
        const float env = std::sin(u * kPi);
        const float spiralAngle =
            u * 2.4f * kPi + t * 3.8f +
            static_cast<float>(k) * (2.0f * kPi / 3.0f);
        const float spiralR = 1.15f * env * tightScale;
        const float px =
            pStart.x + (pEnd.x - pStart.x) * u + std::cos(spiralAngle) * spiralR;
        const float py = pStart.y + (pEnd.y - pStart.y) * u +
                         std::sin(spiralAngle * 0.7f) * spiralR * 0.55f;
        const float pz =
            pStart.z + (pEnd.z - pStart.z) * u + std::sin(spiralAngle) * spiralR;
        pts.push_back({px, py, pz});
      }
      UpdateRibbonGeometry(ctx, m_windRibbons[k], pts, camPos, 0.085f, 0.165f,
                           {0.46f, 0.98f, 1.55f, convAlpha * 0.85f},
                           {1.48f, 1.22f, 0.54f, convAlpha * 0.94f});
    }
  }

  const float orbEnv =
      Smooth(12.35f, 13.20f, t) * (1.0f - Smooth(14.55f, 15.65f, t));
  for (size_t r = 0; r < m_orbitalRings.size(); ++r) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_orbitalRings[r].entity);
    if (!mr) {
      continue;
    }
    mr->isVisible = orbEnv > 0.01f;
    if (!mr->isVisible) {
      continue;
    }
    const float radius = (r == 0 ? 1.98f : 2.18f) +
                         Smooth(12.35f, 14.80f, t) * (r == 0 ? 0.42f : 0.56f);
    const float spin =
        (r == 0 ? 0.95f : -1.25f) * t + static_cast<float>(r) * 1.1f;
    const float tiltX = r == 0 ? 0.45f : -0.52f;
    const float tiltZ = r == 0 ? -0.32f : 0.42f;
    const XMMATRIX rot =
        XMMatrixRotationY(spin) * XMMatrixRotationX(tiltX) * XMMatrixRotationZ(tiltZ);
    std::vector<XMFLOAT3> pts;
    pts.reserve(m_orbitalRings[r].segmentCount + 1);
    for (size_t i = 0; i <= m_orbitalRings[r].segmentCount; ++i) {
      const float a = (static_cast<float>(i) /
                       static_cast<float>(m_orbitalRings[r].segmentCount)) *
                      2.0f * kPi;
      XMFLOAT3 p{};
      XMStoreFloat3(&p, XMVector3Transform(
                            XMVectorSet(std::cos(a) * radius, 0.0f,
                                        std::sin(a) * radius, 0.0f),
                            rot));
      pts.push_back({p.x, p.y + 2.70f, p.z});
    }
    const XMFLOAT4 col = (r == 0)
                             ? XMFLOAT4{1.32f, 1.06f, 0.44f, orbEnv * 0.72f}
                             : XMFLOAT4{0.42f, 0.94f, 1.48f, orbEnv * 0.62f};
    const float w = r == 0 ? 0.088f : 0.072f;
    UpdateRibbonGeometry(ctx, m_orbitalRings[r], pts, camPos, w, w, col, col);
  }

  if (auto *shockMr =
          ctx.world.Get<components::MeshRenderer>(m_impactShockRing.entity)) {
    const float shockAge = t - kShotImpactTime;
    shockMr->isVisible = shockAge >= 0.0f && shockAge < 0.42f;
    if (shockMr->isVisible) {
      const auto launchSample =
          m_ballSpline.Evaluate(kShotImpactTime + 0.02f);
      XMVECTOR launchDir = XMLoadFloat3(&launchSample.tangent);
      if (XMVectorGetX(XMVector3LengthSq(launchDir)) < 1.0e-6f) {
        launchDir = XMVectorSet(0.0f, 0.3f, 1.0f, 0.0f);
      }
      launchDir = XMVector3Normalize(launchDir);
      XMVECTOR refUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
      if (std::abs(XMVectorGetX(XMVector3Dot(launchDir, refUp))) > 0.96f) {
        refUp = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
      }
      const XMVECTOR uAxis = XMVector3Normalize(XMVector3Cross(refUp, launchDir));
      const XMVECTOR vAxis = XMVector3Normalize(XMVector3Cross(launchDir, uAxis));

      const XMFLOAT3 teeBallOrigin{teeX, teeGroundY + 0.24f, teeZ};
      const XMVECTOR centerVec = XMVectorAdd(
          XMLoadFloat3(&teeBallOrigin),
          XMVectorScale(launchDir, 0.12f + shockAge * 2.2f));
      const float r = 0.14f + Smooth(0.0f, 0.42f, shockAge) * 1.10f;

      std::vector<XMFLOAT3> pts;
      pts.reserve(m_impactShockRing.segmentCount + 1);
      for (size_t i = 0; i <= m_impactShockRing.segmentCount; ++i) {
        const float ang =
            (static_cast<float>(i) /
             static_cast<float>(m_impactShockRing.segmentCount)) *
            2.0f * kPi;
        const XMVECTOR offset = XMVectorAdd(
            XMVectorScale(uAxis, std::cos(ang) * r),
            XMVectorScale(vAxis, std::sin(ang) * r));
        XMFLOAT3 p{};
        XMStoreFloat3(&p, XMVectorAdd(centerVec, offset));
        pts.push_back(p);
      }
      const float shockFade = 1.0f - Smooth(0.06f, 0.42f, shockAge);
      const float w = 0.095f * (0.35f + 0.65f * shockFade);
      const XMFLOAT4 shockCol{1.45f, 1.28f, 0.72f, shockFade * 0.88f};
      UpdateRibbonGeometry(ctx, m_impactShockRing, pts, camPos, w, w, shockCol,
                           shockCol);
    }
  }

  if (auto *meadowMr =
          ctx.world.Get<components::MeshRenderer>(m_meadowShockRing.entity)) {
    const float shockAge = t - kGlobeAppearTime;
    const bool shockActive = shockAge >= 0.0f && shockAge < 2.65f;
    meadowMr->isVisible = shockActive;
    if (shockActive) {
      const float shockRadius = 6.5f + shockAge * 8.2f;
      std::vector<XMFLOAT3> pts;
      pts.reserve(m_meadowShockRing.segmentCount + 1);
      for (size_t i = 0; i <= m_meadowShockRing.segmentCount; ++i) {
        const float ang =
            (static_cast<float>(i) /
             static_cast<float>(m_meadowShockRing.segmentCount)) *
            2.0f * kPi;
        const float wx = std::cos(ang) * shockRadius;
        const float wz = std::sin(ang) * shockRadius;
        pts.push_back({wx, SampleGroundY(ctx, wx, wz) + 0.34f, wz});
      }
      const float shockFade = Smooth(0.0f, 0.14f, shockAge) *
                              (1.0f - Smooth(0.55f, 2.55f, shockAge));
      const float w = 0.48f * (0.45f + 0.55f * shockFade);
      const XMFLOAT4 goldCol{1.42f, 1.16f, 0.48f, shockFade * 0.84f};
      const XMFLOAT4 cyanCol{0.58f, 1.05f, 1.32f, shockFade * 0.62f};
      UpdateRibbonGeometry(ctx, m_meadowShockRing, pts, camPos, w, w, goldCol,
                           goldCol);
      for (size_t i = 0; i < pts.size(); ++i) {
        const float ang =
            (static_cast<float>(i) /
             static_cast<float>(m_meadowShockRing.segmentCount)) *
            2.0f * kPi;
        const float mix = 0.5f - 0.5f * std::cos(ang);
        const XMFLOAT4 col{
            goldCol.x + (cyanCol.x - goldCol.x) * mix,
            goldCol.y + (cyanCol.y - goldCol.y) * mix,
            goldCol.z + (cyanCol.z - goldCol.z) * mix,
            goldCol.w + (cyanCol.w - goldCol.w) * mix};
        m_meadowShockRing.vertices[i * 2 + 0].color = col;
        m_meadowShockRing.vertices[i * 2 + 1].color = col;
      }
      if (auto *mesh = ctx.resource.GetMesh(m_meadowShockRing.mesh)) {
        mesh->UpdateVertices(ctx.graphics.GetContext(),
                             m_meadowShockRing.vertices);
      }
    }
  }

  if (auto *rayMr =
          ctx.world.Get<components::MeshRenderer>(m_birthSunburstEntity)) {
    const float rayEnv =
        Smooth(13.15f, 13.55f, t) * (1.0f - Smooth(14.65f, 15.65f, t));
    rayMr->isVisible = rayEnv > 0.01f;
    if (rayMr->isVisible) {
      if (auto *rayTr =
              ctx.world.Get<components::Transform>(m_birthSunburstEntity)) {
        const XMFLOAT3 globeCenter{0.0f, 2.70f, 0.0f};
        const XMVECTOR globeVec = XMLoadFloat3(&globeCenter);
        XMVECTOR toCam = XMVectorSubtract(XMLoadFloat3(&camPos), globeVec);
        if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1.0e-4f) {
          toCam = XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
        } else {
          toCam = XMVector3Normalize(toCam);
        }
        XMStoreFloat3(&rayTr->position,
                      XMVectorSubtract(globeVec, XMVectorScale(toCam, 0.55f)));
        const float s = 0.55f + 0.55f * Smooth(13.15f, 14.30f, t);
        rayTr->scale = {s, s, s};
        const XMMATRIX billMat = XMMatrixInverse(
            nullptr, XMMatrixLookAtLH(XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f),
                                      toCam, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)));
        const XMVECTOR billQ = XMQuaternionRotationMatrix(billMat);
        const XMVECTOR spinQ =
            XMQuaternionRotationAxis(toCam, (t - 13.15f) * 0.16f);
        XMStoreFloat4(&rayTr->rotation, XMQuaternionMultiply(billQ, spinQ));
      }
      rayMr->color = {1.0f, 0.94f, 0.80f, rayEnv * 0.48f};
    }
  }

  const float shaftEnv =
      (t < 4.10f) ? Smooth(0.0f, 0.45f, t) * (1.0f - Smooth(2.75f, 3.95f, t))
                  : 0.0f;
  constexpr XMFLOAT3 kShaftCenters[3] = {
      {-4.8f, 4.4f, -45.0f}, {3.8f, 4.9f, -40.5f}, {-1.2f, 5.2f, -34.5f}};
  const XMVECTOR sunAxis =
      XMVector3Normalize(XMVectorSet(0.42f, 0.56f, 0.71f, 0.0f));
  for (size_t s = 0; s < m_sunShafts.size(); ++s) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_sunShafts[s]);
    auto *tr = ctx.world.Get<components::Transform>(m_sunShafts[s]);
    if (!mr || !tr) {
      continue;
    }
    mr->isVisible = shaftEnv > 0.01f;
    if (mr->isVisible) {
      const XMFLOAT3 center = kShaftCenters[s];
      XMVECTOR toCam = XMVectorSubtract(XMLoadFloat3(&camPos),
                                        XMLoadFloat3(&center));
      if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1.0e-4f) {
        toCam = XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
      } else {
        toCam = XMVector3Normalize(toCam);
      }
      XMVECTOR rightVec = XMVector3Cross(sunAxis, toCam);
      if (XMVectorGetX(XMVector3LengthSq(rightVec)) < 1.0e-5f) {
        rightVec = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
      } else {
        rightVec = XMVector3Normalize(rightVec);
      }
      const XMVECTOR fwdVec =
          XMVector3Normalize(XMVector3Cross(rightVec, sunAxis));
      XMMATRIX rot = XMMatrixIdentity();
      rot.r[0] = rightVec;
      rot.r[1] = sunAxis;
      rot.r[2] = fwdVec;
      tr->position = center;
      tr->scale = {1.0f + 0.15f * static_cast<float>(s), 1.0f, 1.0f};
      XMStoreFloat4(&tr->rotation, XMQuaternionRotationMatrix(rot));
      const float pulse =
          0.44f +
          0.08f * std::sin(m_sceneClock * 1.1f + static_cast<float>(s) * 2.1f);
      mr->color = {1.26f, 1.08f, 0.72f, shaftEnv * pulse};
    }
  }
}

void TitleCinematicDirector::UpdateArticlePages(core::GameContext &ctx,
                                                float prevT, float t,
                                                float dt) {
  constexpr float kSectorCenters[3] = {-2.0f * kPi / 3.0f, 2.0f * kPi / 3.0f,
                                       0.0f};
  constexpr float kLateralSwirl[3] = {-3.60f, 4.40f, 0.45f};
  constexpr float kLiftSwirl[3] = {1.10f, 1.35f, 0.35f};
  constexpr float kForwardSwirl[3] = {0.40f, 0.40f, -0.35f};

  const float morph = Smooth(10.85f, 13.20f, t);
  const float handoffFade = 1.0f - Smooth(13.25f, 14.05f, t);
  const float unifiedSpin = 0.35f * Smooth(11.60f, 13.95f, t);
  const XMFLOAT3 targetCenter{0.0f, 2.70f, 0.0f};

  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    auto *tr = ctx.world.Get<components::Transform>(page.entity);
    auto *mr = ctx.world.Get<components::MeshRenderer>(page.entity);
    if (!tr || !mr) {
      continue;
    }

    if (!page.impactTriggered && prevT < page.hitTime && t >= page.hitTime) {
      page.impactTriggered = true;
      page.mesh.TriggerImpact(page.texture.linkCenterUv, 6.8f, 0.18f);
    }

    const float unfold =
        (page.appearStart < 0.0f)
            ? 1.0f
            : Smooth(page.appearStart, page.appearStart + page.appearDuration, t);
    if (unfold <= 0.005f) {
      mr->isVisible = false;
      continue;
    }

    const float emergeGlow =
        (page.appearStart >= 0.0f && unfold < 1.0f) ? std::sin(unfold * kPi)
                                                    : 0.0f;
    const float nearLinkGlow =
        0.72f * std::exp(-std::pow((t - page.hitTime) / 0.55f, 2.0f));
    mr->customFlags = {0.0f, emergeGlow, 0.0f, 0.0f};

    const float pageAlpha =
        (i == 0)
            ? handoffFade *
                  (1.0f - Smooth(6.25f, 6.65f, t) *
                              (1.0f - Smooth(10.55f, 11.15f, t)))
            : handoffFade;
    mr->isVisible = pageAlpha > 0.01f;
    mr->color = {1.0f, 1.0f, 1.0f, pageAlpha};
    mr->articleOverlayUv = {nearLinkGlow, page.texture.linkCenterUv.x,
                            page.texture.linkCenterUv.y, morph};

    const float swirl = std::sin(morph * kPi);
    const float zMorph = (i < 2) ? Smooth(10.50f, 12.65f, t) : morph;
    tr->position = {
        page.restCenter.x + (targetCenter.x - page.restCenter.x) * morph +
            swirl * kLateralSwirl[i],
        page.restCenter.y + (targetCenter.y - page.restCenter.y) * morph +
            swirl * kLiftSwirl[i],
        page.restCenter.z + (targetCenter.z - page.restCenter.z) * zMorph +
            swirl * kForwardSwirl[i]};
    tr->scale = {1.0f, 1.0f, 1.0f};

    const float curYaw = page.yaw * (1.0f - morph) + unifiedSpin * morph;
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, curYaw, 0.0f));

    const float preCurl =
        (i < 2) ? Smooth(page.hitTime + 0.18f, page.hitTime + 1.45f, t) *
                      0.55f * (1.0f - Smooth(10.45f, 11.20f, t))
                : 0.0f;
    if (mr->isVisible) {
      page.mesh.Update(ctx, dt, m_sceneClock, 0.85f, morph, preCurl, unfold,
                       2.38f, kSectorCenters[i]);
    }
  }
}

void TitleCinematicDirector::UpdateShardsAndParticles(
    core::GameContext &ctx, float prevT, float t, float dt,
    const XMFLOAT3 &camPos, const XMFLOAT3 &ballPos, const XMFLOAT3 &ballVel,
    bool ballActive) {
  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 camRot =
      camTr ? camTr->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};

  const float gather = Smooth(11.15f, 13.50f, t);
  const float puzzleMorph = Smooth(9.80f, 12.60f, t);
  const float dragFactor = std::exp(-1.15f * std::max(dt, 0.0f));

  for (size_t i = 0; i < m_shards.size(); ++i) {
    auto &shard = m_shards[i];
    if (t < shard.spawnTime || t >= 13.85f) {
      shard.active = false;
      continue;
    }
    if (!shard.active && prevT < shard.spawnTime && t >= shard.spawnTime) {
      shard.active = true;
      shard.position = shard.origin;
      shard.velocity = shard.initialVelocity;
      shard.angle = 0.0f;
    } else if (!shard.active) {
      shard.active = true;
      const float age = t - shard.spawnTime;
      const float drag = (1.0f - std::exp(-age * 1.15f)) / 1.15f;
      shard.position = {
          shard.origin.x + shard.initialVelocity.x * drag,
          shard.origin.y + shard.initialVelocity.y * drag - 0.32f * age * age,
          shard.origin.z + shard.initialVelocity.z * drag};
      shard.velocity = {shard.initialVelocity.x * std::exp(-age * 1.15f),
                        shard.initialVelocity.y * std::exp(-age * 1.15f) - 1.2f * age,
                        shard.initialVelocity.z * std::exp(-age * 1.15f)};
      shard.angle = age * shard.spinSpeed;
      continue;
    }

    if (dt > 0.0f) {
      const float flutter =
          0.65f * std::sin(t * 4.2f + static_cast<float>(i));
      shard.velocity.x *= dragFactor;
      shard.velocity.y = shard.velocity.y * dragFactor - 1.45f * dt + flutter * dt;
      shard.velocity.z *= dragFactor;
      shard.position.x += shard.velocity.x * dt;
      shard.position.y += shard.velocity.y * dt;
      shard.position.z += shard.velocity.z * dt;
      shard.angle += shard.spinSpeed * dt;
    }
  }

  if (dt > 0.0f && gather < 0.75f) {
    for (size_t i = 0; i < m_shards.size(); ++i) {
      auto &a = m_shards[i];
      if (!a.active) {
        continue;
      }
      for (size_t j = i + 1; j < m_shards.size(); ++j) {
        auto &b = m_shards[j];
        if (!b.active) {
          continue;
        }
        const float dx = b.position.x - a.position.x;
        const float dy = b.position.y - a.position.y;
        const float dz = b.position.z - a.position.z;
        const float minDist = (a.radius + b.radius) * 1.45f;
        if (dx * dx + dy * dy + dz * dz < minDist * minDist) {
          XMFLOAT3 outVa{}, outVb{};
          SolveMomentumCollision(a.position, a.velocity, a.mass, b.position,
                                 b.velocity, b.mass, 0.78f, outVa, outVb);
          a.velocity = outVa;
          b.velocity = outVb;
        }
      }
    }

    if (ballActive) {
      for (auto &shard : m_shards) {
        if (!shard.active) {
          continue;
        }
        const float dx = shard.position.x - ballPos.x;
        const float dy = shard.position.y - ballPos.y;
        const float dz = shard.position.z - ballPos.z;
        if (dx * dx + dy * dy + dz * dz < 1.55f * 1.55f) {
          XMFLOAT3 outBall{}, outShard{};
          SolveMomentumCollision(ballPos, ballVel, 1.0f, shard.position,
                                 shard.velocity, shard.mass, 0.85f, outBall,
                                 outShard);
          shard.velocity = {
              shard.velocity.x + (outShard.x - shard.velocity.x) * 0.45f,
              shard.velocity.y + (outShard.y - shard.velocity.y) * 0.45f,
              shard.velocity.z + (outShard.z - shard.velocity.z) * 0.45f};
        }
      }
    }
  }

  for (size_t i = 0; i < m_shards.size(); ++i) {
    const auto &shard = m_shards[i];
    const bool visible = shard.active && t >= shard.spawnTime && t < 13.85f;
    auto *mr = ctx.world.Get<components::MeshRenderer>(shard.entity);
    auto *tr = ctx.world.Get<components::Transform>(shard.entity);
    if (!mr || !tr) {
      continue;
    }
    mr->isVisible = visible;
    if (!visible) {
      continue;
    }
    const float helixDir = (i % 2 == 0) ? 1.0f : -1.0f;
    const float swirlAngle =
        static_cast<float>(i) * 2.399963f + helixDir * gather * 11.5f;
    const float swirlR =
        (1.0f - gather) * 3.8f + 0.35f * std::sin(gather * kPi);
    const XMFLOAT3 gatherPos{
        std::cos(swirlAngle) * swirlR,
        2.70f + std::sin(gather * kPi + static_cast<float>(i) * 0.4f) *
                    (1.0f - gather) * 1.8f,
        std::sin(swirlAngle) * swirlR};
    tr->position = {shard.position.x + (gatherPos.x - shard.position.x) * gather,
                    shard.position.y + (gatherPos.y - shard.position.y) * gather,
                    shard.position.z + (gatherPos.z - shard.position.z) * gather};
    const float cdx = tr->position.x - camPos.x;
    const float cdy = tr->position.y - camPos.y;
    const float cdz = tr->position.z - camPos.z;
    const float distToCam = std::sqrt(cdx * cdx + cdy * cdy + cdz * cdz);
    const bool strictPondSafe =
        (shard.pageIndex == 0 && t >= 6.50f && t < 10.60f);
    const float minCamDist = strictPondSafe ? 4.80f : 3.65f;
    const float fadeCamDist = strictPondSafe ? 6.20f : 5.20f;
    if (distToCam < minCamDist) {
      mr->isVisible = false;
      continue;
    }
    const float camSafeScale = Smooth(minCamDist, fadeCamDist, distToCam);
    const float pondShardVis =
        (shard.pageIndex == 0)
            ? (1.0f - Smooth(6.40f, 6.80f, t) *
                          (1.0f - Smooth(10.50f, 11.05f, t)))
            : 1.0f;
    if (pondShardVis <= 0.02f) {
      mr->isVisible = false;
      continue;
    }
    const float s = shard.scale * (1.0f - 0.65f * gather) * camSafeScale;
    tr->scale = {s, s * 1.28f, 1.0f};
    const XMVECTOR axis = XMVector3Normalize(XMLoadFloat3(&shard.spinAxis));
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationAxis(axis, shard.angle));
    mr->customFlags = {1.0f, puzzleMorph, 0.0f, 0.0f};
    mr->articleOverlayUv = shard.uvRect;
    mr->color = {1.0f, 1.0f, 1.0f,
                 (1.0f - Smooth(13.35f, 13.85f, t)) * pondShardVis};
  }

  const float grassActive = 1.0f - Smooth(2.9f, 3.6f, t);
  for (size_t i = 0; i < m_grassParticles.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_grassParticles[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_grassParticles[i]);
    if (!mr || !tr) {
      continue;
    }
    if (grassActive <= 0.01f) {
      mr->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float hashA = std::fmod(seed * 0.6180339f, 1.0f);
    const float hashB = std::fmod(seed * 0.3819660f + 0.27f, 1.0f);
    const float phase =
        std::fmod(t * (0.75f + 0.14f * (i % 5)) + hashA, 1.0f);
    mr->isVisible = true;
    mr->color.w = grassActive * std::sin(phase * kPi) * 0.68f;
    const float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
    const float px = camPos.x + sideSign * (0.28f + 1.15f * hashB + 0.55f * phase);
    const float pz =
        std::max(camPos.z + 1.55f + 4.6f * hashA - phase * 0.65f,
                 camPos.z + 1.35f);
    const float py = SampleGroundY(ctx, px, pz) + 0.05f + std::sin(phase * kPi) * (0.22f + 0.28f * hashB);
    tr->position = {px, py, pz};
    const XMVECTOR rollRot = XMQuaternionRotationRollPitchYaw(
        t * (4.0f + (i % 3)) + seed, t * 2.5f + hashB * 6.0f, seed * 0.9f);
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionMultiply(XMLoadFloat4(&camRot), rollRot));
    const float size = 0.026f + 0.011f * (i % 4);
    tr->scale = {size * 0.30f, size * 1.45f, size};
  }

  const float moteEnv = Smooth(0.2f, 1.2f, t) * (1.0f - Smooth(14.5f, 16.5f, t));
  const float stardustEnv =
      Smooth(12.80f, 13.55f, t) * (1.0f - Smooth(14.95f, 16.45f, t));
  for (size_t i = 0; i < m_motes.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_motes[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_motes[i]);
    if (!mr || !tr) {
      continue;
    }
    const float seed = static_cast<float>(i);
    if (i < 48) {
      const float phase =
          std::fmod(t * (0.14f + 0.02f * (i % 5)) + seed * 0.37f, 1.0f);
      const float alpha = moteEnv * std::sin(phase * kPi) * 0.48f;
      mr->isVisible = alpha > 0.01f;
      mr->color.w = alpha;
      if (mr->isVisible) {
        const float xOff = (static_cast<float>(i % 12) - 5.5f) * 0.85f +
                           0.4f * std::sin(t * 1.4f + seed);
        const float zOff = 2.0f + static_cast<float>(i % 6) * 2.2f;
        tr->position = {camPos.x + xOff,
                        std::max(0.2f, camPos.y - 0.5f + phase * 3.0f),
                        camPos.z + zOff};
        tr->rotation = camRot;
        const float sz = 0.032f + 0.015f * (i % 3);
        tr->scale = {sz, sz, sz};
      }
    } else {
      const size_t local = i - 48;
      const float life =
          std::fmod(std::max(0.0f, t - 12.80f) * (0.28f + 0.03f * (local % 4)) +
                        static_cast<float>(local) * 0.19f,
                    1.0f);
      const float twinkle = 0.55f + 0.45f * std::sin(t * 7.5f + seed * 1.7f);
      const float alpha = stardustEnv * std::sin(life * kPi) * twinkle * 0.88f;
      mr->isVisible = alpha > 0.01f && t >= 12.80f;
      mr->color.w = alpha;
      if (mr->isVisible) {
        const float orbitAngle =
            seed * 2.4f + t * (1.20f + 0.15f * static_cast<float>(local % 4));
        const float orbitRadius = 1.95f + 1.65f * life;
        tr->position = {
            std::cos(orbitAngle) * orbitRadius,
            2.70f - 0.85f + 3.10f * life,
            std::sin(orbitAngle) * orbitRadius};
        tr->rotation = camRot;
        const float sz = (0.048f + 0.016f * (local % 3)) * std::sin(life * kPi);
        tr->scale = {sz, sz, sz};
      }
    }
  }

  const XMFLOAT3 skipOrigins[2] = {
      {0.65f, m_refs.terrainLayout.pondWaterLevelY + 0.06f, -27.7f},
      {1.68f, m_refs.terrainLayout.pondWaterLevelY + 0.06f, -24.5f},
  };
  const float skipTimes[2] = {kWaterSkip1Time, kWaterSkip2Time};
  const float skipYaw[2] = {0.31f, 0.19f};
  const XMMATRIX camRotMat = XMMatrixRotationQuaternion(XMLoadFloat4(&camRot));
  const XMVECTOR camRight = XMVector3Normalize(camRotMat.r[0]);
  const XMVECTOR camUp = XMVector3Normalize(camRotMat.r[1]);

  for (size_t i = 0; i < m_waterDrops.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_waterDrops[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_waterDrops[i]);
    if (!mr || !tr) {
      continue;
    }
    const size_t group = i / 32;
    const size_t localIdx = i % 32;
    const float skipAge = t - skipTimes[group];
    const float maxLife = (group == 0) ? 1.15f : 1.05f;
    const bool active = skipAge >= 0.0f && skipAge < maxLife;
    mr->isVisible = active;
    if (!active) {
      continue;
    }

    const bool isMist = (localIdx % 5 == 0);
    const bool isSparkle = (!isMist && (localIdx % 2 == 0));
    const float fade = 1.0f - Smooth(0.18f, maxLife, skipAge);
    mr->color.w = isMist ? fade * 0.18f : fade * (isSparkle ? 0.78f : 0.62f);

    const float u = static_cast<float>(localIdx) / 31.0f;
    const float fan =
        (u - 0.5f) * 2.36f +
        0.24f * std::sin(static_cast<float>(localIdx) * 2.399963f);
    const float az = skipYaw[group] + fan;
    const float speed =
        (isMist ? 1.6f : 2.8f) + static_cast<float>(localIdx % 6) * 0.62f;
    const float vy0 =
        (isMist ? 0.65f : 3.2f) + static_cast<float>(localIdx % 5) * 0.62f;

    const float vx = std::sin(az) * speed;
    const float vz = std::cos(az) * speed;
    const float vy = vy0 - 9.2f * skipAge;
    const XMFLOAT3 &origin = skipOrigins[group];
    tr->position = {origin.x + vx * skipAge,
                    origin.y + vy0 * skipAge - 4.6f * skipAge * skipAge,
                    origin.z + vz * skipAge};

    if (isMist) {
      tr->rotation = camRot;
      const float sz = 0.16f + Smooth(0.0f, maxLife, skipAge) * 0.20f;
      tr->scale = {sz, sz, sz};
    } else {
      const XMVECTOR velVec = XMVectorSet(vx, vy, vz, 0.0f);
      const float vxCam = XMVectorGetX(XMVector3Dot(velVec, camRight));
      const float vyCam = XMVectorGetX(XMVector3Dot(velVec, camUp));
      const float zRoll = std::atan2(-vxCam, vyCam);
      XMStoreFloat4(
          &tr->rotation,
          XMQuaternionRotationAxis(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), zRoll));
      const float sz = (0.032f + 0.012f * (localIdx % 4)) * (0.65f + 0.50f * fade);
      if (isSparkle) {
        tr->scale = {sz * 0.55f, sz * 2.25f, sz * 0.55f};
      } else {
        tr->scale = {sz * 0.85f, sz * 1.45f, sz * 0.85f};
      }
    }
  }

  for (size_t g = 0; g < 2; ++g) {
    UpdateWaterCrown(ctx, m_waterCrowns[g], skipOrigins[g], t - skipTimes[g],
                     g == 0 ? 1.0f : 0.88f);
  }

  for (size_t r = 0; r < m_waterRings.size(); ++r) {
    const size_t group = r / 2;
    const size_t ringInGroup = r % 2;
    const float ringAge =
        (t - skipTimes[group]) - static_cast<float>(ringInGroup) * 0.16f;
    const bool ringActive = ringAge >= 0.0f && ringAge < 1.05f;
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_waterRings[r]);
    auto *tr = ctx.world.Get<components::Transform>(m_waterRings[r]);
    if (!mr || !tr) {
      continue;
    }
    mr->isVisible = ringActive;
    if (ringActive) {
      const float ringFade = 1.0f - Smooth(0.18f, 1.05f, ringAge);
      const float dia = 0.42f + Smooth(0.0f, 1.05f, ringAge) * 1.45f;
      mr->color = {0.88f, 0.96f, 1.0f, ringFade * (group == 0 ? 0.50f : 0.44f)};
      tr->position = {skipOrigins[group].x,
                      m_refs.terrainLayout.pondWaterLevelY + 0.03f,
                      skipOrigins[group].z};
      tr->rotation = {0.0f, 0.0f, 0.0f, 1.0f};
      tr->scale = {dia, 0.02f, dia};
    }
  }

  for (size_t b = 0; b < m_bursts.size(); ++b) {
    const auto &burst = m_bursts[b];
    const bool isFinale = (b == 4);
    const float age = t - burst.triggerTime;
    const bool active = age >= 0.0f && age < (isFinale ? 1.35f : 1.15f);
    const float fade =
        active ? (1.0f - Smooth(0.20f, isFinale ? 1.35f : 1.15f, age)) : 0.0f;
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(burst.halo)) {
      mr->isVisible = active;
      mr->color = {burst.color.x, burst.color.y, burst.color.z,
                   fade * (isFinale ? 0.62f : 0.46f)};
    }
    if (auto *tr = ctx.world.Get<components::Transform>(burst.halo)) {
      XMFLOAT3 haloCenter = burst.center;
      if (isFinale) {
        XMVECTOR toCam = XMVectorSubtract(XMLoadFloat3(&camPos),
                                          XMLoadFloat3(&burst.center));
        if (XMVectorGetX(XMVector3LengthSq(toCam)) > 1.0e-4f) {
          toCam = XMVector3Normalize(toCam);
          XMStoreFloat3(&haloCenter,
                        XMVectorAdd(XMLoadFloat3(&burst.center),
                                    XMVectorScale(toCam, 1.80f)));
        }
      }
      tr->position = haloCenter;
      tr->rotation = camRot;
      const float r = isFinale ? (1.55f + std::max(age, 0.0f) * 2.90f)
                               : (0.35f + std::max(age, 0.0f) * 2.25f);
      tr->scale = {r, r, r};
    }
    for (size_t s = 0; s < burst.sparks.size(); ++s) {
      auto *mr = ctx.world.Get<components::MeshRenderer>(burst.sparks[s]);
      auto *tr = ctx.world.Get<components::Transform>(burst.sparks[s]);
      if (!mr || !tr) {
        continue;
      }
      mr->isVisible = active;
      mr->color = {burst.color.x, burst.color.y, burst.color.z, fade * 0.88f};
      if (active) {
        const float a = static_cast<float>(s) * 2.399963f;
        const float v = (isFinale ? 2.6f : 2.4f) + static_cast<float>(s % 5) * 0.85f;
        const float baseR = isFinale ? 1.82f : 0.0f;
        tr->position = {
            burst.center.x + std::cos(a) * (baseR + v * age),
            burst.center.y + std::sin(a) * (baseR * 0.75f + v * age) -
                1.4f * age * age,
            burst.center.z - (isFinale ? 1.35f : 0.0f) +
                std::sin(a * 1.7f) * (isFinale ? 0.6f : 1.4f * age)};
        tr->rotation = camRot;
        const float baseSz = isFinale ? 0.19f : (b == 0 ? 0.085f : 0.14f);
        const float varSz = (b == 0 ? 0.028f : 0.05f) * static_cast<float>(s % 3);
        const float sz = (baseSz + varSz) * fade;
        tr->scale = {sz, sz, sz};
      }
    }
  }

  const float divotAge = t - kShotImpactTime;
  const bool divotActive = divotAge >= 0.0f && divotAge < 1.10f;
  const float divotTeeX = m_refs.terrainLayout.teePositionXZ.x;
  const float divotTeeZ = m_refs.terrainLayout.teePositionXZ.y;
  const float divotBaseY = SampleGroundY(ctx, divotTeeX, divotTeeZ) + 0.08f;
  for (size_t i = 0; i < m_divotParticles.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_divotParticles[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_divotParticles[i]);
    if (!mr || !tr) {
      continue;
    }
    mr->isVisible = divotActive;
    if (!divotActive) {
      continue;
    }
    const bool isMist = (i >= 22);
    const float dTime = divotAge + 0.045f;
    const float divotFade = 1.0f - Smooth(0.25f, 1.10f, divotAge);
    mr->color.w = divotFade * (isMist ? 0.42f : 0.92f);
    const float spreadAngle =
        ((static_cast<float>(i % 7) - 3.0f) / 3.0f) * 0.72f + 0.20f;
    const float speed =
        (isMist ? 1.9f : 3.3f) + static_cast<float>(i % 5) * 0.75f;
    const float vy = (isMist ? 2.4f : 4.3f) + static_cast<float>(i % 4) * 0.65f;
    tr->position = {divotTeeX + std::sin(spreadAngle) * speed * dTime,
                    divotBaseY + vy * dTime - 6.2f * dTime * dTime * 0.5f,
                    divotTeeZ + std::cos(spreadAngle) * speed * dTime};
    const XMVECTOR roll = XMQuaternionRotationAxis(
        XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), dTime * (isMist ? 1.2f : 8.5f) + static_cast<float>(i));
    XMStoreFloat4(&tr->rotation, XMQuaternionMultiply(XMLoadFloat4(&camRot), roll));
    if (isMist) {
      const float sz = 0.16f + Smooth(0.0f, 1.10f, divotAge) * 0.26f;
      tr->scale = {sz, sz, sz};
    } else {
      const float sz = (0.06f + 0.02f * (i % 3)) * (0.5f + 0.5f * divotFade);
      tr->scale = {sz, sz * 0.48f, sz};
    }
  }

  for (size_t i = 0; i < m_archPulses.size(); ++i) {
    const size_t a = i / 4;
    const size_t j = i % 4;
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_archPulses[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_archPulses[i]);
    if (!mr || !tr || a >= 2) {
      continue;
    }
    const float startT = m_pages[a].hitTime;
    const float archGrow = Smooth(startT, startT + 0.58f, t);
    const float archFade = 1.0f - Smooth(12.2f, 13.4f, t);
    const float rawPhase =
        std::fmod(std::max(0.0f, t - startT) * 0.85f + static_cast<float>(j) * 0.25f, 1.0f);
    const bool pulseVisible =
        (t >= startT && t < 13.4f && archFade > 0.01f && rawPhase <= archGrow);
    mr->isVisible = pulseVisible;
    if (pulseVisible) {
      const float u = std::clamp(rawPhase, 0.0f, 1.0f);
      const XMFLOAT3 &pA = m_pages[a].hitWorldPos;
      const XMFLOAT3 &pB = m_pages[a + 1].hitWorldPos;
      tr->position = {pA.x + (pB.x - pA.x) * u,
                      pA.y + (pB.y - pA.y) * u + std::sin(u * kPi) * 2.1f,
                      pA.z + (pB.z - pA.z) * u};
      tr->rotation = camRot;
      const float sz = 0.14f + 0.14f * std::sin(u * kPi);
      tr->scale = {sz, sz, sz};
      const float mixGold = u;
      mr->color = {0.48f + 0.85f * mixGold, 0.96f + 0.18f * mixGold,
                   1.45f - 0.85f * mixGold,
                   archFade * std::sin(u * kPi) * 0.95f};
    }
  }

  const float cupGroundY = SampleGroundY(ctx, 0.0f, 0.0f) + 0.18f;
  for (size_t r = 0; r < m_cupRings.size(); ++r) {
    const float cupAge = t - kGlobeAppearTime - static_cast<float>(r) * 0.25f;
    const bool cupActive = cupAge >= 0.0f && cupAge < 1.60f;
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_cupRings[r]);
    auto *tr = ctx.world.Get<components::Transform>(m_cupRings[r]);
    if (!mr || !tr) {
      continue;
    }
    mr->isVisible = cupActive;
    if (cupActive) {
      const float cupFade = 1.0f - Smooth(0.30f, 1.60f, cupAge);
      const float dia = 1.0f + Smooth(0.0f, 1.60f, cupAge) * 2.6f;
      mr->color.w = cupFade * (r == 0 ? 0.88f : 0.72f);
      tr->position = {0.0f, cupGroundY, 0.0f};
      tr->rotation = {0.0f, 0.0f, 0.0f, 1.0f};
      tr->scale = {dia, 0.02f, dia};
    }
  }

  const XMVECTOR sunDir = XMVector3Normalize(XMVectorSet(0.42f, 0.56f, 0.71f, 0.0f));
  const XMVECTOR camFwdVec = XMVector3Normalize(camRotMat.r[2]);
  const float sunCos = XMVectorGetX(XMVector3Dot(camFwdVec, sunDir));
  const float flareEnv =
      Smooth(0.60f, 0.90f, sunCos) * (1.0f - Smooth(14.6f, 15.8f, t));
  constexpr float kGhostT[6] = {0.0f, 0.34f, 0.68f, 1.18f, 1.48f, 1.82f};
  constexpr float kFlareScales[6] = {0.34f, 0.09f, 0.065f, 0.050f, 0.11f, 0.075f};
  constexpr float kFlareAlphas[6] = {0.22f, 0.16f, 0.14f, 0.18f, 0.14f, 0.13f};
  if (flareEnv <= 0.01f) {
    for (const auto e : m_lensFlares) {
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
        mr->isVisible = false;
      }
    }
  } else {
    constexpr float kPlaneDist = 0.90f;
    const XMVECTOR eyeVec = XMLoadFloat3(&camPos);
    const XMVECTOR pSun = XMVectorAdd(
        eyeVec, XMVectorScale(sunDir, kPlaneDist / std::max(sunCos, 0.25f)));
    const XMVECTOR pCenter =
        XMVectorAdd(eyeVec, XMVectorScale(camFwdVec, kPlaneDist));
    const XMVECTOR streakRot = XMQuaternionMultiply(
        XMQuaternionRotationAxis(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
                                 kPi * 0.5f),
        XMLoadFloat4(&camRot));
    for (size_t f = 0; f < m_lensFlares.size(); ++f) {
      auto *mr = ctx.world.Get<components::MeshRenderer>(m_lensFlares[f]);
      auto *tr = ctx.world.Get<components::Transform>(m_lensFlares[f]);
      if (!mr || !tr) {
        continue;
      }
      mr->isVisible = true;
      mr->color.w = flareEnv * kFlareAlphas[f];
      const XMVECTOR ghostPos = XMVectorLerp(pSun, pCenter, kGhostT[f]);
      XMStoreFloat3(&tr->position, ghostPos);
      if (f == 0) {
        XMStoreFloat4(&tr->rotation, streakRot);
        tr->scale = {0.016f, kFlareScales[0], 0.016f};
      } else {
        tr->rotation = camRot;
        const float sz = kFlareScales[f];
        tr->scale = {sz, sz, sz};
      }
    }
  }

  if (auto *glintMr = ctx.world.Get<components::MeshRenderer>(m_ballGlintEntity)) {
    const bool glintActive = ballActive && t >= kShotImpactTime && t <= 13.15f;
    glintMr->isVisible = glintActive;
    if (glintActive) {
      glintMr->color.w = 0.36f * (1.0f - Smooth(12.60f, 13.15f, t));
      if (auto *glintTr = ctx.world.Get<components::Transform>(m_ballGlintEntity)) {
        glintTr->position = ballPos;
        glintTr->rotation = camRot;
        const float sz = 0.22f + 0.06f * std::sin(t * 14.0f);
        glintTr->scale = {sz, sz, sz};
      }
    }
  }
}

void TitleCinematicDirector::UpdateGrassWindAndImpulses(
    core::GameContext &ctx, float prevT, float t, float dt,
    const XMFLOAT3 &camPos, const XMFLOAT3 &camFwd, const XMFLOAT3 &ballPos,
    bool ballActive) {
  components::TitleGrassGust gust;
  gust.active = true;
  if (const auto *last = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust.previous = last->current;
    gust.previousDirection = last->direction;
    gust.previousBallGust = last->ballGust;
  }

  const float camWindStrength =
      Smooth(0.0f, 0.5f, t) * (1.0f - Smooth(3.2f, 4.4f, t)) +
      0.55f * Smooth(6.4f, 6.9f, t) * (1.0f - Smooth(8.0f, 9.0f, t));
  gust.current = {camPos.x, camPos.z, camWindStrength, 1.55f};
  gust.direction = {camFwd.x, camFwd.z, 0.95f, 1.75f};

  float ballGustStrength = 0.0f;
  if (ballActive) {
    const float groundBelow = SampleGroundY(ctx, ballPos.x, ballPos.z);
    const float clearance = ballPos.y - groundBelow;
    if (clearance < 3.0f) {
      ballGustStrength = std::clamp(1.0f - clearance / 3.0f, 0.0f, 1.0f);
    }
  }
  gust.ballGust = {ballPos.x, ballPos.z, ballGustStrength, 2.2f};
  if (t >= kGlobeAppearTime && t < kGlobeAppearTime + 2.85f) {
    const float shockAge = t - kGlobeAppearTime;
    const float shockRadius = 6.5f + shockAge * 8.2f;
    const float shockStrength =
        Smooth(0.0f, 0.14f, shockAge) *
        (1.0f - Smooth(0.85f, 2.75f, shockAge)) * 1.25f;
    gust.ballGust = {0.0f, 0.0f, shockStrength, -shockRadius};
  }

  if (dt == 0.0f) {
    gust.previous = gust.current;
    gust.previousDirection = gust.direction;
    gust.previousBallGust = gust.ballGust;
  }
  ctx.world.SetGlobal(gust);

  if (prevT < kShotImpactTime && t >= kShotImpactTime) {
    components::GrassImpulse imp;
    imp.kind = components::GrassImpulseKind::Swing;
    const float teeX = m_refs.terrainLayout.teePositionXZ.x;
    const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
    imp.position = {teeX, SampleGroundY(ctx, teeX, teeZ), teeZ};
    imp.direction = {0.20f, 0.98f};
    imp.strength = 1.0f;
    game::systems::AddGrassImpulse(ctx, imp);
  }
  if (prevT < kGlobeAppearTime && t >= kGlobeAppearTime) {
    components::GrassImpulse imp;
    imp.kind = components::GrassImpulseKind::CupIn;
    imp.position = {0.0f, SampleGroundY(ctx, 0.0f, 0.0f), 0.0f};
    imp.direction = {0.0f, 1.0f};
    imp.strength = 1.0f;
    game::systems::AddGrassImpulse(ctx, imp);
  }
}

void TitleCinematicDirector::UpdatePostProcess(core::GameContext &ctx, float t) {
  if (!ctx.postProcess) {
    return;
  }
  const float dawnMix = 1.0f - Smooth(2.2f, 4.2f, t);
  const float endMix = Smooth(13.8f, 15.6f, t);
  const float climaxBell =
      Smooth(12.20f, 13.35f, t) * (1.0f - Smooth(14.35f, 15.95f, t));

  const float skyR = 1.00f + 0.03f * dawnMix;
  const float skyG = 1.01f;
  const float skyB = 0.96f + 0.06f * (1.0f - dawnMix);
  const XMFLOAT3 baseTint{skyR + (1.0f - skyR) * endMix,
                          skyG + (1.0f - skyG) * endMix,
                          skyB + (1.0f - skyB) * endMix};
  const XMFLOAT3 tint{baseTint.x + 0.045f * climaxBell,
                      baseTint.y + 0.018f * climaxBell,
                      baseTint.z - 0.032f * climaxBell};

  const float sat = (1.10f - 0.02f * (1.0f - dawnMix)) * (1.0f - endMix) + 1.04f * endMix;
  const float contrast = 1.05f * (1.0f - endMix) + 1.02f * endMix;
  const float vignette = (0.28f - 0.06f * (1.0f - dawnMix)) * (1.0f - endMix) + 0.18f * endMix;

  const auto cuePulse = [t](float start, float rate) {
    if (t < start) {
      return 0.0f;
    }
    const float age = t - start;
    return std::min(age / 0.05f, 1.0f) * std::exp(-age * rate);
  };
  const float impactPulse = std::max(
      {cuePulse(kShotImpactTime, 3.2f), cuePulse(5.80f, 3.4f),
       cuePulse(kWaterSkip1Time, 3.6f), cuePulse(kWaterSkip2Time, 3.6f),
       cuePulse(8.65f, 3.4f), cuePulse(10.60f, 3.2f),
       cuePulse(kGlobeAppearTime, 2.2f)});
  const float glideBlur =
      0.36f * Smooth(0.15f, 0.85f, t) * (1.0f - Smooth(2.55f, 3.35f, t));
  const float radialBlur = std::clamp(
      (glideBlur + 0.36f * impactPulse) * (1.0f - endMix), 0.0f, 0.55f);
  const float chroma = std::clamp(0.006f * impactPulse * (1.0f - endMix), 0.0f, 0.012f);

  const float baseBloom = 0.22f * (1.0f - endMix) + 0.18f * endMix;
  const float bloom =
      baseBloom + 0.20f * impactPulse * (1.0f - endMix) + 0.065f * climaxBell;
  const float bloomThresh = 0.86f * (1.0f - endMix) + 0.96f * endMix;
  const float bloomSpread = (1.35f + 0.35f * impactPulse) * (1.0f - endMix) + 1.15f * endMix;

  ctx.postProcess->SetColorGrading(tint, 1.0f, sat, contrast);
  ctx.postProcess->SetVignette(vignette, 0.74f, 0.48f);
  ctx.postProcess->SetBloom(bloom, bloomThresh, bloomSpread);
  ctx.postProcess->SetCinematicEffects(radialBlur, chroma);
}

void TitleCinematicDirector::ResetTitlePostProcess(core::GameContext &ctx) {
  if (!ctx.postProcess) {
    return;
  }
  ctx.postProcess->SetColorGrading({1.0f, 1.0f, 1.0f}, 1.0f, 1.04f, 1.02f);
  ctx.postProcess->SetVignette(0.18f, 0.75f, 0.48f);
  ctx.postProcess->SetBloom(0.18f, 0.96f, 1.15f);
  ctx.postProcess->SetCinematicEffects(0.0f, 0.0f);
}

void TitleCinematicDirector::UpdateAudioCues(core::GameContext &ctx,
                                             float prevT, float t) {
  const auto fire = [&](float cueTime, const char *file, float volume) {
    if (prevT < cueTime && t >= cueTime) {
      if (ctx.audio) {
        ctx.audio->PlaySE(ctx, file, volume);
      }
      TitleFrameCapture::Instance().RecordAudioEvent(t, file, volume);
    }
  };
  fire(3.55f, "se_shot_charge.mp3", game::sound_volume::kShotChargeStart);
  fire(kShotImpactTime, "se_shot_hard.mp3", game::sound_volume::kShotHardHit);
  fire(kShotImpactTime, "se_judge_perfect.mp3",
       game::sound_volume::kTargetReached);
  fire(5.80f, "se_warp.mp3", game::sound_volume::kWarp);
  fire(6.22f, "se_judge_nice.mp3", 0.32f);
  fire(kWaterSkip1Time, "se_Fairway.mp3", game::sound_volume::kTerrainLanding);
  fire(kWaterSkip2Time, "se_Green.mp3",
       game::sound_volume::kTerrainLanding * 0.9f);
  fire(8.65f, "se_warp.mp3", game::sound_volume::kWarp);
  fire(9.07f, "se_judge_great.mp3", 0.36f);
  fire(10.60f, "se_warp.mp3", game::sound_volume::kWarp);
  fire(12.60f, "se_shot_charge.mp3", 0.42f);
  fire(kGlobeAppearTime + 0.1f, "se_cupin.mp3", game::sound_volume::kCupIn);
  fire(kGlobeAppearTime + 0.25f, "se_holeInOne.mp3",
       game::sound_volume::kCupIn);
}

void TitleCinematicDirector::ApplyUiReveal(core::GameContext &ctx,
                                           float reveal) {
  for (const auto e : m_refs.fadeTexts) {
    if (auto *ui = ctx.world.Get<components::UIText>(e)) {
      ui->opacity = reveal;
    }
  }
  for (const auto e : m_refs.fadeImages) {
    if (auto *ui = ctx.world.Get<components::UIImage>(e)) {
      ui->opacity = reveal;
    }
  }
}

void TitleCinematicDirector::UpdateRibbonGeometry(
    core::GameContext &ctx, RibbonStrip &ribbon,
    const std::vector<DirectX::XMFLOAT3> &points,
    const DirectX::XMFLOAT3 &camPos, float headWidth, float tailWidth,
    const DirectX::XMFLOAT4 &headColor, const DirectX::XMFLOAT4 &tailColor) {
  if (points.size() < 2) {
    return;
  }
  const size_t n = points.size();
  const XMVECTOR cam = XMLoadFloat3(&camPos);
  for (size_t i = 0; i < n; ++i) {
    const float u = static_cast<float>(i) / static_cast<float>(n - 1);
    const XMFLOAT3 &p = points[i];
    const XMFLOAT3 &pPrev = points[i > 0 ? i - 1 : i];
    const XMFLOAT3 &pNext = points[i + 1 < n ? i + 1 : i];
    XMVECTOR tang = XMVectorSubtract(XMLoadFloat3(&pNext), XMLoadFloat3(&pPrev));
    if (XMVectorGetX(XMVector3LengthSq(tang)) < 1.0e-8f) {
      tang = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    } else {
      tang = XMVector3Normalize(tang);
    }
    XMVECTOR toCam = XMVectorSubtract(cam, XMLoadFloat3(&p));
    if (XMVectorGetX(XMVector3LengthSq(toCam)) < 1.0e-6f) {
      toCam = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    } else {
      toCam = XMVector3Normalize(toCam);
    }
    XMVECTOR side = XMVector3Cross(tang, toCam);
    if (XMVectorGetX(XMVector3LengthSq(side)) < 1.0e-6f) {
      side = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    } else {
      side = XMVector3Normalize(side);
    }

    const float halfW = 0.5f * (headWidth + (tailWidth - headWidth) * u);
    const XMVECTOR pv = XMLoadFloat3(&p);
    XMFLOAT4 col{headColor.x + (tailColor.x - headColor.x) * u,
                 headColor.y + (tailColor.y - headColor.y) * u,
                 headColor.z + (tailColor.z - headColor.z) * u,
                 headColor.w + (tailColor.w - headColor.w) * u};

    XMStoreFloat3(&ribbon.vertices[i * 2 + 0].position,
                  XMVectorSubtract(pv, XMVectorScale(side, halfW)));
    XMStoreFloat3(&ribbon.vertices[i * 2 + 1].position,
                  XMVectorAdd(pv, XMVectorScale(side, halfW)));
    ribbon.vertices[i * 2 + 0].color = col;
    ribbon.vertices[i * 2 + 1].color = col;
  }
  if (auto *mesh = ctx.resource.GetMesh(ribbon.mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), ribbon.vertices);
  }
}

TitleCinematicDirector::WaterCrown TitleCinematicDirector::CreateWaterCrown(
    core::GameContext &ctx, resources::ShaderHandle shader) {
  constexpr int kCrownRings = 3;
  constexpr int kCrownSlices = 32;
  constexpr int stride = kCrownSlices + 1;
  WaterCrown crown;
  crown.vertices.resize(static_cast<size_t>(kCrownRings) * stride);
  const float ringUvX[kCrownRings] = {0.16f, 0.50f, 0.90f};
  for (int r = 0; r < kCrownRings; ++r) {
    for (int c = 0; c <= kCrownSlices; ++c) {
      const float v =
          static_cast<float>(c) / static_cast<float>(kCrownSlices);
      const size_t idx = static_cast<size_t>(r) * stride + c;
      auto &vert = crown.vertices[idx];
      vert.position = {0.0f, 0.0f, 0.0f};
      vert.normal = {0.0f, 1.0f, 0.0f};
      vert.texCoord = {ringUvX[r], v};
      vert.color = {0.82f, 0.95f, 1.06f, 0.0f};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, 0.0f, 1.0f};
    }
  }
  std::vector<uint32_t> indices;
  indices.reserve((kCrownRings - 1) * kCrownSlices * 6);
  for (int r = 0; r < kCrownRings - 1; ++r) {
    for (int c = 0; c < kCrownSlices; ++c) {
      const uint32_t i00 = static_cast<uint32_t>(r * stride + c);
      const uint32_t i10 = i00 + 1u;
      const uint32_t i01 = i00 + static_cast<uint32_t>(stride);
      const uint32_t i11 = i01 + 1u;
      indices.push_back(i00);
      indices.push_back(i01);
      indices.push_back(i10);
      indices.push_back(i10);
      indices.push_back(i01);
      indices.push_back(i11);
    }
  }
  crown.mesh = ctx.resource.CreateDynamicSkinnedMesh(crown.vertices, indices);
  crown.entity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(crown.entity);
  auto &mr = ctx.world.Add<components::MeshRenderer>(crown.entity);
  mr.mesh = crown.mesh;
  mr.shader = shader;
  mr.isTransparent = true;
  mr.blendMode = components::BlendMode::Add;
  mr.twoSided = true;
  mr.castShadow = false;
  mr.boundsScale = 8.0f;
  mr.keepsVisibleAtDistance = true;
  mr.isVisible = false;
  return crown;
}

void TitleCinematicDirector::UpdateWaterCrown(core::GameContext &ctx,
                                              WaterCrown &crown,
                                              const XMFLOAT3 &origin, float age,
                                              float scale) {
  auto *mr = ctx.world.Get<components::MeshRenderer>(crown.entity);
  if (!mr) {
    return;
  }
  constexpr float kMaxAge = 0.46f;
  const bool visible = age >= 0.0f && age < kMaxAge;
  mr->isVisible = visible;
  if (!visible) {
    return;
  }

  constexpr int kCrownRings = 3;
  constexpr int kCrownSlices = 32;
  constexpr int stride = kCrownSlices + 1;
  const float u = std::clamp(age / kMaxAge, 0.0f, 1.0f);
  const float rise = std::sin(u * kPi);
  const float fade = 1.0f - Smooth(0.22f, kMaxAge, age);
  const float baseR = (0.20f + age * 1.45f) * scale;
  const float topR = (baseR + (0.28f + u * 0.40f) * scale);

  for (int c = 0; c <= kCrownSlices; ++c) {
    const float ang =
        static_cast<float>(c) * (2.0f * kPi / static_cast<float>(kCrownSlices));
    const float cosA = std::cos(ang);
    const float sinA = std::sin(ang);
    const float lobe = 0.5f + 0.5f * std::cos(ang * 9.0f + age * 4.5f);

    const float radii[kCrownRings] = {
        baseR,
        baseR + (topR - baseR) * 0.56f,
        topR * (1.0f + 0.14f * lobe),
    };
    const float heights[kCrownRings] = {
        origin.y - 0.01f,
        origin.y + (0.20f + 0.14f * lobe) * rise * scale,
        origin.y + (0.36f + 0.28f * lobe) * rise * scale,
    };

    for (int r = 0; r < kCrownRings; ++r) {
      const size_t idx = static_cast<size_t>(r) * stride + c;
      auto &v = crown.vertices[idx];
      v.position = {origin.x + cosA * radii[r], heights[r],
                    origin.z + sinA * radii[r]};
      v.normal = {cosA, 0.35f, sinA};
      v.color = {0.85f, 1.02f, 1.18f, fade * (r == 2 ? 0.48f : 0.72f)};
    }
  }
  if (auto *mesh = ctx.resource.GetMesh(crown.mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), crown.vertices);
  }
}

void TitleCinematicDirector::SkipToEnd(core::GameContext &ctx) {
  if (m_finished) {
    return;
  }
  m_time = kDuration;
  TitleFrameCapture::Instance().SetTimelineTime(m_time);

  if (auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity)) {
    camTr->position = {0.0f, 4.20f, -12.0f};
    const XMMATRIX view = XMMatrixLookAtLH(
        XMLoadFloat3(&camTr->position), XMVectorSet(0.0f, 2.50f, 0.0f, 1.0f),
        XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
    XMStoreFloat4(&camTr->rotation,
                  XMQuaternionRotationMatrix(XMMatrixInverse(nullptr, view)));
  }
  if (auto *cam = ctx.world.Get<components::Camera>(m_refs.cameraEntity)) {
    cam->fov = XMConvertToRadians(45.0f);
  }
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    globe->scale = {3.42f, 3.42f, 3.42f};
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    mr->isVisible = true;
    mr->articleOverlayUv = {0.0f, 0.0f, 0.0f, 0.0f};
  }
  if (auto *tee = ctx.world.Get<components::Transform>(m_refs.teeLoEntity)) {
    tee->position = {0.0f, 0.5f, 0.0f};
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    mr->isVisible = true;
  }
  if (auto *shadowFocusTr =
          ctx.world.Get<components::Transform>(m_refs.shadowFocusEntity)) {
    shadowFocusTr->position = {0.0f, 2.70f, 0.0f};
  }
  if (auto *gust = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust->active = true;
    gust->current = {0.0f, 0.0f, 0.0f, 1.0f};
    gust->ballGust = {0.0f, 0.0f, 0.0f, 1.0f};
    gust->previous = gust->current;
    gust->previousBallGust = gust->ballGust;
  }

  for (auto &page : m_pages) {
    page.mesh.ResetCloth();
    page.impactTriggered = false;
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(page.entity)) {
      mr->isVisible = false;
    }
  }
  for (auto &shard : m_shards) {
    shard.active = false;
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(shard.entity)) {
      mr->isVisible = false;
    }
  }
  m_clubTrailSamples.clear();
  for (const auto e : {m_shotBallEntity, m_shotTeeEntity, m_golferEntity,
                       m_ballRibbon.entity, m_clubRibbon.entity,
                       m_impactShockRing.entity, m_meadowShockRing.entity,
                       m_birthSunburstEntity,
                       m_ballGlintEntity,
                       m_linkArches[0].entity, m_linkArches[1].entity,
                       m_windRibbons[0].entity, m_windRibbons[1].entity,
                       m_windRibbons[2].entity, m_windRibbons[3].entity,
                       m_windRibbons[4].entity, m_windRibbons[5].entity,
                       m_orbitalRings[0].entity, m_orbitalRings[1].entity,
                       m_waterCrowns[0].entity, m_waterCrowns[1].entity,
                       m_teeMarkers[0], m_teeMarkers[1], m_teeMarkers[2],
                       m_teeMarkers[3]}) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_lensFlares) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_sunShafts) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_grassParticles) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_divotParticles) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_motes) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_waterDrops) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_archPulses) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_waterRings) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto e : m_cupRings) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->isVisible = false;
    }
  }
  for (const auto &b : m_bursts) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(b.halo)) {
      mr->isVisible = false;
    }
    for (const auto s : b.sparks) {
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(s)) {
        mr->isVisible = false;
      }
    }
  }

  UpdateBirds(ctx, m_sceneClock, kDuration);
  UpdateLilyPads(ctx, m_sceneClock, kDuration);
  UpdateAzaleaPetals(ctx, m_sceneClock, kDuration);
  ResetTitlePostProcess(ctx);
  ApplyUiReveal(ctx, 1.0f);
  for (const auto e : m_refs.menuButtons) {
    if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
      btn->visible = true;
    }
  }
  ctx.input.SetMouseCursorVisible(true);
  m_finished = true;
}

void TitleCinematicDirector::UpdateMenuIdle(core::GameContext &ctx,
                                            float dt) {
  m_sceneClock += dt;
  UpdateBirds(ctx, m_sceneClock, kDuration);
  UpdateLilyPads(ctx, m_sceneClock, kDuration);
  UpdateAzaleaPetals(ctx, m_sceneClock, kDuration);

  components::TitleGrassGust gust;
  gust.active = true;
  if (const auto *last = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust.previous = last->current;
    gust.previousDirection = last->direction;
    gust.previousBallGust = last->ballGust;
  }
  gust.current = {std::sin(m_sceneClock * 0.35f) * 8.0f,
                  -5.0f + std::cos(m_sceneClock * 0.28f) * 4.0f, 0.24f, 2.4f};
  gust.direction = {0.85f, 0.52f, 0.4f, 1.15f};
  gust.ballGust = {0.0f, 0.0f, 0.0f, 1.0f};
  ctx.world.SetGlobal(gust);

  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 camRot =
      camTr ? camTr->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};
  for (size_t i = 0; i < m_motes.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_motes[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_motes[i]);
    if (!mr || !tr) {
      continue;
    }
    if (i >= 18) {
      mr->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float phase =
        std::fmod(m_sceneClock * (0.10f + 0.015f * (i % 4)) + seed * 0.37f, 1.0f);
    const float alpha = std::sin(phase * kPi) * 0.24f;
    mr->isVisible = alpha > 0.01f;
    mr->color.w = alpha;
    if (mr->isVisible) {
      const float xPos =
          (static_cast<float>(i % 6) - 2.5f) * 2.1f +
          0.45f * std::sin(m_sceneClock * 0.8f + seed);
      const float zPos = -2.0f + static_cast<float>(i % 3) * 2.6f;
      tr->position = {xPos, 0.8f + phase * 3.4f, zPos};
      tr->rotation = camRot;
      const float sz = 0.032f + 0.012f * (i % 3);
      tr->scale = {sz, sz, sz};
    }
  }
}

void TitleCinematicDirector::Shutdown(core::GameContext &ctx) {
  components::TitleGrassGust off{};
  off.active = false;
  ctx.world.SetGlobal(off);
  if (ctx.postProcess) {
    ctx.postProcess->ResetToDefaults();
  }
  m_owner.DestroyAll(ctx.world);
  m_clubTrailSamples.clear();
  m_teeMarkers.fill(0);
  m_birthSunburstEntity = 0;
  m_sunShafts.fill(0);
  m_lensFlares.fill(0);
  m_ballGlintEntity = 0;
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
  m_finished = false;
  m_clubTrailSamples.clear();
}

} // namespace game::scenes::title_cinematic
