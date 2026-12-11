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
#include "../../../core/ScreenConstants.h"
#include "../../../ecs/World.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../../graphics/TextRenderer.h"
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
#include "../../systems/RenderSystem.h"
#include "../../utils/SoundCues.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace game::scenes::title_cinematic {
namespace {
// メニュー表示中のカメラ（紙が左を覆うので、球と旗が右の空いた所に来るよう左へずらす）
constexpr DirectX::XMFLOAT3 kMenuCamPos{0.0f, 4.20f, -12.0f};
constexpr DirectX::XMFLOAT3 kMenuCamLook{-3.10f, 2.50f, 0.0f};
constexpr float kMenuTurnStart = 17.10f;  // 左へ向き始める時刻（ロゴが退いた後）

using namespace DirectX;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kShotImpactTime = 4.15f;
constexpr float kWaterSkip1Time = 6.82f;
constexpr float kWaterSkip2Time = 7.46f;
constexpr float kGlobeAppearTime = 13.30f;
constexpr std::array<float, 3> kPortalCameraPass = {6.53f, 9.36f, 11.15f};
constexpr float kPhi = 1.618033989f;
constexpr XMFLOAT3 kNetworkPoints[12] = {
    {0, 1, kPhi}, {0, -1, kPhi}, {0, 1, -kPhi}, {0, -1, -kPhi},
    {1, kPhi, 0}, {-1, kPhi, 0}, {1, -kPhi, 0}, {-1, -kPhi, 0},
    {kPhi, 0, 1}, {kPhi, 0, -1}, {-kPhi, 0, 1}, {-kPhi, 0, -1}};
constexpr int kNetworkEdges[30][2] = {
    {0,1}, {0,4}, {0,5}, {0,8}, {0,10}, {1,6}, {1,7}, {1,8}, {1,10},
    {2,3}, {2,4}, {2,5}, {2,9}, {2,11}, {3,6}, {3,7}, {3,9}, {3,11},
    {4,5}, {4,8}, {4,9}, {5,10}, {5,11}, {6,7}, {6,8}, {6,9},
    {7,10}, {7,11}, {8,9}, {10,11}};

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

float WrapPi(float a) {
  while (a > kPi) {
    a -= 2.0f * kPi;
  }
  while (a < -kPi) {
    a += 2.0f * kPi;
  }
  return a;
}

resources::MeshHandle
GetOrCreateArticleSphereTileMesh(core::GameContext &ctx) {
  constexpr const char *kMeshName = "TitleArticleSphereTile";
  if (const auto cached = ctx.resource.FindMesh(kMeshName); cached.IsValid()) {
    return cached;
  }
  constexpr int kCols = 4;
  constexpr int kRows = 4;
  constexpr float kTileRadius = 1.735f;
  constexpr float kHalfSpanX = 0.215f;
  constexpr float kHalfSpanY = 0.245f;
  constexpr int stride = kCols + 1;

  std::vector<graphics::Vertex> verts(static_cast<size_t>(stride) *
                                      (kRows + 1));
  for (int r = 0; r <= kRows; ++r) {
    const float v = static_cast<float>(r) / static_cast<float>(kRows);
    const float ay = (0.5f - v) * 2.0f * kHalfSpanY;
    const float cosAy = std::cos(ay);
    const float sinAy = std::sin(ay);
    for (int c = 0; c <= kCols; ++c) {
      const float u = static_cast<float>(c) / static_cast<float>(kCols);
      const float ax = (u - 0.5f) * 2.0f * kHalfSpanX;
      const float cosAx = std::cos(ax);
      const float sinAx = std::sin(ax);
      auto &vert = verts[static_cast<size_t>(r) * stride + c];
      vert.position = {kTileRadius * cosAy * sinAx, kTileRadius * sinAy,
                       kTileRadius * (1.0f - cosAy * cosAx)};
      vert.normal = {cosAy * sinAx, sinAy, -cosAy * cosAx};
      vert.texCoord = {u, v};
      vert.color = {1.0f, 1.0f, 1.0f, 1.0f};
      vert.tangent = {cosAx, 0.0f, sinAx};
      vert.bitangent = {0.0f, -1.0f, 0.0f};
    }
  }

  std::vector<uint32_t> indices;
  indices.reserve(static_cast<size_t>(kCols) * kRows * 6);
  for (int r = 0; r < kRows; ++r) {
    for (int c = 0; c < kCols; ++c) {
      const uint32_t i00 = static_cast<uint32_t>(r * stride + c);
      const uint32_t i10 = i00 + 1u;
      const uint32_t i01 = i00 + static_cast<uint32_t>(stride);
      const uint32_t i11 = i01 + 1u;
      indices.insert(indices.end(), {i00, i10, i01, i10, i11, i01});
    }
  }
  return ctx.resource.CreateDynamicMesh(kMeshName, verts, indices);
}

resources::MeshHandle GetOrCreateSearchBarQuadMesh(core::GameContext &ctx) {
  constexpr const char *kMeshName = "TitleSearchBarQuad";
  if (const auto cached = ctx.resource.FindMesh(kMeshName); cached.IsValid()) {
    return cached;
  }
  std::vector<graphics::Vertex> verts(4);
  verts[0].position = {-0.5f, 0.5f, 0.0f};
  verts[0].texCoord = {0.0f, 0.0f};
  verts[1].position = {0.5f, 0.5f, 0.0f};
  verts[1].texCoord = {1.0f, 0.0f};
  verts[2].position = {-0.5f, -0.5f, 0.0f};
  verts[2].texCoord = {0.0f, 1.0f};
  verts[3].position = {0.5f, -0.5f, 0.0f};
  verts[3].texCoord = {1.0f, 1.0f};
  for (auto &v : verts) {
    v.normal = {0.0f, 0.0f, -1.0f};
    v.color = {1.0f, 1.0f, 1.0f, 1.0f};
    v.tangent = {1.0f, 0.0f, 0.0f};
    v.bitangent = {0.0f, -1.0f, 0.0f};
  }
  const std::vector<uint32_t> indices = {0, 1, 2, 1, 3, 2};
  return ctx.resource.CreateDynamicMesh(kMeshName, verts, indices);
}

XMVECTOR BuildSphereTangentRotation(const XMFLOAT3 &outwardDir) {
  const XMVECTOR zAxis = XMVectorNegate(XMVector3Normalize(XMLoadFloat3(&outwardDir)));
  const XMVECTOR refUp = (std::abs(outwardDir.y) > 0.94f)
                             ? XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f)
                             : XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
  const XMVECTOR xAxis = XMVector3Normalize(XMVector3Cross(refUp, zAxis));
  const XMVECTOR yAxis = XMVector3Normalize(XMVector3Cross(zAxis, xAxis));
  XMMATRIX basis = XMMatrixIdentity();
  basis.r[0] = xAxis;
  basis.r[1] = yAxis;
  basis.r[2] = zAxis;
  return XMQuaternionRotationMatrix(basis);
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
  m_approachLightSamples.clear();

  m_introCover = m_owner.Create(ctx.world);
  auto &cover = ctx.world.Add<components::UIText>(m_introCover);
  cover.style.bgColor = {0.0f, 0.0f, 0.0f, 1.0f};
  cover.fullScreenCover = true;
  cover.layer = 1000;

  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
    mr->isVisible = false;
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_refs.teeLoEntity)) {
    mr->isVisible = false;
  }

  m_ornamentBaseX = 0.0f;
  m_ornamentBaseY = 0.0f;
  if (const auto *orn = ctx.world.Get<components::UIText>(m_refs.titleOrnamentEntity)) {
    m_ornamentBaseX = orn->x;
    m_ornamentBaseY = orn->y;
  }
  m_animTexts.reserve(m_refs.uiTextItems.size());
  for (const auto &item : m_refs.uiTextItems) {
    if (const auto *ui = ctx.world.Get<components::UIText>(item.entity)) {
      m_animTexts.push_back({item.entity, ui->x, ui->y, item.startTime,
                             item.duration, item.offsetX, item.offsetY});
    }
  }
  m_animImages.reserve(m_refs.uiImageItems.size());
  for (const auto &item : m_refs.uiImageItems) {
    if (const auto *ui = ctx.world.Get<components::UIImage>(item.entity)) {
      m_animImages.push_back({item.entity, ui->x, ui->y, item.startTime,
                              item.duration, item.offsetX, item.offsetY});
    }
  }
  m_animButtons.reserve(m_refs.uiButtonItems.size());
  for (const auto &item : m_refs.uiButtonItems) {
    if (auto *btn = ctx.world.Get<components::UIButton>(item.entity)) {
      btn->opacity = 0.0f;
      btn->state = components::ButtonState::Normal;
      m_animButtons.push_back({item.entity, btn->x, btn->y, item.startTime,
                               item.duration, item.offsetX, item.offsetY});
    }
  }
  for (const auto e : m_refs.menuButtons) {
    if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
      btn->opacity = 0.0f;
      btn->state = components::ButtonState::Normal;
    }
  }
  CreateTitleLetterReveal(ctx);
  UpdateUiChoreography(ctx, -kLeadIn, false);

  BuildTimelines(ctx);
  m_sceneryFoliageEntities.clear();
  ecs::Entity distantForest = 0;
  PopulateTitleCourseScenery(ctx, m_owner, m_refs.terrainLayout,
                             &m_sceneryFoliageEntities, &distantForest);
  CreateGolfer(ctx);
  CreateArticlePages(ctx);
  CreateRibbonsAndPond(ctx);
  CreateShardsAndParticles(ctx);
  auto biomeFoliage = m_sceneryFoliageEntities;
  if (distantForest) biomeFoliage.push_back(distantForest);
  m_biomes.Initialize(ctx, m_owner, m_refs.skyboxEntity, biomeFoliage,
                      m_refs.terrainLayout, m_refs.terrainEntity);
  CreateBirds(ctx);
  CreateLilyPads(ctx);
  CreateAzaleaPetals(ctx);
  CreateButterfliesAndLeaves(ctx);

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
  const XMFLOAT3 skip1Pos{0.65f, m_refs.terrainLayout.pondWaterLevelY + 0.12f,
                          -27.7f};
  const XMFLOAT3 skip2Pos{1.68f, m_refs.terrainLayout.pondWaterLevelY + 0.12f,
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
  m_pages[0].searchStart = kShotImpactTime;
  m_pages[0].typeStart = 4.22f;
  m_pages[0].typeEnd = 4.82f;
  m_pages[0].appearStart = 4.86f;
  m_pages[0].appearDuration = 0.68f;
  m_pages[0].impactTriggered = false;

  m_pages[1].hitWorldPos = hit1;
  m_pages[1].hitTime = 8.65f;
  m_pages[1].width = 5.0f;
  m_pages[1].height = 6.25f;
  m_pages[1].yaw = 0.28f;
  m_pages[1].flipDirection = -1.0f;
  m_pages[1].searchStart = 6.92f;
  m_pages[1].typeStart = 7.00f;
  m_pages[1].typeEnd = 7.64f;
  m_pages[1].appearStart = 7.68f;
  m_pages[1].appearDuration = 0.68f;
  m_pages[1].impactTriggered = false;

  m_pages[2].hitWorldPos = hit2;
  m_pages[2].hitTime = 10.60f;
  m_pages[2].width = 5.4f;
  m_pages[2].height = 6.75f;
  m_pages[2].yaw = -0.18f;
  m_pages[2].flipDirection = 1.0f;
  m_pages[2].searchStart = 8.74f;
  m_pages[2].typeStart = 8.82f;
  m_pages[2].typeEnd = 9.60f;
  m_pages[2].appearStart = 9.64f;
  m_pages[2].appearDuration = 0.66f;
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
  m_ballSpline.AddKey(11.15f, {-3.20f, 4.80f, -3.60f});
  m_ballSpline.AddKey(11.70f, {-3.50f, 5.30f, 1.50f});
  m_ballSpline.AddKey(12.22f, {0.00f, 4.35f, 3.90f});
  m_ballSpline.AddKey(12.74f, {2.85f, 3.20f, 1.00f});
  m_ballSpline.AddKey(13.25f, globeCenter);

  const float pondY = m_refs.terrainLayout.pondWaterLevelY;
  m_camPosSpline.Clear();
  m_camLookSpline.Clear();
  const auto addGlideBeat = [&](float time, float z, float eyeLift,
                                float lookAheadZ, float lookLift) {
    const float x = PathCenterX(z, teeX, teeZ);
    const float y = SampleGroundY(ctx, x, z) + eyeLift;
    m_camPosSpline.AddKey(time, {x, y, z});
    const float lz = z + lookAheadZ;
    const float lx = PathCenterX(lz, teeX, teeZ) +
                     5.0f * (1.0f - Smooth(-4.85f, -2.70f, time));
    const float ly = SampleGroundY(ctx, lx, lz) + lookLift;
    m_camLookSpline.AddKey(time, {lx, ly, lz});
  };
  addGlideBeat(-kLeadIn, -74.0f, 20.5f, 25.0f, 7.20f);
  addGlideBeat(-4.35f, -72.8f, 16.4f, 25.0f, 5.00f);
  addGlideBeat(-3.55f, -70.5f, 9.5f, 22.0f, 2.50f);
  addGlideBeat(-2.75f, -67.5f, 3.25f, 17.0f, 1.10f);
  addGlideBeat(-2.05f, -64.5f, 0.55f, 14.0f, 0.55f);
  addGlideBeat(-0.85f, -60.6f, 0.16f, 11.0f, 0.50f);
  addGlideBeat(0.30f, -55.1f, 0.14f, 11.5f, 0.48f);
  addGlideBeat(1.45f, -49.2f, 0.15f, 11.0f, 0.54f);

  const float x27 = PathCenterX(-43.4f, teeX, teeZ);
  m_camPosSpline.AddKey(2.65f, {x27, SampleGroundY(ctx, x27, -43.4f) + 0.38f, -43.4f});
  m_camLookSpline.AddKey(2.65f, {teeX + 0.10f, teeGroundY + 0.72f, teeZ + 1.2f});

  const float shotYaw = std::atan2(hit0.x - teeX, hit0.z - teeZ);
  XMFLOAT3 golferOffset{};
  XMStoreFloat3(&golferOffset, XMVector3Transform(
      XMVectorSet(-0.9f, 0.0f, -0.4f, 0.0f), XMMatrixRotationY(shotYaw)));
  const float golferX = teeX + golferOffset.x;
  const float golferZ = teeZ + golferOffset.z;
  const float golferY = SampleGroundY(ctx, golferX, golferZ);
  m_camPosSpline.AddKey(3.55f, {teeX + 1.45f, teeGroundY + 0.50f, teeZ - 2.15f});
  m_camLookSpline.AddKey(3.55f, {golferX, golferY + 1.05f, golferZ});
  m_camPosSpline.AddKey(4.15f, {teeX + 1.30f, teeGroundY + 0.48f, teeZ - 1.90f});
  m_camLookSpline.AddKey(4.15f, {golferX, golferY + 1.05f, golferZ});
  m_camPosSpline.AddKey(4.55f, {teeX + 0.65f, teeGroundY + 0.85f, teeZ - 1.65f});
  m_camLookSpline.AddKey(4.55f, {teeX - 0.25f, teeGroundY + 0.92f, teeZ + 0.85f});
  m_camPosSpline.AddKey(5.10f, {teeX - 0.70f, teeGroundY + 1.70f, teeZ - 0.20f});
  m_camLookSpline.AddKey(5.10f, {-1.35f, 2.60f, -35.40f});

  m_camPosSpline.AddKey(5.65f, {-2.20f, 3.05f, -37.80f});
  m_camLookSpline.AddKey(5.65f, {-0.35f, 3.90f, -30.60f});

  m_camPosSpline.AddKey(6.30f, {-0.80f, 3.05f, -31.80f});
  m_camLookSpline.AddKey(6.30f, {0.50f, 2.10f, -26.40f});
  m_camPosSpline.AddKey(6.53f, {-0.35f, 2.95f, -30.35f});
  m_camLookSpline.AddKey(6.53f, {0.75f, pondY + 1.00f, -25.80f});
  m_camPosSpline.AddKey(6.80f, {0.05f, pondY + 3.05f, -29.10f});
  m_camLookSpline.AddKey(6.80f, {1.10f, pondY + 0.70f, -24.80f});

  m_camPosSpline.AddKey(7.55f, {0.70f, pondY + 2.75f, -26.25f});
  m_camLookSpline.AddKey(7.55f, {1.85f, pondY + 0.95f, -23.50f});

  m_camPosSpline.AddKey(8.65f, {1.80f, 3.20f, -22.90f});
  m_camLookSpline.AddKey(8.65f, {2.60f, 3.45f, -19.80f});
  m_camPosSpline.AddKey(9.36f, {2.55f, 3.50f, -19.55f});
  m_camLookSpline.AddKey(9.36f, {1.55f, 4.75f, -14.80f});

  m_camPosSpline.AddKey(10.15f, {1.40f, 4.60f, -15.70f});
  m_camLookSpline.AddKey(10.15f, {0.20f, 4.80f, -10.20f});
  m_camPosSpline.AddKey(11.15f, {0.20f, 4.55f, -10.05f});
  m_camLookSpline.AddKey(11.15f, {0.0f, 3.20f, 0.0f});

  m_camPosSpline.AddKey(12.10f, {-0.35f, 4.25f, -10.20f});
  m_camLookSpline.AddKey(12.10f, {0.0f, 2.95f, 0.0f});

  m_camPosSpline.AddKey(13.55f, {-0.25f, 4.18f, -11.25f});
  m_camLookSpline.AddKey(13.55f, {0.0f, 2.68f, 0.0f});

  m_camPosSpline.AddKey(14.45f, {-0.08f, 4.05f, -9.80f});
  m_camLookSpline.AddKey(14.45f, {0.0f, 2.70f, 0.0f});

  m_camPosSpline.AddKey(15.10f, {0.0f, 4.05f, -9.80f});
  m_camLookSpline.AddKey(15.10f, {0.0f, 2.65f, 0.0f});

  m_camPosSpline.AddKey(17.40f, {0.0f, 4.20f, -12.0f});
  m_camLookSpline.AddKey(17.40f, {0.0f, 2.50f, 0.0f});

  // メニューへ向けて左を向く動きは、曲線に入れると前の区間まで揺れるので UpdateCamera で足す
  m_camPosSpline.AddKey(19.00f, {0.0f, 4.20f, -12.0f});
  m_camLookSpline.AddKey(19.00f, {0.0f, 2.50f, 0.0f});

  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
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
  auto searchBarTextures = BuildTitleSearchBarTextures(ctx);
  auto pageShader = ctx.resource.LoadShader(
      "TitleArticlePage", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleArticlePagePS.hlsl");
  const auto searchQuadMesh = GetOrCreateSearchBarQuadMesh(ctx);

  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    if (i < textures.size()) {
      page.texture = std::move(textures[i]);
    }
    if (i < searchBarTextures.size()) {
      page.searchBarTex = std::move(searchBarTextures[i]);
    }
    page.restCenter = TitleArticlePageMesh::ComputeCenterForLinkPoint(
        page.hitWorldPos, page.yaw, page.texture.linkCenterUv, page.width,
        page.height);

    page.mesh.Initialize(ctx, page.width, page.height, 1.755f,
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

    page.searchBarEntity = m_owner.Create(ctx.world);
    auto &sbTr = ctx.world.Add<components::Transform>(page.searchBarEntity);
    sbTr.position = page.restCenter;
    XMStoreFloat4(&sbTr.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));
    auto &sbMr = ctx.world.Add<components::MeshRenderer>(page.searchBarEntity);
    sbMr.mesh = searchQuadMesh;
    sbMr.shader = pageShader;
    sbMr.textureSRV = page.searchBarTex.srv;
    sbMr.hasTexture = static_cast<bool>(page.searchBarTex.srv);
    sbMr.customFlags = {3.0f, page.searchBarTex.charCount, 0.0f, 0.0f};
    sbMr.twoSided = true;
    sbMr.castShadow = false;
    sbMr.isTransparent = true;
    sbMr.blendMode = components::BlendMode::Alpha;
    sbMr.boundsScale = 12.0f;
    sbMr.keepsVisibleAtDistance = true;
    sbMr.isVisible = false;

    page.previewEntity = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(page.previewEntity);
    auto &pvMr = ctx.world.Add<components::MeshRenderer>(page.previewEntity);
    pvMr.mesh = searchQuadMesh;
    pvMr.shader = pageShader;
    pvMr.twoSided = true;
    pvMr.castShadow = false;
    pvMr.isTransparent = true;
    pvMr.blendMode = components::BlendMode::Alpha;
    pvMr.boundsScale = 12.0f;
    pvMr.keepsVisibleAtDistance = true;
    pvMr.isVisible = false;
  }
  const auto tileMesh = GetOrCreateArticleSphereTileMesh(ctx);
  for (size_t i = 0; i < m_articleBurst.size(); ++i) {
    const auto entity = m_owner.Create(ctx.world);
    m_articleBurst[i] = entity;
    ctx.world.Add<components::Transform>(entity);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(entity);
    renderer.mesh = tileMesh;
    renderer.shader = pageShader;
    const size_t textureIndex = m_pages.size() + i % 36;
    if (textureIndex < textures.size()) {
      renderer.textureSRV = textures[textureIndex].srv;
      renderer.hasTexture = static_cast<bool>(renderer.textureSRV);
    }
    renderer.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    renderer.articleOverlayUv = {0.0f, 1.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.boundsScale = 8.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
  }
  struct HeroWindow {
    float theta;
    float phi;
    float halfW;
    float halfH;
  };
  constexpr std::array<HeroWindow, 3> kHeroWindows = {{
      {-0.76f, -0.16f, 0.25f, 0.29f},
      {0.76f, -0.16f, 0.25f, 0.29f},
      {0.0f, 0.26f, 0.26f, 0.29f},
  }};
  constexpr int kCandidates = 232;
  std::vector<ExtraArticleSlot> candidates;
  candidates.reserve(kCandidates);
  for (int k = 0; k < kCandidates; ++k) {
    const float y =
        -0.96f + 1.92f * (static_cast<float>(k) + 0.5f) / kCandidates;
    const float phi = std::asin(std::clamp(y, -0.98f, 0.98f));
    const float theta = WrapPi(static_cast<float>(k) * 2.39996323f);
    bool inHeroWindow = false;
    for (const auto &hw : kHeroWindows) {
      if (std::abs(WrapPi(theta - hw.theta)) < hw.halfW &&
          std::abs(phi - hw.phi) < hw.halfH) {
        inHeroWindow = true;
        break;
      }
    }
    if (inHeroWindow) {
      continue;
    }
    const auto randHash = [k](float salt) {
      const float v =
          std::sin(static_cast<float>(k) * 17.13f + salt * 39.27f) * 13758.545f;
      return v - std::floor(v);
    };
    const float randA = randHash(1.0f);
    const float randB = randHash(2.0f);
    ExtraArticleSlot slot;
    slot.theta = theta;
    slot.phi = phi;
    slot.snapOrder =
        std::clamp((y + 1.0f) * 0.5f + (randA - 0.5f) * 0.10f, 0.0f, 1.0f);
    slot.randA = randA;
    slot.randB = randB;
    candidates.push_back(slot);
  }

  for (size_t i = 0; i < m_extraArticles.size(); ++i) {
    const size_t candIdx =
        candidates.empty()
            ? 0
            : (i * candidates.size()) / m_extraArticles.size();
    m_extraSlots[i] = candidates.empty()
                          ? ExtraArticleSlot{}
                          : candidates[std::min(candIdx, candidates.size() - 1)];

    const auto e = m_owner.Create(ctx.world);
    m_extraArticles[i] = e;
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = tileMesh;
    mr.shader = pageShader;
    const size_t textureIndex = m_pages.size() + i % 36;
    if (textureIndex < textures.size()) {
      mr.textureSRV = textures[textureIndex].srv;
      mr.hasTexture = static_cast<bool>(mr.textureSRV);
    }
    mr.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.boundsScale = 8.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
  }
}

void TitleCinematicDirector::CreateRibbonsAndPond(core::GameContext &ctx) {
  auto ribbonShader = ctx.resource.LoadShader(
      "TitleRibbon", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleRibbonPS.hlsl");

  m_ballRibbon = CreateRibbonStrip(ctx, 144, ribbonShader);
  m_approachLightTrail = CreateRibbonStrip(ctx, 48, ribbonShader);
  m_knowledgeNetwork.vertices.resize(30 * 4);
  std::vector<uint32_t> networkIndices;
  networkIndices.reserve(30 * 6);
  for (uint32_t i = 0; i < 30; ++i) {
    const uint32_t base = i * 4;
    networkIndices.insert(networkIndices.end(), {base, base + 2, base + 1,
                                                  base + 1, base + 2, base + 3});
    for (uint32_t j = 0; j < 4; ++j) {
      auto &vertex = m_knowledgeNetwork.vertices[base + j];
      vertex.position = {(j % 2 == 0 ? -30.0f : 30.0f), 0.0f, 0.0f};
      vertex.normal = {0.0f, 1.0f, 0.0f};
      vertex.texCoord = {j % 2 == 0 ? 0.0f : 1.0f, j < 2 ? 0.0f : 1.0f};
    }
  }
  m_knowledgeNetwork.mesh = ctx.resource.CreateDynamicSkinnedMesh(
      m_knowledgeNetwork.vertices, networkIndices);
  m_knowledgeNetwork.entity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(m_knowledgeNetwork.entity);
  auto &networkMr = ctx.world.Add<components::MeshRenderer>(m_knowledgeNetwork.entity);
  networkMr.mesh = m_knowledgeNetwork.mesh;
  networkMr.shader = ribbonShader;
  networkMr.isTransparent = true;
  networkMr.blendMode = components::BlendMode::Add;
  networkMr.twoSided = true;
  networkMr.castShadow = false;
  networkMr.boundsScale = 60.0f;
  networkMr.keepsVisibleAtDistance = true;
  networkMr.isVisible = false;
  for (auto &wake : m_orbitWake) {
    wake = CreateRibbonStrip(ctx, 96, ribbonShader);
  }
  m_clubRibbon = CreateRibbonStrip(ctx, 20, ribbonShader);
  m_impactShockRing = CreateRibbonStrip(ctx, 32, ribbonShader);
  m_meadowShockRing = CreateRibbonStrip(ctx, 96, ribbonShader);
  for (auto &arch : m_linkArches) {
    arch = CreateRibbonStrip(ctx, 32, ribbonShader);
  }
  for (auto &ring : m_linkImpactRings) {
    ring = CreateRibbonStrip(ctx, 48, ribbonShader);
  }
  for (auto &ring : m_portalRings) {
    ring = CreateRibbonStrip(ctx, 40, ribbonShader);
  }
  for (auto &line : m_speedLines) {
    line = CreateRibbonStrip(ctx, 12, ribbonShader);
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
  pondMr.color = {0.0f, 1.0f, 1.0f, 1.0f};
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
  constexpr float kShaftX[4] = {-2.80f, -0.85f, 0.85f, 2.80f};
  constexpr float kShaftU[4] = {0.0f, 0.35f, 0.65f, 1.0f};
  constexpr float kShaftHorizA[4] = {0.0f, 1.0f, 1.0f, 0.0f};
  constexpr float kShaftY[4] = {7.2f, 2.2f, -2.2f, -5.6f};
  constexpr float kShaftVertA[4] = {0.0f, 0.36f, 0.32f, 0.0f};
  shaftVerts.reserve(16);
  shaftIndices.reserve(54);
  for (int row = 0; row < 4; ++row) {
    for (int col = 0; col < 4; ++col) {
      graphics::Vertex v{};
      v.position = {kShaftX[col], kShaftY[row], 0.0f};
      v.normal = {0.0f, 0.0f, -1.0f};
      v.texCoord = {kShaftU[col], 0.25f};
      v.color = {1.0f, 1.0f, 1.0f, kShaftVertA[row] * kShaftHorizA[col]};
      v.tangent = {1.0f, 0.0f, 0.0f};
      v.bitangent = {0.0f, 1.0f, 0.0f};
      shaftVerts.push_back(v);
    }
  }
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      const uint32_t topL = static_cast<uint32_t>(row * 4 + col);
      const uint32_t topR = topL + 1u;
      const uint32_t botL = topL + 4u;
      const uint32_t botR = botL + 1u;
      shaftIndices.insert(shaftIndices.end(),
                          {topL, topR, botR, topL, botR, botL});
    }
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
    mr.boundsScale = 14.0f;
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
    XMFLOAT3 hitDir{0.0f, 0.0f, 1.0f};
    const auto hitSample = m_ballSpline.EvaluateSmooth(page.hitTime);
    const XMVECTOR hitVec = XMLoadFloat3(&hitSample.tangent);
    if (XMVectorGetX(XMVector3LengthSq(hitVec)) > 1.0e-6f) {
      XMStoreFloat3(&hitDir, XMVector3Normalize(hitVec));
    }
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

  for (auto &node : m_knowledgeNodes) {
    node = makeParticle(game::particle::shape::kNone,
                        game::particle::variant::kCrossStar,
                        {0.75f, 1.15f, 1.55f, 0.0f});
  }

  for (auto &mist : m_flyoverMist) {
    mist = makeParticle(game::particle::shape::kSoftCloud, 0.0f,
                        {0.88f, 0.94f, 0.91f, 0.0f});
    ctx.world.Get<components::MeshRenderer>(mist)->blendMode =
        components::BlendMode::Alpha;
  }

  m_shotImpactFlash = makeParticle(game::particle::shape::kNone,
                                  game::particle::variant::kCrossStar,
                                  {1.8f, 1.55f, 0.85f, 0.0f});
  m_ballBirthHalo = makeParticle(game::particle::shape::kImpactHalo, 0.0f,
                                 {1.35f, 1.15f, 0.70f, 0.0f});
  m_approachGlow = makeParticle(game::particle::shape::kNone,
                                game::particle::variant::kCrossStar,
                                {1.65f, 1.32f, 0.72f, 0.0f});
  m_shotImpactStreaks.clear();
  for (int i = 0; i < 28; ++i) {
    m_shotImpactStreaks.push_back(makeParticle(
        game::particle::shape::kIceShard, 0.0f,
        {1.6f, 1.28f, 0.55f, 0.0f}));
  }

  m_grassParticles.clear();
  for (int i = 0; i < 64; ++i) {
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
  for (int i = 0; i < 112; ++i) {
    const XMFLOAT4 moteColor =
        (i < 80)
            ? ((i % 3 == 0) ? XMFLOAT4{1.05f, 0.96f, 0.72f, 0.0f}
                            : XMFLOAT4{1.0f, 0.90f, 0.58f, 0.0f})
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
    const int sparkCount = (b == 4) ? 64 : (b == 1 ? 30 : 20);
    for (int s = 0; s < sparkCount; ++s) {
      m_bursts[b].sparks.push_back(makeParticle(
          game::particle::shape::kEmber, 0.0f, burstColors[b]));
    }
  }

  m_lensFlares[0] = makeParticle(game::particle::shape::kIceShard, 0.0f,
                                 {1.32f, 1.04f, 0.56f, 0.0f});
  m_lensFlares[1] = makeParticle(game::particle::shape::kNone,
                                 game::particle::variant::kCrossStar,
                                 {1.38f, 1.16f, 0.72f, 0.0f});
  m_lensFlares[2] = makeParticle(game::particle::shape::kImpactHalo, 0.0f,
                                 {1.22f, 0.90f, 0.38f, 0.0f});
  m_lensFlares[3] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {0.46f, 0.96f, 1.24f, 0.0f});
  m_lensFlares[4] = makeParticle(game::particle::shape::kIceShard, 0.0f,
                                 {0.74f, 1.12f, 0.92f, 0.0f});
  m_lensFlares[5] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {1.26f, 0.84f, 0.44f, 0.0f});
  m_lensFlares[6] = makeParticle(game::particle::shape::kImpactHalo, 0.0f,
                                 {0.58f, 0.90f, 1.22f, 0.0f});
  m_lensFlares[7] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {1.04f, 0.72f, 1.20f, 0.0f});
  m_lensFlares[8] = makeParticle(game::particle::shape::kNone, 0.0f,
                                 {0.94f, 1.14f, 0.54f, 0.0f});
  m_lensFlares[9] = makeParticle(game::particle::shape::kImpactHalo, 0.0f,
                                 {1.24f, 0.86f, 0.42f, 0.0f});

  m_ballGlintEntity = makeParticle(game::particle::shape::kNone,
                                   game::particle::variant::kCrossStar,
                                   {1.35f, 1.18f, 0.62f, 0.0f});
}

void TitleCinematicDirector::CreateBirds(core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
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
        i, clock + dtStep, std::min(kTimelineEnd, timelineT + (phaseBlend > 0.01f && phaseBlend < 0.99f ? dtStep : 0.0f)));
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

  constexpr int kSlices = 36;
  constexpr float kNotchHalf = kPi / 24.0f;
  const float angSpan = 2.0f * kPi - 2.0f * kNotchHalf;
  const XMFLOAT3 colCenter{0.10f, 0.25f, 0.10f};
  const XMFLOAT3 colMid{0.17f, 0.34f, 0.14f};
  const XMFLOAT3 colRim{0.20f, 0.38f, 0.15f};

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
        const XMFLOAT3 nrm{sy * 0.25f, 0.96f, cy * 0.25f};
        const uint32_t base = pushVert(toWorld(0.0f, 0.0f, 0.022f), nrm, cBase);
        const uint32_t l1 = pushVert(toWorld(-halfW * 0.72f, sinT * len * 0.32f,
                                              0.022f + cosT * len * 0.32f), nrm, cBase);
        const uint32_t r1 = pushVert(toWorld(halfW * 0.72f, sinT * len * 0.32f,
                                              0.022f + cosT * len * 0.32f), nrm, cBase);
        const uint32_t l2 = pushVert(toWorld(-halfW * 0.82f, sinT * len * 0.72f,
                                              0.022f + cosT * len * 0.72f), nrm, cTip);
        const uint32_t r2 = pushVert(toWorld(halfW * 0.82f, sinT * len * 0.72f,
                                              0.022f + cosT * len * 0.72f), nrm, cTip);
        const uint32_t tip = pushVert(toWorld(0.0f, sinT * len,
                                              0.022f + cosT * len), nrm, cTip);
        indices.insert(indices.end(), {base, r1, l1, l1, r1, r2,
                                       l1, r2, l2, l2, r2, tip});
      }
    };
    addPetalRing(8, 0.0f, 0.42f, 0.135f, 0.036f, 0.022f,
                 {0.72f, 0.72f, 0.66f}, {0.88f, 0.86f, 0.79f});
    addPetalRing(6, 0.38f, 0.82f, 0.095f, 0.028f, 0.030f,
                 {0.70f, 0.68f, 0.61f}, {0.90f, 0.86f, 0.76f});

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
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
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
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  constexpr const char *kPetalMeshName = "TitleAzaleaPetal";
  m_azaleaPetalMesh = ctx.resource.FindMesh(kPetalMeshName);
  if (!m_azaleaPetalMesh.IsValid()) {
    std::vector<graphics::Vertex> verts(4);
    verts[0].position = {0.0f, -0.0675f, 0.0f};
    verts[0].color = {0.60f, 0.66f, 0.48f, 1.0f};
    verts[0].texCoord = {0.5f, 0.0f};
    verts[1].position = {-0.028f, 0.0f, 0.016f};
    verts[1].color = {0.74f, 0.78f, 0.60f, 1.0f};
    verts[1].texCoord = {0.0f, 0.5f};
    verts[2].position = {0.028f, 0.0f, 0.016f};
    verts[2].color = {0.74f, 0.78f, 0.60f, 1.0f};
    verts[2].texCoord = {1.0f, 0.5f};
    verts[3].position = {0.0f, 0.0675f, 0.0f};
    verts[3].color = {0.86f, 0.87f, 0.73f, 1.0f};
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
      {0.93f, 0.96f, 0.85f, 1.0f},
      {0.98f, 0.98f, 0.90f, 1.0f},
      {0.90f, 0.94f, 0.79f, 1.0f},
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

void TitleCinematicDirector::CreateButterfliesAndLeaves(
    core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");

  constexpr XMFLOAT3 kWingBase[8] = {
      {0.0f, 0.0f, 0.055f},   {0.0f, 0.0f, -0.055f},
      {-0.055f, 0.015f, 0.045f}, {-0.068f, 0.012f, -0.020f},
      {-0.036f, 0.008f, -0.048f}, {0.055f, 0.015f, 0.045f},
      {0.068f, 0.012f, -0.020f}, {0.036f, 0.008f, -0.048f},
  };
  const std::vector<uint32_t> butterflyIdx = {
      0, 2, 3, 0, 3, 4, 0, 4, 1,
      0, 5, 6, 0, 6, 7, 0, 7, 1,
  };
  constexpr XMFLOAT4 kButterflyOuter[3] = {
      {0.98f, 0.98f, 0.93f, 1.0f},
      {0.98f, 0.84f, 0.28f, 1.0f},
      {0.62f, 0.82f, 0.99f, 1.0f},
  };
  constexpr XMFLOAT4 kButterflyInner[3] = {
      {0.78f, 0.80f, 0.74f, 1.0f},
      {0.86f, 0.64f, 0.14f, 1.0f},
      {0.44f, 0.66f, 0.92f, 1.0f},
  };

  for (size_t i = 0; i < m_butterflies.size(); ++i) {
    auto &bf = m_butterflies[i];
    bf.phase = static_cast<float>(i) * 1.93f;
    bf.zone = (i < 3) ? 0 : ((i < 5) ? 1 : 2);
    bf.vertices.resize(8);
    const size_t pal = i % 3;
    for (size_t v = 0; v < 8; ++v) {
      auto &vert = bf.vertices[v];
      vert.position = kWingBase[v];
      vert.normal = {0.0f, 1.0f, 0.0f};
      vert.texCoord = {0.5f, 0.5f};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, 0.0f, 1.0f};
      vert.color = (v < 2) ? kButterflyInner[pal] : kButterflyOuter[pal];
    }
    bf.mesh = ctx.resource.CreateDynamicSkinnedMesh(bf.vertices, butterflyIdx);
    bf.entity = m_owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(bf.entity);
    tr.scale = {1.45f, 1.45f, 1.45f};
    auto &mr = ctx.world.Add<components::MeshRenderer>(bf.entity);
    mr.mesh = bf.mesh;
    mr.shader = sceneryShader;
    mr.color = {1.0f, 1.0f, 1.0f, 1.0f};
    mr.customFlags = {1.0f, 1.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isTransparent = false;
    mr.boundsScale = 2.5f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
  }

  constexpr XMFLOAT4 kLeafTints[3] = {
      {0.44f, 0.72f, 0.24f, 1.0f},
      {0.62f, 0.84f, 0.30f, 1.0f},
      {0.82f, 0.88f, 0.34f, 1.0f},
  };
  for (size_t i = 0; i < m_driftingLeaves.size(); ++i) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = m_azaleaPetalMesh;
    mr.shader = sceneryShader;
    mr.color = kLeafTints[i % 3];
    mr.customFlags = {1.0f, 1.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = false;
    mr.isTransparent = false;
    mr.boundsScale = 2.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = false;
    m_driftingLeaves[i] = e;
  }
}

void TitleCinematicDirector::UpdateButterfliesAndLeaves(
    core::GameContext &ctx, float clock, float tlT, const XMFLOAT3 &camPos,
    bool isMenuIdle) {
  constexpr float kWingSpread[8] = {0.0f, 0.0f, 0.058f, 0.072f,
                                    0.038f, 0.058f, 0.072f, 0.038f};
  const float pondY = m_refs.terrainLayout.pondWaterLevelY;

  for (size_t i = 0; i < m_butterflies.size(); ++i) {
    auto &bf = m_butterflies[i];
    auto *tr = ctx.world.Get<components::Transform>(bf.entity);
    auto *mr = ctx.world.Get<components::MeshRenderer>(bf.entity);
    if (!tr || !mr) {
      continue;
    }
    if (isMenuIdle && bf.zone != 2) {
      mr->isVisible = false;
      continue;
    }
    if (!isMenuIdle && bf.zone == 0 && tlT > 5.0f) {
      mr->isVisible = false;
      continue;
    }
    if (!isMenuIdle && bf.zone == 1 && (tlT < 4.5f || tlT > 11.5f)) {
      mr->isVisible = false;
      continue;
    }

    const float fi = static_cast<float>(i);
    const float ang = clock * (0.72f + 0.14f * static_cast<float>(i % 3)) + bf.phase;
    const auto sampleBfPos = [&](float a, float clk) -> XMFLOAT3 {
      float cx = 0.0f;
      float cz = 0.0f;
      float rx = 1.6f;
      float rz = 2.2f;
      float baseY = 0.55f;
      if (bf.zone == 0) {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        cx = side * (2.6f + 0.7f * static_cast<float>(i));
        cz = -56.0f + fi * 4.5f;
        baseY = SampleGroundY(ctx, cx, cz) + 0.45f + 0.20f * static_cast<float>(i % 2);
      } else if (bf.zone == 1) {
        cx = (i == 3) ? -4.4f : 4.6f;
        cz = (i == 3) ? -27.5f : -23.5f;
        rx = 1.35f;
        rz = 1.85f;
        baseY = pondY + 0.48f;
      } else {
        const size_t local = i - 5;
        cx = (local % 2 == 0) ? -5.8f : 6.0f;
        cz = -3.5f + static_cast<float>(local) * 3.4f;
        rx = 1.75f;
        rz = 2.4f;
        baseY = SampleGroundY(ctx, cx, cz) + 1.15f + 0.25f * static_cast<float>(local);
      }
      return {cx + std::cos(a) * rx + 0.35f * std::sin(a * 2.1f),
              baseY + 0.32f * std::sin(clk * 2.4f + bf.phase) +
                  0.14f * std::cos(clk * 5.2f + bf.phase),
              cz + std::sin(a * 0.85f) * rz};
    };

    const XMFLOAT3 pos = sampleBfPos(ang, clock);
    const float dxCam = pos.x - camPos.x;
    const float dyCam = pos.y - camPos.y;
    const float dzCam = pos.z - camPos.z;
    if ((dxCam * dxCam + dyCam * dyCam + dzCam * dzCam) < 2.8f * 2.8f) {
      mr->isVisible = false;
      continue;
    }

    const float flap = std::sin(clock * (13.5f + fi * 0.8f) + bf.phase);
    const float wingAngle = flap * 0.92f + 0.18f;
    const float cosW = std::cos(wingAngle);
    const float sinW = std::sin(wingAngle);
    for (int v = 2; v < 8; ++v) {
      const float sign = (v < 5) ? -1.0f : 1.0f;
      bf.vertices[v].position.x = sign * kWingSpread[v] * cosW;
      bf.vertices[v].position.y = 0.012f + std::abs(kWingSpread[v]) * sinW;
    }
    if (auto *mesh = ctx.resource.GetMesh(bf.mesh)) {
      mesh->UpdateVertices(ctx.graphics.GetContext(), bf.vertices);
    }

    const XMFLOAT3 nextPos = sampleBfPos(ang + 0.06f, clock + 0.06f);
    const float yaw = std::atan2(nextPos.x - pos.x, nextPos.z - pos.z);
    mr->isVisible = true;
    tr->position = pos;
    const float sc = 1.35f + 0.22f * static_cast<float>(i % 3);
    tr->scale = {sc, sc, sc};
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationRollPitchYaw(-0.18f, yaw, flap * 0.14f));
  }

  for (size_t i = 0; i < m_driftingLeaves.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_driftingLeaves[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_driftingLeaves[i]);
    if (!mr || !tr) {
      continue;
    }
    const float seed = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(seed * 23.17f + 0.9f) * 9311.4f, 1.0f);
    const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
    const float h2 = std::fmod(std::sin(seed * 51.43f + 1.7f) * 6271.9f, 1.0f);
    const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;

    const bool isCourseWing = (!isMenuIdle && i < 18);
    const float life = std::fmod(
        clock * (0.095f + 0.014f * static_cast<float>(i % 5)) + seed * 0.27f,
        1.0f);
    float px = 0.0f;
    float py = 0.0f;
    float pz = 0.0f;
    if (isCourseWing) {
      const float side = (i % 2 == 0) ? -1.0f : 1.0f;
      px = side * (5.0f + 7.5f * u1) + life * 3.8f +
           0.55f * std::sin(clock * 1.9f + seed);
      pz = -54.0f + u2 * 50.0f + life * 2.6f;
      py = SampleGroundY(ctx, px, pz) + 4.4f * (1.0f - life) + 0.35f;
    } else {
      const float side = (i % 2 == 0) ? -1.0f : 1.0f;
      px = side * (4.6f + 6.8f * u1) + life * 3.2f +
           0.48f * std::sin(clock * 1.6f + seed);
      pz = -6.0f + u2 * 26.0f + life * 2.2f;
      py = SampleGroundY(ctx, px, pz) + 4.6f * (1.0f - life) + 0.45f;
    }

    const float dx = px - camPos.x;
    const float dy = py - camPos.y;
    const float dz = pz - camPos.z;
    const float distSq = dx * dx + dy * dy + dz * dz;
    if (distSq < 4.2f * 4.2f || distSq > 48.0f * 48.0f ||
        (isMenuIdle && std::abs(px) < 3.4f && pz < -3.0f)) {
      mr->isVisible = false;
      continue;
    }
    const float s = std::sin(life * kPi) * (0.90f + 0.35f * u1);
    if (s <= 0.03f) {
      mr->isVisible = false;
      continue;
    }
    mr->isVisible = true;
    tr->position = {px, py, pz};
    tr->scale = {s * 0.95f, s * 1.25f, s};
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationRollPitchYaw(
                      clock * 1.65f + seed * 1.3f,
                      clock * 2.15f + seed * 1.7f,
                      clock * 1.25f + seed * 0.8f));
  }
}

void TitleCinematicDirector::UpdateSunShafts(core::GameContext &ctx, float t,
                                             const XMFLOAT3 &camPos,
                                             bool isMenuIdle) {
  constexpr XMFLOAT3 kShaftCenters[8] = {
      {-4.8f, 4.4f, -45.0f}, {3.8f, 4.9f, -40.5f}, {-1.2f, 5.2f, -34.5f},
      {-7.5f, 5.8f, -25.0f}, {8.0f, 6.2f, -21.0f},
      {-9.2f, 6.5f, 14.5f},  {9.5f, 7.0f, 18.0f},  {0.8f, 7.4f, 24.0f},
  };
  const XMVECTOR sunAxis =
      XMVector3Normalize(XMVectorSet(0.42f, 0.56f, 0.71f, 0.0f));
  for (size_t s = 0; s < m_sunShafts.size(); ++s) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_sunShafts[s]);
    auto *tr = ctx.world.Get<components::Transform>(m_sunShafts[s]);
    if (!mr || !tr) {
      continue;
    }
    float shaftEnv = 0.0f;
    if (isMenuIdle) {
      shaftEnv = (s >= 5) ? 0.68f : 0.0f;
    } else if (s < 3) {
      shaftEnv = Smooth(-4.65f, -3.55f, t) * (1.0f - Smooth(2.75f, 3.95f, t));
    } else if (s < 5) {
      shaftEnv = Smooth(5.2f, 6.4f, t) * (1.0f - Smooth(9.4f, 10.8f, t)) * 0.95f;
    } else {
      shaftEnv = Smooth(11.6f, 13.5f, t) * (1.0f - Smooth(15.2f, 17.0f, t) * 0.32f);
    }
    mr->isVisible = shaftEnv > 0.01f;
    if (!mr->isVisible) {
      continue;
    }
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
    const float wScale = (s >= 5 ? 1.30f : 1.0f) + 0.14f * static_cast<float>(s % 3);
    tr->scale = {wScale, 1.0f, 1.0f};
    XMStoreFloat4(&tr->rotation, XMQuaternionRotationMatrix(rot));
    const float pulse =
        0.42f +
        0.09f * std::sin(m_sceneClock * 1.05f + static_cast<float>(s) * 2.1f);
    mr->color = {1.34f, 1.06f, 0.62f, shaftEnv * pulse};
  }
}

void TitleCinematicDirector::UpdateLensFlares(core::GameContext &ctx,
                                              const XMFLOAT3 &camPos,
                                              const XMFLOAT4 &camRot, float t,
                                              bool isMenuIdle) {
  const XMMATRIX camRotMat = XMMatrixRotationQuaternion(XMLoadFloat4(&camRot));
  const XMVECTOR camFwdVec = XMVector3Normalize(camRotMat.r[2]);
  const XMVECTOR sunDir =
      XMVector3Normalize(XMVectorSet(0.42f, 0.56f, 0.71f, 0.0f));
  const float sunCos = XMVectorGetX(XMVector3Dot(camFwdVec, sunDir));
  const float angleEnv = Smooth(0.32f, 0.80f, sunCos);
  const float timeEnv =
      isMenuIdle ? 0.36f : (1.0f - Smooth(15.2f, 17.0f, t) * 0.64f);
  const float flareEnv = angleEnv * timeEnv;

  constexpr float kGhostT[10] = {0.0f,  0.0f,  0.20f, 0.42f, 0.65f,
                                 0.86f, 1.12f, 1.38f, 1.65f, 1.94f};
  constexpr float kFlareScales[10] = {0.72f, 0.24f, 0.16f, 0.075f, 0.36f,
                                      0.095f, 0.145f, 0.068f, 0.105f, 0.18f};
  constexpr float kFlareAlphas[10] = {0.38f, 0.52f, 0.32f, 0.30f, 0.24f,
                                      0.34f, 0.28f, 0.24f, 0.28f, 0.22f};
  if (flareEnv <= 0.01f) {
    for (const auto e : m_lensFlares) {
      if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
        mr->isVisible = false;
      }
    }
    return;
  }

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
    const float shimmer =
        0.82f + 0.18f * std::sin(m_sceneClock * 2.4f + static_cast<float>(f) * 1.1f);
    const float centerGhost = (!isMenuIdle && f == 6)
        ? 0.25f + 0.75f * Smooth(2.35f, 3.10f, t) : 1.0f;
    mr->color.w = flareEnv * kFlareAlphas[f] * shimmer * centerGhost;
    const XMVECTOR ghostPos = XMVectorLerp(pSun, pCenter, kGhostT[f]);
    XMStoreFloat3(&tr->position, ghostPos);
    if (f == 0 || f == 4) {
      XMStoreFloat4(&tr->rotation, streakRot);
      const float h = (f == 0) ? 0.022f : 0.015f;
      tr->scale = {h, kFlareScales[f], h};
    } else {
      tr->rotation = camRot;
      const float sz = kFlareScales[f];
      tr->scale = {sz, sz, sz};
    }
  }
}

void TitleCinematicDirector::UpdateSceneryShockwave(core::GameContext &ctx,
                                                    float t,
                                                    bool isMenuIdle) {
  XMFLOAT4 params{0.0f, 0.0f, 0.0f, 0.0f};
  if (!isMenuIdle && t >= kGlobeAppearTime && t < kGlobeAppearTime + 3.80f) {
    const float shockAge = t - kGlobeAppearTime;
    const float shockRadius = 4.0f + shockAge * 15.0f;
    const float shockStrength =
        Smooth(0.0f, 0.12f, shockAge) *
        (1.0f - Smooth(1.80f, 3.65f, shockAge)) * 1.45f;
    params = {0.0f, 0.0f, shockRadius, shockStrength};
  }
  for (const auto e : m_sceneryFoliageEntities) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) {
      mr->articleOverlayUv = params;
    }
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

  const float prevT = m_time - kLeadIn;
  m_time = std::min(m_time + dt, kDuration);
  if (auto *cover = ctx.world.Get<components::UIText>(m_introCover)) {
    cover->opacity = 1.0f - Smooth(0.0f, 0.85f, m_time);
    cover->visible = cover->opacity > 0.0f;
  }
  const float t = m_time - kLeadIn;
  m_sceneClock += dt;
  TitleFrameCapture::Instance().SetTimelineTime(m_time);

  if (auto *skybox = ctx.world.Get<components::Skybox>(m_refs.skyboxEntity)) {
    skybox->time = m_sceneClock;
  }

  UpdateCamera(ctx, t);
  UpdateGolfer(ctx, t, dt);
  UpdateBirds(ctx, m_sceneClock, t);
  UpdateLilyPads(ctx, m_sceneClock, t);
  UpdateAzaleaPetals(ctx, m_sceneClock, t);

  XMFLOAT3 ballPos{};
  XMFLOAT3 ballVel{};
  bool ballActive = false;
  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 camPos = camTr ? camTr->position : XMFLOAT3{0.0f, 4.2f, -12.0f};
  m_biomes.Update(ctx, t, camPos,
                  camTr ? camTr->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f});
  UpdateButterfliesAndLeaves(ctx, m_sceneClock, t, camPos, false);
  UpdateSceneryShockwave(ctx, t, false);
  UpdateBallAndRibbons(ctx, t, camPos, ballPos, ballVel, ballActive);
  UpdateKnowledgeNetwork(ctx, t, camPos);

  UpdateArticlePages(ctx, prevT, t, dt);
  UpdateShardsAndParticles(ctx, prevT, t, dt, camPos, ballPos, ballVel,
                           ballActive);
  UpdatePostProcess(ctx, t);
  UpdateAudioCues(ctx, prevT, t);

  const float globeReveal =
      Smooth(kGlobeAppearTime - 0.10f, kGlobeAppearTime + 0.70f, t);
  const float teeRise = Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.72f, t);
  const float birthGlow =
      0.88f * Smooth(kGlobeAppearTime, kGlobeAppearTime + 0.28f, t) *
      (1.0f - Smooth(kGlobeAppearTime + 1.05f, kGlobeAppearTime + 2.35f, t));
  const float sweepProgress =
      Smooth(kGlobeAppearTime, kGlobeAppearTime + 1.35f, t);
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    const float s = 3.42f * (0.94f + 0.06f * globeReveal +
                             0.035f * std::sin(globeReveal * kPi));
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

  const auto camSample = m_camPosSpline.EvaluateCamera(t);
  const auto camLookSample = m_camLookSpline.EvaluateCamera(t);
  XMFLOAT3 camFwd{camLookSample.position.x - camSample.position.x, 0.0f,
                  camLookSample.position.z - camSample.position.z};
  const float fwdLen = std::sqrt(camFwd.x * camFwd.x + camFwd.z * camFwd.z);
  if (fwdLen > 1.0e-4f) {
    camFwd.x /= fwdLen;
    camFwd.z /= fwdLen;
  } else {
    camFwd = {0.0f, 0.0f, 1.0f};
  }
  UpdateGrassWindAndImpulses(ctx, prevT, t, dt, camPos, camFwd, ballPos,
                             ballActive);

  if (auto *shadowFocusTr =
          ctx.world.Get<components::Transform>(m_refs.shadowFocusEntity)) {
    const float focusMix = Smooth(11.0f, 13.5f, t);
    const XMFLOAT3 trackFocus =
        ballActive ? ballPos : camLookSample.position;
    shadowFocusTr->position = {
        trackFocus.x + (0.0f - trackFocus.x) * focusMix,
        trackFocus.y + (2.70f - trackFocus.y) * focusMix,
        trackFocus.z + (0.0f - trackFocus.z) * focusMix};
  }

  UpdateUiChoreography(ctx, t - kUiDelay, false);

  if (m_time >= kDuration) {
    m_biomes.Reset(ctx);
    if (auto *globeMr = ctx.world.Get<components::MeshRenderer>(m_refs.globeEntity)) {
      globeMr->articleOverlayUv = {0.0f, 0.0f, 0.0f, 0.0f};
    }
    ResetTitlePostProcess(ctx);
    UpdateUiChoreography(ctx, kTimelineEnd, true);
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
  const auto posSample = m_camPosSpline.EvaluateCamera(t);
  const auto lookSample = m_camLookSpline.EvaluateCamera(t);

  XMFLOAT3 eye = posSample.position;
  if (t < 2.65f) {
    const float groundY = SampleGroundY(ctx, eye.x, eye.z);
    const float u = std::clamp((t + kLeadIn) / (kLeadIn - 1.65f), 0.0f, 1.0f);
    const float descent = u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
    const float clearance = 0.18f + 20.32f * (1.0f - descent);
    const float release = Smooth(1.35f, 2.65f, t);
    const float groundRelativeY = groundY + clearance;
    eye.y = groundRelativeY + (eye.y - groundRelativeY) * release;
  }
  const float groundFollow = 1.0f - Smooth(2.20f, 3.20f, t);
  if (groundFollow > 0.001f) {
    const float minGroundY = SampleGroundY(ctx, eye.x, eye.z) + 0.13f;
    if (eye.y < minGroundY) {
      eye.y += (minGroundY - eye.y) * groundFollow;
    }
  }
  const float sprintEnv = Smooth(-1.20f, -0.10f, t) * (1.0f - Smooth(1.80f, 2.90f, t));
  if (sprintEnv > 0.001f) {
    eye.x += std::sin(t * 2.3f) * 0.008f * sprintEnv;
    eye.y += std::cos(t * 2.9f) * 0.006f * sprintEnv;
  }
  const float launchLag = Smooth(4.15f, 4.32f, t) *
                          (1.0f - Smooth(4.32f, 4.95f, t));
  if (launchLag > 0.0f) {
    const auto launch = m_ballSpline.EvaluateSmooth(4.32f);
    XMVECTOR direction = XMLoadFloat3(&launch.tangent);
    if (XMVectorGetX(XMVector3LengthSq(direction)) > 1.0e-6f) {
      direction = XMVector3Normalize(direction);
      XMStoreFloat3(&eye, XMVectorSubtract(XMLoadFloat3(&eye),
                                           XMVectorScale(direction, 0.45f * launchLag)));
    }
  }
  if (t >= kShotImpactTime && t < kShotImpactTime + 0.28f) {
    const float impactAge = t - kShotImpactTime;
    const float shakeAmp =
        0.015f * Smooth(0.0f, 0.035f, impactAge) * std::exp(-impactAge * 9.0f) *
        (1.0f - Smooth(0.18f, 0.28f, impactAge));
    eye.x += std::sin(impactAge * 38.0f) * shakeAmp;
    eye.y += std::sin(impactAge * 46.0f) * shakeAmp * 0.65f;
  }

  const XMVECTOR eyeVec = XMLoadFloat3(&eye);
  XMVECTOR targetVec = XMLoadFloat3(&lookSample.position);
  // メニューの紙が出る前に、視線をなめらかに左へ振る（終わりで kMenuCamLook に一致する）
  targetVec = XMVectorAdd(
      targetVec, XMVectorSet(kMenuCamLook.x * Smooth(kMenuTurnStart, kTimelineEnd, t), 0.0f, 0.0f, 0.0f));
  XMVECTOR approachForward = XMVectorSubtract(targetVec, eyeVec);
  if (XMVectorGetX(XMVector3LengthSq(approachForward)) < 1.0e-6f) {
    approachForward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  } else {
    approachForward = XMVector3Normalize(approachForward);
  }
  const XMVECTOR lightAhead = XMVectorAdd(eyeVec, XMVectorScale(approachForward, 5.5f));
  const XMFLOAT3 teeBall = m_ballSpline.EvaluateSmooth(kShotImpactTime).position;
  const XMVECTOR approachLight = XMVectorLerp(
      lightAhead, XMLoadFloat3(&teeBall), Smooth(1.10f, 2.80f, t));
  XMStoreFloat3(&m_approachLightPos, approachLight);
  const float followLight = 1.0f - Smooth(2.35f, 3.20f, t);
  targetVec = XMVectorLerp(targetVec, approachLight, followLight);
  XMVECTOR fwd = XMVectorSubtract(targetVec, eyeVec);
  if (XMVectorGetX(XMVector3LengthSq(fwd)) < 1.0e-6f) {
    fwd = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  } else {
    fwd = XMVector3Normalize(fwd);
  }

  const XMVECTOR worldUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
  const XMVECTOR right = XMVector3Normalize(XMVector3Cross(worldUp, fwd));
  const auto before = m_camPosSpline.EvaluateCamera(t - 0.35f);
  const auto after = m_camPosSpline.EvaluateCamera(t + 0.35f);
  const XMVECTOR acc = XMVectorScale(
      XMVectorSubtract(XMLoadFloat3(&after.tangent), XMLoadFloat3(&before.tangent)),
      1.0f / 0.70f);
  const float lateralAccel = XMVectorGetX(XMVector3Dot(acc, right));
  const float bankMask = (1.0f - Smooth(10.5f, 13.5f, t));
  const float act1BankBoost = 1.0f + 0.50f * Smooth(-2.80f, -1.40f, t) *
                                         (1.0f - Smooth(2.0f, 3.3f, t));
  const float bankAngle =
      std::clamp(-lateralAccel * 0.0085f * act1BankBoost, -0.045f, 0.045f) *
      bankMask;
  const XMVECTOR bankedUp = XMVector3Rotate(
      worldUp, XMQuaternionRotationAxis(fwd, bankAngle));

  if (auto *tr = ctx.world.Get<components::Transform>(m_refs.cameraEntity)) {
    tr->position = eye;
    const XMMATRIX view = XMMatrixLookAtLH(eyeVec, targetVec, bankedUp);
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationMatrix(XMMatrixInverse(nullptr, view)));
  }

  if (auto *cam = ctx.world.Get<components::Camera>(m_refs.cameraEntity)) {
    const float fGlide = 64.0f + 8.0f * Smooth(-3.75f, -1.35f, t) -
                         24.0f * Smooth(1.95f, 3.90f, t);
    const float fFlight = fGlide + 8.0f * Smooth(4.15f, 5.40f, t);
    const float fBase =
        fFlight + (45.0f - fFlight) * Smooth(11.20f, 15.20f, t);
    float portalBreath = 0.0f;
    for (const auto &page : m_pages) {
      const float breath =
          Smooth(page.hitTime - 0.12f, page.hitTime + 0.22f, t) *
          (1.0f - Smooth(page.hitTime + 0.35f, page.hitTime + 0.95f, t));
      portalBreath = std::max(portalBreath, breath);
    }
    const float shotFocus = Smooth(3.45f, 4.08f, t) *
                            (1.0f - Smooth(4.15f, 4.32f, t));
    const float shotRelease = Smooth(4.15f, 4.24f, t) *
                              (1.0f - Smooth(4.35f, 4.90f, t));
    cam->fov = XMConvertToRadians(fBase + 2.2f * portalBreath -
                                  2.5f * shotFocus + 5.5f * shotRelease);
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

SplineSample TitleCinematicDirector::EvaluateShot(float time) const {
  auto result = m_ballSpline.EvaluateSmooth(time);
  const float water = m_refs.terrainLayout.pondWaterLevelY + 0.12f;
  const float arcHeight = 0.40f;
  const float bounceSpeed = 4.0f * arcHeight / (kWaterSkip2Time - kWaterSkip1Time);
  const auto segment = [&](float start, float end, float y0, float y1,
                           float v0, float v1) {
    const float duration = end - start;
    const float u = std::clamp((time - start) / duration, 0.0f, 1.0f);
    const float u2 = u * u, u3 = u2 * u;
    result.position.y = (2*u3 - 3*u2 + 1)*y0 + (u3 - 2*u2 + u)*duration*v0 +
                        (-2*u3 + 3*u2)*y1 + (u3 - u2)*duration*v1;
    result.tangent.y = ((6*u2 - 6*u)*y0 + (3*u2 - 4*u + 1)*duration*v0 +
                        (-6*u2 + 6*u)*y1 + (3*u2 - 2*u)*duration*v1) / duration;
  };
  if (time >= 6.36f && time < kWaterSkip1Time) {
    const auto start = m_ballSpline.EvaluateSmooth(6.36f);
    segment(6.36f, kWaterSkip1Time, start.position.y, water,
            start.tangent.y, -bounceSpeed);
  } else if (time >= kWaterSkip1Time && time < kWaterSkip2Time) {
    const float duration = kWaterSkip2Time - kWaterSkip1Time;
    const float u = (time - kWaterSkip1Time) / duration;
    result.position.y = water + 4.0f * arcHeight * u * (1.0f - u);
    result.tangent.y = bounceSpeed * (1.0f - 2.0f * u);
  } else if (time >= kWaterSkip2Time && time < 8.05f) {
    const auto end = m_ballSpline.EvaluateSmooth(8.05f);
    segment(kWaterSkip2Time, 8.05f, water, end.position.y, bounceSpeed, end.tangent.y);
  }
  if (time >= 11.15f && time <= 13.25f) {
    const auto orbitCurve = [&](float sampleTime) {
      const float u = (sampleTime - 11.15f) / 2.10f;
      const float angle = std::atan2(-3.20f, -3.60f) +
                          10.0f * kPi * u * (0.42f + 0.58f * u);
      const float baseR = std::sqrt(3.20f * 3.20f + 3.60f * 3.60f);
      const float radius = baseR * (1.0f - 0.34f * Smooth(0.10f, 0.85f, u)) *
                           (1.0f - Smooth(0.85f, 1.0f, u));
      const float weaveY = 0.32f * std::sin(angle * 0.5f + 0.4f) *
                           (1.0f - Smooth(0.75f, 1.0f, u));
      return XMFLOAT3{std::sin(angle) * radius,
                      4.80f - 2.10f * Smooth(0.0f, 1.0f, u) + weaveY,
                      std::cos(angle) * radius};
    };
    const auto orbitPosition = [&](float sampleTime) {
      if (sampleTime <= 11.15f || sampleTime >= 13.25f) {
        return m_ballSpline.EvaluateSmooth(sampleTime).position;
      }
      constexpr float transitionEnd = 11.42f;
      if (sampleTime >= transitionEnd) {
        return orbitCurve(sampleTime);
      }
      const auto start = m_ballSpline.EvaluateSmooth(11.15f);
      const XMFLOAT3 end = orbitCurve(transitionEnd);
      constexpr float step = 0.005f;
      const XMFLOAT3 beforeEnd = orbitCurve(transitionEnd - step);
      const XMFLOAT3 afterEnd = orbitCurve(transitionEnd + step);
      const XMVECTOR endVelocity = XMVectorScale(
          XMVectorSubtract(XMLoadFloat3(&afterEnd), XMLoadFloat3(&beforeEnd)),
          1.0f / (2.0f * step));
      constexpr float duration = transitionEnd - 11.15f;
      const float u = (sampleTime - 11.15f) / duration;
      XMFLOAT3 position{};
      XMStoreFloat3(&position, XMVectorHermite(
          XMLoadFloat3(&start.position),
          XMVectorScale(XMLoadFloat3(&start.tangent), duration),
          XMLoadFloat3(&end), XMVectorScale(endVelocity, duration), u));
      return position;
    };
    result.position = orbitPosition(time);
    constexpr float step = 0.005f;
    const XMFLOAT3 before = orbitPosition(time - step);
    const XMFLOAT3 after = orbitPosition(time + step);
    result.tangent = {(after.x - before.x) / (2.0f * step),
                      (after.y - before.y) / (2.0f * step),
                      (after.z - before.z) / (2.0f * step)};
  }
  return result;
}

void TitleCinematicDirector::UpdateBallAndRibbons(
    core::GameContext &ctx, float t, const XMFLOAT3 &camPos,
    XMFLOAT3 &outBallPos, XMFLOAT3 &outBallVel, bool &outBallActive) {
  outBallActive = t >= kShotImpactTime && t <= 13.26f;
  if (auto *pondMr = ctx.world.Get<components::MeshRenderer>(m_pondEntity)) {
    pondMr->color.x = Smooth(5.80f, 6.60f, t) *
                      (1.0f - Smooth(8.40f, 9.15f, t));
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
  outBallPos = m_approachLightPos;
  outBallVel = {0.0f, 0.0f, 0.0f};
  if (t >= kShotImpactTime) {
    const auto ballSample = EvaluateShot(std::min(t, 13.25f));
    outBallPos = ballSample.position;
    if (outBallActive) {
      outBallVel = ballSample.tangent;
    }
  }

  if (auto *ballMr = ctx.world.Get<components::MeshRenderer>(m_shotBallEntity)) {
    const bool showBall = t > 3.25f && t <= 13.32f;
    ballMr->isVisible = showBall;
    const float fade = 1.0f - Smooth(13.18f, 13.32f, t);
    ballMr->color = {1.0f, 1.0f, 1.0f, fade};
  }
  if (auto *ballTr = ctx.world.Get<components::Transform>(m_shotBallEntity)) {
    ballTr->position = outBallPos;
    const float scaleMult = 0.78f - 0.22f * Smooth(1.0f, 2.80f, t) +
                            0.48f * Smooth(4.22f, 4.95f, t);
    const float birth = Smooth(3.25f, 3.75f, t);
    const float bs = m_shotBallScale * scaleMult * birth;
    ballTr->scale = {bs, bs, bs};
    const float spin = std::max(0.0f, t - kShotImpactTime);
    XMStoreFloat4(&ballTr->rotation,
                  XMQuaternionRotationRollPitchYaw(spin * 14.0f, spin * 5.0f, 0.0f));
  }

  if (t >= -4.80f && t <= 2.80f &&
      (m_approachLightSamples.empty() || t > m_approachLightSamples.back().first)) {
    m_approachLightSamples.emplace_back(t, m_approachLightPos);
  }
  const float oldestLightSample = t - 0.75f;
  m_approachLightSamples.erase(
      std::remove_if(m_approachLightSamples.begin(), m_approachLightSamples.end(),
                     [oldestLightSample](const auto &sample) {
                       return sample.first < oldestLightSample;
                     }),
      m_approachLightSamples.end());
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_approachLightTrail.entity)) {
    const float alpha = Smooth(-4.80f, -4.05f, t) *
                        (1.0f - Smooth(2.15f, 2.80f, t));
    mr->isVisible = alpha > 0.01f && m_approachLightSamples.size() >= 2;
    if (mr->isVisible) {
      std::vector<XMFLOAT3> points;
      points.reserve(m_approachLightTrail.segmentCount + 1);
      const size_t last = m_approachLightSamples.size() - 1;
      for (size_t i = 0; i <= m_approachLightTrail.segmentCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(m_approachLightTrail.segmentCount);
        const float index = (1.0f - u) * static_cast<float>(last);
        const size_t a = std::min(static_cast<size_t>(index), last);
        const size_t b = std::min(a + 1, last);
        const float mix = index - static_cast<float>(a);
        const auto &p = m_approachLightSamples[a].second;
        const auto &q = m_approachLightSamples[b].second;
        points.push_back({p.x + (q.x - p.x) * mix, p.y + (q.y - p.y) * mix,
                          p.z + (q.z - p.z) * mix});
      }
      UpdateRibbonGeometry(ctx, m_approachLightTrail, points, camPos, 0.12f, 0.01f,
                           {1.55f, 1.25f, 0.66f, alpha * 0.90f},
                           {0.72f, 1.00f, 1.28f, 0.0f});
    }
  }

  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_ballRibbon.entity)) {
    const float ribbonAlpha =
        Smooth(kShotImpactTime, kShotImpactTime + 0.15f, t) *
        (1.0f - Smooth(13.10f, 13.65f, t));
    mr->isVisible = ribbonAlpha > 0.01f;
    if (mr->isVisible) {
      std::vector<XMFLOAT3> pts;
      pts.reserve(m_ballRibbon.segmentCount + 1);
      const float span = 1.35f - 0.40f * Smooth(11.40f, 13.05f, t);
      for (size_t i = 0; i <= m_ballRibbon.segmentCount; ++i) {
        const float u =
            static_cast<float>(i) / static_cast<float>(m_ballRibbon.segmentCount);
        const float sampleT =
            std::clamp(t - span * u, kShotImpactTime, 13.25f);
        pts.push_back(EvaluateShot(sampleT).position);
      }
      const float orbitSpeed = Smooth(11.40f, 13.10f, t);
      UpdateRibbonGeometry(ctx, m_ballRibbon, pts, camPos, 0.24f + 0.12f * orbitSpeed, 0.02f,
                           {1.45f, 1.25f, 0.65f, ribbonAlpha * 0.92f},
                           {0.35f, 0.78f, 1.35f, 0.0f});
    }
  }

  const float wakeEnv = Smooth(11.30f, 11.75f, t) *
                        (1.0f - Smooth(13.20f, 13.65f, t));
  for (size_t w = 0; w < m_orbitWake.size(); ++w) {
    auto &wake = m_orbitWake[w];
    auto *mr = ctx.world.Get<components::MeshRenderer>(wake.entity);
    if (!mr) continue;
    mr->isVisible = wakeEnv > 0.01f;
    if (!mr->isVisible) continue;
    std::vector<XMFLOAT3> points;
    points.reserve(wake.segmentCount + 1);
    const float side = w == 0 ? -1.0f : 1.0f;
    for (size_t i = 0; i <= wake.segmentCount; ++i) {
      const float u = static_cast<float>(i) / static_cast<float>(wake.segmentCount);
      const float sampleTime = std::clamp(t - u * (0.72f + 0.16f * w),
                                          11.15f, 13.25f);
      const auto sample = EvaluateShot(sampleTime);
      XMVECTOR tangent = XMLoadFloat3(&sample.tangent);
      XMVECTOR lateral = XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), tangent);
      if (XMVectorGetX(XMVector3LengthSq(lateral)) < 1.0e-6f) {
        lateral = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
      } else {
        lateral = XMVector3Normalize(lateral);
      }
      XMFLOAT3 point{};
      XMStoreFloat3(&point, XMVectorAdd(XMLoadFloat3(&sample.position),
                                        XMVectorScale(lateral, side * 0.24f * u)));
      points.push_back(point);
    }
    const XMFLOAT4 color = w == 0 ? XMFLOAT4{0.45f, 1.15f, 1.65f, wakeEnv * 0.85f}
                                   : XMFLOAT4{1.55f, 1.16f, 0.48f, wakeEnv * 0.75f};
    UpdateRibbonGeometry(ctx, wake, points, camPos, 0.12f, 0.01f, color,
                         {color.x, color.y, color.z, 0.0f});
  }

  for (size_t a = 0; a < 2; ++a) {
    const float startT = m_pages[a].hitTime;
    const float nextHit = m_pages[a + 1].hitTime;
    const float grow = std::clamp((t - startT) / (nextHit - startT), 0.0f, 1.0f);
    const float fade = 1.0f - Smooth(nextHit + 0.15f, nextHit + 0.75f, t);
    const float alpha = grow * fade;
    if (auto *mr =
            ctx.world.Get<components::MeshRenderer>(m_linkArches[a].entity)) {
      mr->isVisible = alpha > 0.01f;
      if (mr->isVisible) {
        std::vector<XMFLOAT3> pts;
        pts.reserve(m_linkArches[a].segmentCount + 1);
        for (size_t i = 0; i <= m_linkArches[a].segmentCount; ++i) {
          const float u =
              static_cast<float>(i) /
              static_cast<float>(m_linkArches[a].segmentCount) * grow;
          pts.push_back(EvaluateShot(startT + (nextHit - startT) * u).position);
        }
        UpdateRibbonGeometry(ctx, m_linkArches[a], pts, camPos, 0.22f, 0.15f,
                             {0.30f, 0.72f, 1.65f, alpha * 0.95f},
                             {0.62f, 1.10f, 1.65f, alpha * 0.85f});
      }
    }
  }

  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 cameraRotation = cameraTransform
                                      ? cameraTransform->rotation
                                      : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};
  const XMMATRIX cameraBasis =
      XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
  const XMVECTOR cameraRight = XMVector3Normalize(cameraBasis.r[0]);
  const XMVECTOR cameraUp = XMVector3Normalize(cameraBasis.r[1]);
  const XMVECTOR cameraForward = XMVector3Normalize(cameraBasis.r[2]);
  const XMVECTOR cameraPosition = XMLoadFloat3(&camPos);

  for (size_t p = 0; p < m_linkImpactRings.size(); ++p) {
    auto &ring = m_linkImpactRings[p];
    auto *mr = ctx.world.Get<components::MeshRenderer>(ring.entity);
    if (!mr) continue;
    const float age = t - m_pages[p].hitTime;
    const float seeking = Smooth(-0.90f, -0.55f, age) *
                          (1.0f - Smooth(-0.10f, 0.0f, age));
    const float impact = Smooth(0.0f, 0.06f, age) *
                         (1.0f - Smooth(0.28f, 0.95f, age));
    const float envelope = std::max(seeking * 0.45f, impact);
    mr->isVisible = envelope > 0.001f;
    if (!mr->isVisible) continue;
    const float radius = age < 0.0f
        ? 0.85f - 0.60f * Smooth(-0.90f, 0.0f, age)
        : 0.25f + 4.1f * Smooth(0.0f, 0.95f, age);
    const XMVECTOR center = XMLoadFloat3(&m_pages[p].hitWorldPos);
    std::vector<XMFLOAT3> pts;
    pts.reserve(ring.segmentCount + 1);
    for (size_t i = 0; i <= ring.segmentCount; ++i) {
      const float angle = 2.0f * kPi * static_cast<float>(i) /
                          static_cast<float>(ring.segmentCount);
      const XMVECTOR offset = XMVectorAdd(
          XMVectorScale(cameraRight, std::cos(angle) * radius),
          XMVectorScale(cameraUp, std::sin(angle) * radius));
      XMFLOAT3 point{};
      XMStoreFloat3(&point, XMVectorAdd(center, offset));
      pts.push_back(point);
    }
    const float ringWidth = age < 0.0f ? 0.045f : 0.13f;
    UpdateRibbonGeometry(ctx, ring, pts, camPos, ringWidth, ringWidth,
                         {0.35f, 0.80f, 1.25f, envelope * 0.75f},
                         {0.95f, 1.05f, 1.25f, envelope * 0.75f});
  }

  for (size_t r = 0; r < m_portalRings.size(); ++r) {
    auto &ring = m_portalRings[r];
    auto *mr = ctx.world.Get<components::MeshRenderer>(ring.entity);
    if (!mr) continue;
    const size_t pageIndex = r / 4;
    const float age = t - m_pages[pageIndex].hitTime -
                      0.13f * static_cast<float>(r % 4);
    const float envelope = Smooth(0.0f, 0.10f, age) *
                           (1.0f - Smooth(0.70f, 1.35f, age));
    mr->isVisible = envelope > 0.001f;
    if (!mr->isVisible) continue;
    const float sampleTime = std::min(m_pages[pageIndex].hitTime + age * 0.75f,
                                      13.25f);
    const auto sample = EvaluateShot(sampleTime);
    XMVECTOR forward = XMLoadFloat3(&sample.tangent);
    if (XMVectorGetX(XMVector3LengthSq(forward)) < 1.0e-6f) {
      forward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    }
    forward = XMVector3Normalize(forward);
    XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    if (std::abs(XMVectorGetX(XMVector3Dot(forward, up))) > 0.95f) {
      up = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    }
    const XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forward));
    up = XMVector3Normalize(XMVector3Cross(forward, right));
    const float radius = (pageIndex == 2 ? 0.65f : 0.42f) + age * 1.85f;
    const XMVECTOR center = XMLoadFloat3(&sample.position);
    std::vector<XMFLOAT3> points;
    points.reserve(ring.segmentCount + 1);
    for (size_t i = 0; i <= ring.segmentCount; ++i) {
      const float angle = 2.0f * kPi * static_cast<float>(i) /
                          static_cast<float>(ring.segmentCount);
      const XMVECTOR offset = XMVectorAdd(
          XMVectorScale(right, std::cos(angle) * radius),
          XMVectorScale(up, std::sin(angle) * radius));
      XMFLOAT3 point{};
      XMStoreFloat3(&point, XMVectorAdd(center, offset));
      points.push_back(point);
    }
    const float width = pageIndex == 2 ? 0.12f : 0.09f;
    const XMFLOAT4 ringColor = pageIndex == 0
        ? XMFLOAT4{0.30f, 0.78f, 1.30f, envelope * 0.68f}
        : (pageIndex == 1 ? XMFLOAT4{1.18f, 0.88f, 0.46f, envelope * 0.68f}
                          : XMFLOAT4{0.75f, 0.94f, 1.32f, envelope * 0.68f});
    UpdateRibbonGeometry(ctx, ring, points, camPos, width, width,
                         ringColor, ringColor);
  }

  float approach = 0.0f;
  for (const auto &page : m_pages) {
    const float surge = Smooth(page.hitTime - 0.85f, page.hitTime - 0.08f, t) *
                        (1.0f - Smooth(page.hitTime + 0.18f,
                                       page.hitTime + 0.75f, t));
    approach = std::max(approach, surge);
  }
  const float speedEnv = Smooth(-4.0f, -2.50f, t) *
                         (1.0f - Smooth(12.55f, 13.40f, t));
  const float act1Sprint = Smooth(-2.40f, -1.25f, t) *
                           (1.0f - Smooth(2.15f, 2.95f, t));
  const float orbitRush = Smooth(11.45f, 13.05f, t) *
                          (1.0f - Smooth(13.25f, 13.70f, t));
  const auto integratedSmooth = [t](float begin, float end) {
    const float duration = end - begin;
    const float u = std::max((t - begin) / duration, 0.0f);
    if (u >= 1.0f) return duration * (u - 0.5f);
    return duration * (u * u * u - 0.5f * u * u * u * u);
  };
  const float windClock = m_sceneClock + 1.80f *
      (integratedSmooth(-2.40f, -1.25f) - integratedSmooth(2.15f, 2.95f));
  for (size_t s = 0; s < m_speedLines.size(); ++s) {
    auto &line = m_speedLines[s];
    auto *mr = ctx.world.Get<components::MeshRenderer>(line.entity);
    if (!mr) continue;
    const float phaseSpeed = 0.48f + 0.035f * static_cast<float>(s % 3);
    const float phase = std::fmod(windClock * phaseSpeed +
                                      static_cast<float>(s) * 0.173f, 1.0f);
    const float envelope = std::max(speedEnv, orbitRush) * std::sin(phase * kPi);
    mr->isVisible = envelope > 0.01f;
    if (!mr->isVisible) continue;
    const float side = (s % 2 == 0) ? -1.0f : 1.0f;
    const float baseLat =
        (1.8f + 0.27f * static_cast<float>(s / 2)) * (1.0f - act1Sprint) +
        (1.38f + 0.22f * static_cast<float>(s / 2)) * act1Sprint;
    const float lateral = side * baseLat;
    const float height = -0.65f + 0.40f * static_cast<float>(s % 4);
    const float front = 12.0f - (8.0f + 2.5f * act1Sprint) * phase;
    std::vector<XMFLOAT3> pts;
    pts.reserve(line.segmentCount + 1);
    for (size_t i = 0; i <= line.segmentCount; ++i) {
      const float u = static_cast<float>(i) / static_cast<float>(line.segmentCount);
      XMVECTOR point = XMVectorAdd(cameraPosition, XMVectorScale(cameraForward, front + u * (4.0f + 5.0f * approach + 4.0f * orbitRush + 4.5f * act1Sprint)));
      point = XMVectorAdd(point, XMVectorScale(cameraRight, lateral * (1.0f + 0.18f * u)));
      point = XMVectorAdd(point, XMVectorScale(cameraUp, height));
      XMFLOAT3 position{};
      XMStoreFloat3(&position, point);
      pts.push_back(position);
    }
    UpdateRibbonGeometry(ctx, line, pts, camPos, 0.018f, 0.075f + 0.035f * approach + 0.025f * act1Sprint,
                         {0.65f, 0.86f, 1.05f, 0.0f},
                         {0.80f, 1.02f, 1.18f, envelope * (0.36f + 0.42f * approach + 0.28f * orbitRush + 0.28f * act1Sprint)});
  }

  const float windAlpha =
      Smooth(-2.65f, -1.85f, t) * (1.0f - Smooth(3.35f, 3.75f, t));
  const float convAlpha =
      Smooth(10.95f, 11.45f, t) * (1.0f - Smooth(12.95f, 13.48f, t));
  constexpr float kLateralBase[3] = {0.56f, 1.18f, 1.95f};
  constexpr float kHeightBase[3] = {0.09f, 0.24f, 0.46f};
  constexpr float kHeightRise[3] = {0.18f, 0.28f, 0.40f};
  constexpr float kHeadWidth[3] = {0.115f, 0.090f, 0.072f};
  constexpr float kPhaseOffset[3] = {0.0f, 2.1f, 4.3f};
  for (size_t k = 0; k < m_windRibbons.size(); ++k) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_windRibbons[k].entity);
    if (!mr) {
      continue;
    }
    const bool showAct1Wind = windAlpha > 0.01f && t < 3.75f;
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
                       -kLeadIn, 3.50f);
        const auto sPos = m_camPosSpline.EvaluateCamera(sampleT);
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
            std::sin(sampleT * 8.5f + u * 3.8f + phaseOffset +
                     static_cast<float>(k) * 1.4f);
        const float lateral = sideSign * (kLateralBase[layer] + lateralWave);
        XMFLOAT3 rightOffset{};
        XMStoreFloat3(&rightOffset, XMVectorScale(rightVec, lateral));
        const float px = sPos.position.x + rightOffset.x;
        const float pz = sPos.position.z + rightOffset.z;
        const float py = SampleGroundY(ctx, px, pz) + kHeightBase[layer] +
                         kHeightRise[layer] * (1.0f - u) +
                         0.09f * std::sin(sampleT * 8.5f + u * kPi + phaseOffset);
        const float follow = Smooth(1.10f, 2.80f, t);
        const float gather = Smooth(2.80f, 3.65f, t);
        const float angle = static_cast<float>(k) * (2.0f * kPi / 6.0f) +
                            m_sceneClock * 0.60f - u * 1.15f;
        const float radius = (1.05f + 0.50f * u) * (1.0f - gather);
        XMVECTOR towardLight = XMLoadFloat3(&m_approachLightPos);
        towardLight = XMVectorAdd(towardLight,
                                  XMVectorScale(cameraRight, std::cos(angle) * radius));
        towardLight = XMVectorAdd(towardLight,
                                  XMVectorScale(cameraUp, std::sin(angle) * radius));
        XMFLOAT3 point{};
        XMStoreFloat3(&point, XMVectorLerp(XMVectorSet(px, py, pz, 1.0f),
                                            towardLight, follow));
        pts.push_back(point);
      }
      const XMFLOAT4 headCol =
          (layer == 2)
              ? XMFLOAT4{1.08f, 1.04f, 0.86f, windAlpha * 0.48f}
              : XMFLOAT4{0.92f, 1.06f, 1.18f,
                         windAlpha * (layer == 0 ? 0.72f : 0.58f)};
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
          m_ballSpline.EvaluateSmooth(kShotImpactTime + 0.02f);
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
      const float r = 0.14f + Smooth(0.0f, 0.42f, shockAge) * 1.65f;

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
      const float w = 0.14f * (0.35f + 0.65f * shockFade);
      const XMFLOAT4 shockCol{1.45f, 1.28f, 0.72f, shockFade * 0.88f};
      UpdateRibbonGeometry(ctx, m_impactShockRing, pts, camPos, w, w, shockCol,
                           shockCol);
    }
  }

  if (auto *meadowMr =
          ctx.world.Get<components::MeshRenderer>(m_meadowShockRing.entity)) {
    const float shockAge = t - kGlobeAppearTime;
    const bool shockActive = shockAge >= 0.0f && shockAge < 3.40f;
    meadowMr->isVisible = shockActive;
    if (shockActive) {
      const float shockRadius = 4.0f + shockAge * 15.0f;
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
                              (1.0f - Smooth(1.10f, 3.30f, shockAge));
      const float w = 1.55f * (0.45f + 0.55f * shockFade);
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
        const float s = 0.72f + 1.15f * Smooth(13.15f, 14.30f, t);
        rayTr->scale = {s, s, s};
        const XMMATRIX billMat = XMMatrixInverse(
            nullptr, XMMatrixLookAtLH(XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f),
                                      toCam, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)));
        const XMVECTOR billQ = XMQuaternionRotationMatrix(billMat);
        const XMVECTOR spinQ =
            XMQuaternionRotationAxis(toCam, (t - 13.15f) * 0.16f);
        XMStoreFloat4(&rayTr->rotation, XMQuaternionMultiply(billQ, spinQ));
      }
      rayMr->color = {1.12f, 1.02f, 0.84f, rayEnv * 0.40f};
    }
  }

  UpdateSunShafts(ctx, t, camPos, false);
}

void TitleCinematicDirector::UpdateKnowledgeNetwork(core::GameContext &ctx,
                                                      float t,
                                                      const XMFLOAT3 &camPos) {
  constexpr float kShellRadius = 1.735f;
  const float assemblySpin = 0.25f * (t - 13.00f);
  const auto *burstCamera = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 cameraRotation = burstCamera
      ? burstCamera->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};
  size_t burstPage = 0;
  for (size_t page = 1; page < m_pages.size(); ++page) {
    if (t >= m_pages[page].hitTime) burstPage = page;
  }
  const auto &impactPage = m_pages[burstPage];
  const float burstAge = t - impactPage.hitTime;
  const auto hitSample = EvaluateShot(impactPage.hitTime);
  XMVECTOR forward = XMLoadFloat3(&hitSample.tangent);
  if (XMVectorGetX(XMVector3LengthSq(forward)) < 1.0e-6f)
    forward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  forward = XMVector3Normalize(forward);
  XMVECTOR right = XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), forward);
  if (XMVectorGetX(XMVector3LengthSq(right)) < 1.0e-6f)
    right = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
  right = XMVector3Normalize(right);
  const XMVECTOR up = XMVector3Normalize(XMVector3Cross(forward, right));
  for (size_t i = 0; i < m_articleBurst.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_articleBurst[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_articleBurst[i]);
    if (!mr || !tr) continue;
    const float seed = static_cast<float>(i);
    const float delay = 0.12f * std::fmod(seed * 0.618034f, 1.0f);
    const float age = burstAge - delay;
    const float fade = Smooth(0.0f, 0.20f, age) *
                       (1.0f - Smooth(1.05f, 1.75f, age));
    mr->isVisible = fade > 0.01f;
    if (!mr->isVisible) continue;
    const float angle = seed * 2.399963f;
    const float speed = 4.0f + 3.8f * std::fmod(seed * 0.381966f, 1.0f);
    const float distance = speed * std::max(age, 0.0f);
    const XMVECTOR radial = XMVectorAdd(XMVectorScale(right, std::cos(angle)),
                                         XMVectorScale(up, std::sin(angle)));
    const XMVECTOR offset = XMVectorAdd(XMVectorScale(radial, distance),
        XMVectorScale(forward, (1.8f + 2.0f * std::fmod(seed * 0.27f, 1.0f)) * age));
    XMStoreFloat3(&tr->position,
                  XMVectorAdd(XMLoadFloat3(&impactPage.hitWorldPos), offset));
    const XMVECTOR tumble = XMQuaternionRotationRollPitchYaw(
        age * (0.5f + std::fmod(seed, 4.0f)), age * 0.65f,
        angle * 0.35f + age * 0.8f);
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionMultiply(tumble, XMLoadFloat4(&cameraRotation)));
    const float size = (0.48f + 0.35f * std::fmod(seed * 0.71f, 1.0f)) * fade;
    tr->scale = {size, size, size};
  }

  for (size_t i = 0; i < m_extraArticles.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_extraArticles[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_extraArticles[i]);
    if (!mr || !tr) {
      continue;
    }
    const auto &slot = m_extraSlots[i];
    const float start = 10.35f + slot.snapOrder * 0.72f + slot.randA * 0.32f;
    const float snapEnd = 11.65f + slot.snapOrder * 1.18f + slot.randB * 0.12f;
    const float appear = Smooth(start, start + 0.28f, t);
    const float crystalStart = 13.22f + slot.snapOrder * 0.42f;
    const float crystalReveal =
        1.0f - Smooth(crystalStart, crystalStart + 0.26f, t);
    mr->isVisible = (appear > 0.01f && crystalReveal > 0.01f);
    if (!mr->isVisible) {
      continue;
    }

    const float rawFly = std::clamp(
        (t - start) / std::max(snapEnd - start, 0.25f), 0.0f, 1.0f);
    const float fly = rawFly * rawFly * (3.0f - 2.0f * rawFly);
    const float snapMorph = Smooth(snapEnd - 0.52f, snapEnd, t);

    const float settleAge = t - snapEnd;
    const float radialBounce =
        (settleAge > 0.0f && settleAge < 0.30f)
            ? std::sin(settleAge * 26.0f) * std::exp(-settleAge * 12.0f) *
                  0.055f
            : 0.0f;

    const float spiralDir = (i % 2 == 0) ? 1.0f : -1.0f;
    const float curTheta =
        (slot.theta - assemblySpin) +
        (1.0f - fly) * (1.55f + slot.randA * 1.10f) * spiralDir;
    const float curPhi =
        std::clamp(slot.phi * (0.45f + 0.55f * fly) +
                       (1.0f - fly) * (slot.randB - 0.5f) * 0.80f,
                   -1.48f, 1.48f);
    const float curR = kShellRadius +
                       (4.0f + slot.randA * 3.6f) * std::pow(1.0f - fly, 1.55f) +
                       radialBounce;
    const XMFLOAT3 dir{std::cos(curPhi) * std::sin(curTheta), std::sin(curPhi),
                       -std::cos(curPhi) * std::cos(curTheta)};
    XMFLOAT3 pos{dir.x * curR, 2.70f + dir.y * curR, dir.z * curR};
    const float depthFlow = (1.0f - fly) * (1.0f - fly);
    pos.z += (4.0f + 7.0f * slot.randA) * depthFlow;
    pos.x += (slot.randB - 0.5f) * 2.4f * depthFlow;
    pos.y += std::sin(slot.theta * 2.0f + t * 1.8f) * 0.35f * depthFlow;
    if (fly < 0.85f && pos.z < -3.8f) {
      const float push = (-3.8f - pos.z) * (1.0f - fly);
      pos.z = -3.8f + push * 0.25f;
      pos.x += ((pos.x >= 0.0f) ? 1.0f : -1.0f) * (1.2f + push * 0.65f);
    }
    tr->position = pos;

    const XMVECTOR tangentQ = BuildSphereTangentRotation(dir);
    const XMVECTOR tumbleQ = XMQuaternionRotationRollPitchYaw(
        (1.0f - fly) * 0.40f, 0.0f,
        (1.0f - fly) * (slot.randB - 0.5f) * 0.85f);
    XMStoreFloat4(&tr->rotation, XMQuaternionMultiply(tumbleQ, tangentQ));

    const float s =
        appear * (1.08f - 0.08f * fly) * (0.94f + 0.12f * slot.randB);
    tr->scale = {s, s, s};

    const float lockFlash =
        0.85f * std::exp(-std::pow((t - snapEnd) / 0.14f, 2.0f));
    mr->color = {1.0f, 1.0f, 1.0f, 1.0f};
    mr->customFlags = {2.0f, snapMorph, 0.0f, 0.0f};
    mr->articleOverlayUv = {lockFlash, crystalReveal,
                            static_cast<float>(i) * 0.173f, snapMorph};
  }
  auto *networkMr = ctx.world.Get<components::MeshRenderer>(m_knowledgeNetwork.entity);
  if (!networkMr) return;
  const float fade = Smooth(11.40f, 11.95f, t) *
                     (1.0f - Smooth(13.65f, 14.35f, t));
  networkMr->isVisible = fade > 0.001f;
  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 camRot = camTr ? camTr->rotation : XMFLOAT4{0, 0, 0, 1};
  const float gather = Smooth(12.05f, 13.30f, t);
  const float release = Smooth(13.30f, 14.60f, t);
  const float radius = 4.7f - 2.90f * gather + 2.60f * release;
  const XMMATRIX rotation = XMMatrixRotationY((t - 11.40f) * 0.65f) *
                            XMMatrixRotationX(0.35f);
  std::array<XMFLOAT3, 12> points{};
  for (size_t i = 0; i < points.size(); ++i) {
    XMVECTOR p = XMVector3Normalize(XMLoadFloat3(&kNetworkPoints[i]));
    p = XMVector3TransformNormal(XMVectorScale(p, radius), rotation);
    XMStoreFloat3(&points[i], XMVectorAdd(p, XMVectorSet(0.0f, 2.70f, 0.0f, 0.0f)));
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_knowledgeNodes[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_knowledgeNodes[i]);
    if (!mr || !tr) continue;
    const float appear = Smooth(11.45f + 0.035f * static_cast<float>(i),
                                11.80f + 0.035f * static_cast<float>(i), t);
    mr->isVisible = fade * appear > 0.01f;
    mr->color = {0.75f, 1.15f, 1.55f, fade * appear * 0.90f};
    tr->position = points[i];
    tr->rotation = camRot;
    const float size = 0.13f + 0.10f * gather;
    tr->scale = {size, size, size};
  }
  if (!networkMr->isVisible) return;
  const XMVECTOR camera = XMLoadFloat3(&camPos);
  for (size_t i = 0; i < 30; ++i) {
    const float delay = 11.55f + 0.025f * static_cast<float>(i);
    const float grow = Smooth(delay, delay + 0.40f, t);
    const XMVECTOR a = XMLoadFloat3(&points[kNetworkEdges[i][0]]);
    const XMVECTOR b = XMVectorLerp(a, XMLoadFloat3(&points[kNetworkEdges[i][1]]), grow);
    XMVECTOR side = XMVector3Cross(XMVectorSubtract(b, a), XMVectorSubtract(camera, a));
    if (XMVectorGetX(XMVector3LengthSq(side)) < 1.0e-6f) {
      side = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    } else {
      side = XMVector3Normalize(side);
    }
    side = XMVectorScale(side, 0.045f + 0.025f * gather);
    const XMVECTOR positions[4] = {XMVectorSubtract(a, side), XMVectorAdd(a, side),
                                    XMVectorSubtract(b, side), XMVectorAdd(b, side)};
    for (size_t j = 0; j < 4; ++j) {
      auto &vertex = m_knowledgeNetwork.vertices[i * 4 + j];
      XMStoreFloat3(&vertex.position, positions[j]);
      vertex.color = {0.48f + 0.62f * gather, 0.95f + 0.20f * gather,
                      1.45f - 0.35f * gather, fade * grow * 0.62f};
    }
  }
  if (auto *mesh = ctx.resource.GetMesh(m_knowledgeNetwork.mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), m_knowledgeNetwork.vertices);
  }
}

void TitleCinematicDirector::RenderPortal(core::GameContext &ctx) {
  if (m_finished) return;
  const float t = m_time - kLeadIn;
  PageActor *active = nullptr;
  size_t activeIndex = 0;
  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    if (t >= page.hitTime - 0.85f && t < kPortalCameraPass[i] + 0.15f) {
      active = &page;
      activeIndex = i;
      break;
    }
  }
  if (!active) return;
  auto *camera = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  auto *preview = ctx.world.Get<components::MeshRenderer>(active->previewEntity);
  if (!camera || !preview) return;
  const unsigned width = (ctx.graphics.GetRenderWidth() + 1u) / 2u;
  const unsigned height = (ctx.graphics.GetRenderHeight() + 1u) / 2u;
  if (!width || !height) return;
  auto *device = ctx.graphics.GetDevice();
  auto *context = ctx.graphics.GetContext();
  if (!m_portalView || width != m_portalWidth || height != m_portalHeight) {
    D3D11_TEXTURE2D_DESC colorDesc = {};
    colorDesc.Width = width;
    colorDesc.Height = height;
    colorDesc.MipLevels = colorDesc.ArraySize = 1;
    colorDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    colorDesc.SampleDesc.Count = 1;
    colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> color, depth;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
    if (FAILED(device->CreateTexture2D(&colorDesc, nullptr, &color)) ||
        FAILED(device->CreateRenderTargetView(color.Get(), nullptr, &target)) ||
        FAILED(device->CreateShaderResourceView(color.Get(), nullptr, &view))) return;
    D3D11_TEXTURE2D_DESC depthDesc = colorDesc;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device->CreateTexture2D(&depthDesc, nullptr, &depth)) ||
        FAILED(device->CreateDepthStencilView(depth.Get(), nullptr, &depthView))) return;
    m_portalColor = color;
    m_portalTarget = target;
    m_portalView = view;
    m_portalDepth = depth;
    m_portalDepthView = depthView;
    m_portalWidth = width;
    m_portalHeight = height;
  }

  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> previousTarget;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilView> previousDepth;
  context->OMGetRenderTargets(1, &previousTarget, &previousDepth);
  UINT viewportCount = 1;
  D3D11_VIEWPORT previousViewport = {};
  context->RSGetViewports(&viewportCount, &previousViewport);
  ID3D11ShaderResourceView *nullView = nullptr;
  context->PSSetShaderResources(0, 1, &nullView);
  auto *target = m_portalTarget.Get();
  context->OMSetRenderTargets(1, &target, m_portalDepthView.Get());
  const float clear[4] = {0.36f, 0.48f, 0.61f, 1.0f};
  context->ClearRenderTargetView(target, clear);
  context->ClearDepthStencilView(m_portalDepthView.Get(),
                                 D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
  D3D11_VIEWPORT viewport = {0.0f, 0.0f, static_cast<float>(width),
                             static_cast<float>(height), 0.0f, 1.0f};
  context->RSSetViewports(1, &viewport);

  std::vector<std::pair<components::MeshRenderer *, bool>> hidden;
  const auto hide = [&](ecs::Entity entity) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(entity)) {
      hidden.emplace_back(mr, mr->isVisible);
      mr->isVisible = false;
    }
  };
  for (const auto &page : m_pages) {
    hide(page.entity);
    hide(page.previewEntity);
    hide(page.searchBarEntity);
  }
  hide(m_shotBallEntity);
  for (const auto entity : m_articleBurst) hide(entity);
  for (const auto &shard : m_shards) hide(shard.entity);
  const auto originalPosition = camera->position;
  const auto shot = EvaluateShot(active->hitTime);
  XMVECTOR forward = XMLoadFloat3(&shot.tangent);
  const float settle = Smooth(kPortalCameraPass[activeIndex] - 0.30f,
                              kPortalCameraPass[activeIndex] + 0.15f, t);
  if (XMVectorGetX(XMVector3LengthSq(forward)) > 1.0e-6f) {
    forward = XMVector3Normalize(forward);
    XMStoreFloat3(&camera->position, XMVectorAdd(
        XMLoadFloat3(&originalPosition), XMVectorScale(forward, 8.0f * (1.0f - settle))));
  }
  const float previewTime = (active->hitTime + 0.90f) * (1.0f - settle) + t * settle;
  m_biomes.Update(ctx, previewTime, camera->position, camera->rotation);
  game::systems::RenderPortalScene(ctx);
  camera->position = originalPosition;
  m_biomes.Update(ctx, t, originalPosition, camera->rotation);
  for (const auto &[renderer, visible] : hidden) renderer->isVisible = visible;
  auto *oldTarget = previousTarget.Get();
  context->OMSetRenderTargets(1, &oldTarget, previousDepth.Get());
  if (viewportCount) context->RSSetViewports(1, &previousViewport);
  preview->textureSRV = m_portalView;
  preview->hasTexture = true;
}

void TitleCinematicDirector::UpdateArticlePages(core::GameContext &ctx,
                                                float prevT, float t,
                                                float dt) {
  constexpr float kSectorCenters[3] = {-0.76f, 0.76f, 0.0f};
  constexpr float kSectorSpans[3] = {0.84f, 0.84f, 0.86f};
  constexpr float kCenterPhis[3] = {-0.16f, -0.16f, 0.26f};
  constexpr float kLatScales[3] = {0.34f, 0.34f, 0.34f};
  constexpr float kLateralSwirl[3] = {-3.20f, 3.20f, 0.0f};
  constexpr float kLiftSwirl[3] = {0.25f, 0.25f, 1.15f};
  constexpr float kForwardSwirl[3] = {-0.35f, -0.35f, -0.55f};

  const float morph = Smooth(10.85f, 13.15f, t);
  const float handoffFade = 1.0f - Smooth(13.38f, 13.98f, t);
  const float assemblySpin = 0.25f * (t - 13.00f);
  const XMFLOAT3 targetCenter{0.0f, 2.70f, 0.0f};

  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    auto *tr = ctx.world.Get<components::Transform>(page.entity);
    auto *mr = ctx.world.Get<components::MeshRenderer>(page.entity);
    if (!tr || !mr) {
      continue;
    }

    XMFLOAT3 hitDir{0.0f, 0.0f, 1.0f};
    const auto hitSample = m_ballSpline.EvaluateSmooth(page.hitTime);
    XMVECTOR hitVec = XMLoadFloat3(&hitSample.tangent);
    if (XMVectorGetX(XMVector3LengthSq(hitVec)) > 1.0e-6f) {
      hitVec = XMVector3Normalize(hitVec);
      XMStoreFloat3(&hitDir, hitVec);
    } else {
      hitVec = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    }
    XMFLOAT3 localHitDir{0.0f, 0.0f, 1.0f};
    XMStoreFloat3(&localHitDir,
                  XMVector3TransformNormal(hitVec, XMMatrixRotationY(-page.yaw)));

    if (!page.impactTriggered && prevT < page.hitTime && t >= page.hitTime) {
      page.impactTriggered = true;
      page.mesh.TriggerImpact(page.texture.linkCenterUv, 8.0f, 0.22f,
                              localHitDir);
    }

    const float barWidth = page.width * 1.04f;
    const float barHeight = barWidth * 0.25f;
    const float yTyping = (i == 1) ? page.hitWorldPos.y - 0.20f
                                   : page.restCenter.y + page.height * 0.18f;
    const float yDocked =
        page.restCenter.y + page.height * 0.50f + barHeight * 0.56f;
    const float barAppear =
        Smooth(page.searchStart, page.searchStart + 0.18f, t);
    const float barFadeOut =
        1.0f - Smooth(page.hitTime, page.hitTime + 0.36f, t);
    const float barAlpha = barAppear * barFadeOut;
    const float barRise =
        Smooth(page.appearStart - 0.04f,
               page.appearStart + page.appearDuration * 0.68f, t);
    const float barY = yTyping + (yDocked - yTyping) * barRise +
                       0.45f * (1.0f - barFadeOut);
    // 検索欄：検索語を打ち込み、記事が開くと記事の上へ退く
    if (auto *sbMr =
            ctx.world.Get<components::MeshRenderer>(page.searchBarEntity)) {
      sbMr->isVisible = barAlpha > 0.005f;
      if (sbMr->isVisible) {
        const float typingProgress = std::clamp(
            (t - page.typeStart) / std::max(page.typeEnd - page.typeStart, 1.0e-4f),
            0.0f, 1.0f);
        const float hitFlash =
            Smooth(page.typeEnd - 0.02f, page.typeEnd + 0.07f, t) *
            (1.0f - Smooth(page.typeEnd + 0.12f, page.typeEnd + 0.42f, t));
        sbMr->customFlags = {3.0f, page.searchBarTex.charCount, 0.0f, 0.0f};
        sbMr->articleOverlayUv = {typingProgress, page.searchBarTex.queryStartU,
                                  page.searchBarTex.queryEndU, hitFlash};
        sbMr->color = {1.0f, 1.0f, 1.0f, barAlpha};
        if (auto *sbTr =
                ctx.world.Get<components::Transform>(page.searchBarEntity)) {
          const float popScale =
              0.86f + 0.14f * barAppear + 0.035f * std::sin(barAppear * kPi);
          sbTr->position = {page.restCenter.x, barY, page.restCenter.z};
          sbTr->scale = {barWidth * popScale, barHeight * popScale, 1.0f};
          XMStoreFloat4(&sbTr->rotation,
                        XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));
        }
      }
    }
    // 打ち抜いた瞬間、リンクの先の記事を一瞬見せる
    if (auto *pvMr =
            ctx.world.Get<components::MeshRenderer>(page.previewEntity)) {
      const float preview = Smooth(page.hitTime - 0.85f, page.hitTime - 0.35f, t) *
          (1.0f - Smooth(kPortalCameraPass[i] - 0.08f,
                         kPortalCameraPass[i] + 0.15f, t));
      pvMr->isVisible = preview > 0.01f;
      if (pvMr->isVisible) {
        pvMr->customFlags = {5.0f, 0.0f, 0.0f, 0.0f};
        pvMr->articleOverlayUv = {
            1.0f / std::max(1u, ctx.graphics.GetRenderWidth()),
            1.0f / std::max(1u, ctx.graphics.GetRenderHeight()), 0.0f, 0.0f};
        pvMr->color = {1.0f, 1.0f, 1.0f, preview};
        if (auto *pvTr = ctx.world.Get<components::Transform>(page.previewEntity)) {
          pvTr->position = {page.hitWorldPos.x + hitDir.x * 0.35f,
                            page.hitWorldPos.y + hitDir.y * 0.35f,
                            page.hitWorldPos.z + hitDir.z * 0.35f};
          pvTr->scale = {2.0f, 2.0f, 1.0f};
          XMStoreFloat4(&pvTr->rotation,
                        XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));
        }
      }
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
    const float portal = Smooth(page.hitTime - 0.85f, page.hitTime - 0.12f, t) *
                         (1.0f - Smooth(kPortalCameraPass[i] + 0.12f,
                                        kPortalCameraPass[i] + 0.35f, t));
    const float nearLinkGlow =
        1.45f * std::exp(-std::pow((t - page.hitTime) / 0.88f, 2.0f));
    mr->customFlags = {0.0f, portal > 0.001f ? 1.0f + portal : emergeGlow,
                       0.0f, 0.0f};

    float midFade = 1.0f;
    if (i == 0) {
      midFade = 1.0f - Smooth(6.60f, 6.95f, t) *
                           (1.0f - Smooth(11.65f, 12.05f, t));
    } else if (i == 1) {
      midFade = 1.0f - Smooth(9.45f, 9.80f, t) *
                           (1.0f - Smooth(11.25f, 11.75f, t));
    }
    const float pageAlpha = handoffFade * midFade;
    mr->isVisible = pageAlpha > 0.01f;
    mr->color = {1.0f, 1.0f, 1.0f, pageAlpha};
    mr->articleOverlayUv = {nearLinkGlow, page.texture.linkCenterUv.x,
                            page.texture.linkCenterUv.y, morph};

    const float swirl = std::sin(morph * kPi);
    const float zMorph = (i < 2) ? Smooth(10.20f, 12.35f, t) : morph;
    tr->position = {
        page.restCenter.x + (targetCenter.x - page.restCenter.x) * morph +
            swirl * kLateralSwirl[i],
        page.restCenter.y + (targetCenter.y - page.restCenter.y) * morph +
            swirl * kLiftSwirl[i],
        page.restCenter.z + (targetCenter.z - page.restCenter.z) * zMorph +
            swirl * kForwardSwirl[i]};
    if (unfold < 1.0f && morph < 0.01f) {
      tr->position.y += (barY - yDocked);
    }
    const float curYaw = page.yaw * (1.0f - morph) + assemblySpin * morph;
    const float impactAge = t - page.hitTime;
    float recoilPitch = 0.0f;
    float recoilYaw = 0.0f;
    float scalePunch = 1.0f;
    if (impactAge >= 0.0f && impactAge < 1.55f) {
      const float punchIn = std::min(impactAge / 0.055f, 1.0f);
      const float damp = std::exp(-impactAge * 3.1f);
      const float spring = std::sin(impactAge * 13.5f) * damp;
      const float planeMask = 1.0f - morph;
      const float recoilDist =
          (0.85f * punchIn * damp + 0.16f * spring) * planeMask;
      tr->position.x += hitDir.x * recoilDist;
      tr->position.y += hitDir.y * recoilDist;
      tr->position.z += hitDir.z * recoilDist;
      recoilPitch = (-0.09f * punchIn * damp + 0.03f * spring) * planeMask;
      recoilYaw = (-localHitDir.x * 0.22f * punchIn * damp) * planeMask;
      scalePunch = 1.0f + 0.065f * spring * planeMask;
    }
    tr->scale = {scalePunch, 2.0f - scalePunch, 1.0f};
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionRotationRollPitchYaw(recoilPitch,
                                                   curYaw + recoilYaw, 0.0f));

    const float preCurl =
        (i < 2) ? Smooth(page.hitTime + 0.18f, page.hitTime + 1.45f, t) *
                      0.55f * (1.0f - Smooth(10.45f, 11.20f, t))
                : 0.0f;
    if (mr->isVisible) {
      page.mesh.Update(ctx, dt, m_sceneClock, 0.85f, morph, preCurl, unfold,
                       kSectorSpans[i], kSectorCenters[i], kLatScales[i],
                       kCenterPhis[i]);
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

  const XMMATRIX mistBasis = XMMatrixRotationQuaternion(XMLoadFloat4(&camRot));
  const float mistEnvelope = Smooth(-4.85f, -4.25f, t) *
                             (1.0f - Smooth(-1.80f, -0.80f, t));
  for (size_t i = 0; i < m_flyoverMist.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_flyoverMist[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_flyoverMist[i]);
    if (!mr || !tr) continue;
    const float index = static_cast<float>(i);
    const float phase = std::fmod(index * 2.31f + (t + 5.0f) * 4.2f, 25.0f);
    const float depth = 4.0f + phase;
    const float x = std::sin(index * 7.13f) * (4.5f + depth * 0.26f);
    const float y = std::cos(index * 3.41f) * 3.2f - 0.8f;
    const XMVECTOR offset = XMVectorAdd(XMVectorScale(mistBasis.r[2], depth),
        XMVectorAdd(XMVectorScale(mistBasis.r[0], x),
                    XMVectorScale(mistBasis.r[1], y)));
    XMStoreFloat3(&tr->position, XMVectorAdd(XMLoadFloat3(&camPos), offset));
    tr->rotation = camRot;
    const float scale = 4.0f + 0.35f * depth;
    tr->scale = {scale, scale * 0.50f, 1.0f};
    const float distanceFade = Smooth(4.0f, 9.0f, depth) *
                               (1.0f - Smooth(22.0f, 29.0f, depth));
    mr->color = {0.88f, 0.94f, 0.91f, mistEnvelope * distanceFade * 0.12f};
    mr->isVisible = mr->color.w > 0.002f;
  }

  const float guidingLight = Smooth(-4.70f, -4.00f, t) *
                             (1.0f - Smooth(3.25f, 3.75f, t));
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_approachGlow)) {
    mr->isVisible = guidingLight > 0.01f;
    mr->color.w = guidingLight * 0.90f;
  }
  if (auto *tr = ctx.world.Get<components::Transform>(m_approachGlow)) {
    tr->position = m_approachLightPos;
    tr->rotation = camRot;
    const float size = 0.27f + 0.15f * Smooth(-4.0f, -1.0f, t) -
                       0.16f * Smooth(2.35f, 3.25f, t);
    tr->scale = {size, size, size};
  }

  const float birthGlow = Smooth(3.35f, 3.65f, t) *
                          (1.0f - Smooth(3.75f, 4.10f, t));
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_ballBirthHalo)) {
    mr->isVisible = birthGlow > 0.01f;
    mr->color.w = birthGlow * 0.35f;
  }
  if (auto *tr = ctx.world.Get<components::Transform>(m_ballBirthHalo)) {
    tr->position = m_approachLightPos;
    tr->rotation = camRot;
    const float size = 0.22f + 0.42f * Smooth(2.55f, 3.25f, t);
    tr->scale = {size, size, size};
  }

  const float shotAge = t - kShotImpactTime;
  const bool showImpact = shotAge >= 0.0f && shotAge < 0.75f;
  const XMFLOAT3 impact = m_ballSpline.EvaluateSmooth(kShotImpactTime).position;
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_shotImpactFlash)) {
    mr->isVisible = showImpact;
    mr->color.w = showImpact ? (1.0f - Smooth(0.03f, 0.22f, shotAge)) : 0.0f;
  }
  if (auto *tr = ctx.world.Get<components::Transform>(m_shotImpactFlash)) {
    tr->position = impact;
    tr->rotation = camRot;
    const float size = 0.45f + 1.65f * Smooth(0.0f, 0.18f, shotAge);
    tr->scale = {size, size, size};
  }
  for (size_t i = 0; i < m_shotImpactStreaks.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_shotImpactStreaks[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_shotImpactStreaks[i]);
    if (!mr || !tr) continue;
    mr->isVisible = showImpact;
    if (!showImpact) continue;
    const float angle = static_cast<float>(i) * 2.399963f;
    const float speed = 3.0f + static_cast<float>(i % 6) * 0.65f;
    const float vx = std::cos(angle) * speed * 0.55f;
    const float vy = std::sin(angle) * speed * 0.45f + 1.1f;
    const float vz = speed * (0.85f + 0.10f * static_cast<float>(i % 4));
    const float travel = (1.0f - std::exp(-shotAge * 2.2f)) / 2.2f;
    tr->position = {impact.x + vx * travel,
                    impact.y + vy * travel - 1.9f * shotAge * shotAge,
                    impact.z + vz * travel};
    const XMMATRIX basis = XMMatrixRotationQuaternion(XMLoadFloat4(&camRot));
    const XMVECTOR velocity = XMVectorSet(vx, vy - 3.8f * shotAge, vz, 0.0f);
    const float vxCam = XMVectorGetX(XMVector3Dot(velocity, basis.r[0]));
    const float vyCam = XMVectorGetX(XMVector3Dot(velocity, basis.r[1]));
    const XMVECTOR roll = XMQuaternionRotationAxis(
        XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), std::atan2(-vxCam, vyCam));
    XMStoreFloat4(&tr->rotation, XMQuaternionMultiply(roll, XMLoadFloat4(&camRot)));
    const float fade = 1.0f - Smooth(0.12f, 0.75f, shotAge);
    const float width = (0.07f + 0.02f * (i % 3)) * fade;
    tr->scale = {width, width * (3.0f + 1.5f * std::exp(-shotAge * 4.0f)), width};
    mr->color.w = fade * 0.85f;
  }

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
      // ボール周辺の気流は進行方向に紙片を引き込み、軌道の周囲へ巻き上げる。
      if (ballActive) {
        const XMVECTOR velocity = XMLoadFloat3(&ballVel);
        const float speed = XMVectorGetX(XMVector3Length(velocity));
        if (speed > 0.01f) {
          const XMVECTOR forward = XMVectorScale(velocity, 1.0f / speed);
          const XMVECTOR offset = XMVectorSubtract(
              XMLoadFloat3(&shard.position), XMLoadFloat3(&ballPos));
          const float along = XMVectorGetX(XMVector3Dot(offset, forward));
          const XMVECTOR radial = XMVectorSubtract(
              offset, XMVectorScale(forward, along));
          const float radius = XMVectorGetX(XMVector3Length(radial));
          if (radius > 0.01f && radius < 4.0f && std::abs(along) < 5.0f) {
            const XMVECTOR radialDir = XMVectorScale(radial, 1.0f / radius);
            const XMVECTOR swirl = XMVector3Cross(forward, radialDir);
            const float influence = (1.0f - Smooth(0.6f, 4.0f, radius)) *
                                    (1.0f - Smooth(1.5f, 5.0f, std::abs(along)));
            const float strength = std::min(speed, 18.0f) * influence;
            const XMVECTOR acceleration = XMVectorScale(
                XMVectorAdd(XMVectorScale(forward, 0.65f),
                            XMVectorAdd(XMVectorScale(swirl, 0.9f),
                                        XMVectorScale(radialDir, -0.18f))),
                strength * dt);
            XMVECTOR shardVelocity = XMLoadFloat3(&shard.velocity);
            XMStoreFloat3(&shard.velocity,
                          XMVectorAdd(shardVelocity, acceleration));
          }
        }
      }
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

  const float grassClearance = camPos.y - SampleGroundY(ctx, camPos.x, camPos.z);
  const float grassActive = Smooth(-2.90f, -1.90f, t) *
                            (1.0f - Smooth(0.45f, 4.0f, grassClearance)) *
                            (1.0f - Smooth(2.5f, 3.3f, t));
  const XMMATRIX grassCamRotation = XMMatrixRotationQuaternion(XMLoadFloat4(&camRot));
  const XMVECTOR flatForward = XMVector3Normalize(
      XMVectorSet(XMVectorGetX(grassCamRotation.r[2]), 0.0f,
                  XMVectorGetZ(grassCamRotation.r[2]), 0.0f));
  const XMVECTOR flatRight = XMVector3Normalize(
      XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), flatForward));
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
        std::fmod(m_sceneClock * (1.25f + 0.18f * (i % 5)) + hashA, 1.0f);
    mr->isVisible = true;
    mr->color.w = grassActive * std::sin(phase * kPi) * 0.78f;
    const float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
    const float lateral = sideSign * (0.22f + 1.05f * hashB + 0.95f * phase);
    const float forward = 1.15f + 4.45f * hashA - phase * 0.85f;
    const float px = camPos.x + XMVectorGetX(flatRight) * lateral +
                     XMVectorGetX(flatForward) * forward;
    const float pz = camPos.z + XMVectorGetZ(flatRight) * lateral +
                     XMVectorGetZ(flatForward) * forward;
    const float py = SampleGroundY(ctx, px, pz) + 0.04f + std::sin(phase * kPi) * (0.24f + 0.32f * hashB);
    tr->position = {px, py, pz};
    const XMVECTOR rollRot = XMQuaternionRotationRollPitchYaw(
        t * (4.0f + (i % 3)) + seed, t * 2.5f + hashB * 6.0f, seed * 0.9f);
    XMStoreFloat4(&tr->rotation,
                  XMQuaternionMultiply(XMLoadFloat4(&camRot), rollRot));
    const float size = 0.026f + 0.011f * (i % 4);
    tr->scale = {size * 0.30f, size * 1.45f, size};
  }

  const float moteEnv = Smooth(-4.50f, -3.45f, t) * (1.0f - Smooth(14.5f, 16.5f, t));
  const float stardustEnv =
      Smooth(12.80f, 13.55f, t) * (1.0f - Smooth(14.95f, 16.45f, t));
  for (size_t i = 0; i < m_motes.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_motes[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_motes[i]);
    if (!mr || !tr) {
      continue;
    }
    const float seed = static_cast<float>(i);
    if (i < 80) {
      const float phase =
          std::fmod(m_sceneClock * (0.14f + 0.02f * (i % 5)) + seed * 0.37f, 1.0f);
      const float moteStrength = 0.22f + 0.30f * Smooth(-3.20f, 0.20f, t);
      const float gatherStart = -1.45f + 0.12f * static_cast<float>(i % 9);
      const float gatherEnd = 3.10f + 0.08f * static_cast<float>(i % 7);
      const float gather = (t < 4.0f) ? Smooth(gatherStart, gatherEnd, t) : 0.0f;
      const float arrivalFade = 1.0f - Smooth(3.35f, 4.0f, t);
      const float laterFade = Smooth(5.0f, 5.8f, t);
      const float alpha = moteEnv * std::sin(phase * kPi) * moteStrength *
                          std::max(arrivalFade, laterFade);
      mr->isVisible = alpha > 0.01f;
      mr->color.w = alpha;
      if (mr->isVisible) {
        const float xOff = (static_cast<float>(i % 16) - 7.5f) * 0.85f +
                           0.45f * std::sin(t * 1.4f + seed);
        const float zOff = 1.8f + static_cast<float>(i % 8) * 2.1f;
        const XMFLOAT3 driftPos{camPos.x + xOff,
                                 std::max(0.2f, camPos.y - 0.5f + phase * 3.2f),
                                 camPos.z + zOff};
        const XMFLOAT3 target = m_approachLightPos;
        const float spiral = std::sin(gather * kPi) * 0.35f;
        const float angle = seed * 2.399963f + t * 1.5f;
        tr->position = {driftPos.x + (target.x - driftPos.x) * gather +
                            std::cos(angle) * spiral,
                        driftPos.y + (target.y - driftPos.y) * gather +
                            0.25f * spiral,
                        driftPos.z + (target.z - driftPos.z) * gather +
                            std::sin(angle) * spiral};
        tr->rotation = camRot;
        const float sz = 0.028f + 0.016f * (i % 3);
        tr->scale = {sz, sz, sz};
      }
    } else {
      const size_t local = i - 80;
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
    mr->color.w = isMist ? fade * 0.24f : fade * (isSparkle ? 0.88f : 0.72f);

    const float u = static_cast<float>(localIdx) / 31.0f;
    const float fan =
        (u - 0.5f) * 2.36f +
        0.24f * std::sin(static_cast<float>(localIdx) * 2.399963f);
    const float az = skipYaw[group] + fan;
    const float skipEnergy = group == 0 ? 1.0f : 0.72f;
    const float speed = ((isMist ? 1.6f : 2.8f) +
                         static_cast<float>(localIdx % 6) * 0.62f) * skipEnergy;
    const float vy0 = ((isMist ? 0.65f : 3.2f) +
                       static_cast<float>(localIdx % 5) * 0.62f) * skipEnergy;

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
                     g == 0 ? 1.0f : 0.72f);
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
    const bool isFirstArticle = (b == 1);
    const float age = t - burst.triggerTime;
    const bool active = age >= 0.0f && age < (isFinale ? 1.35f : 1.15f);
    const float fade =
        active ? (1.0f - Smooth(0.20f, isFinale ? 1.35f : 1.15f, age)) : 0.0f;
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(burst.halo)) {
      mr->isVisible = active;
      mr->color = {burst.color.x, burst.color.y, burst.color.z,
                   fade * (isFinale ? 0.78f : (isFirstArticle ? 0.72f : 0.46f))};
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
      const float r = isFinale ? (2.10f + std::max(age, 0.0f) * 4.40f)
                      : isFirstArticle ? (0.60f + std::max(age, 0.0f) * 3.10f)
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
        const float v = (isFinale ? 3.6f : 2.4f) + static_cast<float>(s % 5) * 0.85f;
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
    const float nextHit = m_pages[a + 1].hitTime;
    const float archGrow = std::clamp((t - startT) / (nextHit - startT), 0.0f, 1.0f);
    const float archFade = 1.0f - Smooth(m_pages[a + 1].hitTime + 0.15f,
                                          m_pages[a + 1].hitTime + 0.75f, t);
    const float rawPhase = archGrow - static_cast<float>(j) * 0.045f;
    const bool pulseVisible =
        (t >= startT && archFade > 0.01f && rawPhase >= 0.0f && rawPhase <= 1.0f);
    mr->isVisible = pulseVisible;
    if (pulseVisible) {
      const float u = std::clamp(rawPhase, 0.0f, 1.0f);
      tr->position = EvaluateShot(startT + (nextHit - startT) * u).position;
      tr->rotation = camRot;
      const float sz = 0.20f + 0.16f * std::sin(u * kPi);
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

  UpdateLensFlares(ctx, camPos, camRot, t, false);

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

  const float cameraClearance = camPos.y - SampleGroundY(ctx, camPos.x, camPos.z);
  const float groundProximity = 1.0f - Smooth(0.35f, 5.0f, cameraClearance);
  const auto cameraMotion = m_camPosSpline.EvaluateCamera(t);
  const float groundSpeed = std::sqrt(cameraMotion.tangent.x * cameraMotion.tangent.x +
                                      cameraMotion.tangent.z * cameraMotion.tangent.z);
  const float speedResponse = 0.72f + 0.28f * Smooth(1.5f, 7.0f, groundSpeed);
  const float camWindStrength =
      1.65f * groundProximity * speedResponse * Smooth(-2.80f, -1.80f, t) *
          (1.0f - Smooth(2.6f, 3.8f, t)) +
      0.85f * Smooth(4.4f, 5.1f, t) * (1.0f - Smooth(11.6f, 12.8f, t));
  const float act1Lead = 1.0f - Smooth(2.4f, 3.6f, t);
  const float gustX = camPos.x + camFwd.x * (2.35f * act1Lead);
  const float gustZ = camPos.z + camFwd.z * (2.35f * act1Lead);
  gust.current = {gustX, gustZ, camWindStrength, 2.45f};
  gust.direction = {camFwd.x, camFwd.z, 1.35f, 2.05f};

  float ballGustStrength = 0.0f;
  const float leadWind = Smooth(-2.80f, -1.80f, t) *
                         (1.0f - Smooth(2.35f, 2.80f, t));
  if (ballActive || leadWind > 0.0f) {
    const float groundBelow = SampleGroundY(ctx, ballPos.x, ballPos.z);
    const float clearance = ballPos.y - groundBelow;
    if (clearance < 3.0f) {
      ballGustStrength = std::clamp(1.0f - clearance / 3.0f, 0.0f, 1.0f) *
                         (ballActive ? 1.0f : 0.75f * leadWind);
    }
  }
  gust.ballGust = {ballPos.x, ballPos.z, ballGustStrength, 2.2f};
  if (t >= kGlobeAppearTime && t < kGlobeAppearTime + 3.40f) {
    const float shockAge = t - kGlobeAppearTime;
    const float shockRadius = 4.0f + shockAge * 15.0f;
    const float shockStrength =
        Smooth(0.0f, 0.14f, shockAge) *
        (1.0f - Smooth(1.10f, 3.30f, shockAge)) * 1.25f;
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

  const float skyR = 1.055f - 0.012f * (1.0f - dawnMix);
  const float skyG = 1.008f;
  const float skyB = 0.905f + 0.032f * (1.0f - dawnMix);
  const XMFLOAT3 endWarmTint{1.038f, 1.005f, 0.942f};
  const XMFLOAT3 baseTint{skyR + (endWarmTint.x - skyR) * endMix,
                          skyG + (endWarmTint.y - skyG) * endMix,
                          skyB + (endWarmTint.z - skyB) * endMix};
  const float rainWorld = Smooth(5.80f, 6.60f, t) *
                          (1.0f - Smooth(8.40f, 9.15f, t));
  const float goldenWorld = Smooth(8.65f, 9.35f, t) *
                            (1.0f - Smooth(10.40f, 11.10f, t));
  const XMFLOAT3 tint{baseTint.x + 0.045f * climaxBell - 0.18f * rainWorld + 0.06f * goldenWorld,
                      baseTint.y + 0.018f * climaxBell - 0.09f * rainWorld + 0.025f * goldenWorld,
                      baseTint.z - 0.032f * climaxBell + 0.035f * rainWorld - 0.07f * goldenWorld};

  const float sat = ((1.12f - 0.02f * (1.0f - dawnMix)) * (1.0f - endMix) + 1.07f * endMix) *
                    (1.0f - 0.22f * rainWorld);
  const float contrast = 1.05f * (1.0f - endMix) + 1.03f * endMix;
  const float anticipation = Smooth(3.30f, 4.02f, t) * (1.0f - Smooth(4.12f, 4.40f, t));
  const float vignette = (0.28f - 0.06f * (1.0f - dawnMix)) * (1.0f - endMix) +
                         0.18f * endMix + 0.06f * anticipation;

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
      0.58f * Smooth(-3.35f, -1.85f, t) *
      (1.0f - Smooth(2.15f, 3.05f, t));
  const float sprintChroma =
      0.0042f * Smooth(-0.50f, 0.30f, t) * (1.0f - Smooth(1.90f, 2.75f, t));
  const float flightBlur = 0.18f * Smooth(4.25f, 4.80f, t) *
                           (1.0f - Smooth(11.80f, 13.10f, t));
  const float finaleRelease = Smooth(13.20f, 13.40f, t) *
                              (1.0f - Smooth(13.75f, 14.75f, t));
  const float orbitRush = Smooth(11.50f, 13.05f, t) *
                          (1.0f - Smooth(13.20f, 13.55f, t));
  float approach = 0.0f;
  for (const auto &page : m_pages) {
    const float surge = Smooth(page.hitTime - 0.85f, page.hitTime - 0.08f, t) *
                        (1.0f - Smooth(page.hitTime + 0.18f,
                                       page.hitTime + 0.75f, t));
    approach = std::max(approach, surge);
  }
  const float radialBlur = std::clamp(
      (glideBlur + flightBlur + 0.27f * approach + 0.20f * orbitRush + 0.52f * impactPulse) * (1.0f - endMix) +
          0.28f * finaleRelease,
      0.0f, 0.75f);
  const float chroma = std::clamp(
      0.006f * impactPulse * (1.0f - endMix) + sprintChroma, 0.0f, 0.012f);

  const float baseBloom = (0.25f * (1.0f - endMix) + 0.22f * endMix) *
                          (1.0f - 0.18f * anticipation);
  const float bloom =
      baseBloom + 0.26f * impactPulse * (1.0f - endMix) + 0.14f * climaxBell +
      0.16f * finaleRelease;
  const float bloomThresh = 0.88f * (1.0f - endMix) + 0.90f * endMix;
  const float bloomSpread = (1.40f + 0.35f * impactPulse) * (1.0f - endMix) + 1.25f * endMix;

  ctx.postProcess->SetColorGrading(tint, 1.0f, sat, contrast);
  ctx.postProcess->SetVignette(vignette, 0.74f, 0.48f);
  ctx.postProcess->SetBloom(bloom, bloomThresh, bloomSpread);
  ctx.postProcess->SetCinematicEffects(radialBlur, chroma);
}

void TitleCinematicDirector::ResetTitlePostProcess(core::GameContext &ctx) {
  if (!ctx.postProcess) {
    return;
  }
  ctx.postProcess->SetColorGrading({1.038f, 1.005f, 0.942f}, 1.0f, 1.07f, 1.03f);
  ctx.postProcess->SetVignette(0.18f, 0.75f, 0.48f);
  ctx.postProcess->SetBloom(0.22f, 0.90f, 1.25f);
  ctx.postProcess->SetCinematicEffects(0.0f, 0.0f);
}

void TitleCinematicDirector::UpdateAudioCues(core::GameContext &ctx,
                                             float prevT, float t) {
  const auto fire = [&](float cueTime, const char *file, float volume) {
    if (prevT < cueTime && t >= cueTime) {
      if (ctx.audio) {
        ctx.audio->PlaySE(ctx, file, volume);
      }
      TitleFrameCapture::Instance().RecordAudioEvent(t + kLeadIn, file, volume);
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

void TitleCinematicDirector::CreateTitleLetterReveal(core::GameContext &ctx) {
  m_titleLetters.clear();
  const auto *logoPtr =
      ctx.world.Get<components::UIText>(m_refs.titleLogoEntity);
  if (!logoPtr || logoPtr->text.empty()) {
    return;
  }
  const components::UIText logo = *logoPtr;
  m_logoBaseX = logo.x;
  m_logoBaseY = logo.y;
  m_logoBaseW = logo.width > 0.0f ? logo.width : core::kVirtualScreenWidth;
  m_logoBaseFont = logo.style.fontSize;
  m_logoBaseShadow = logo.style.shadowOffsetX;
  m_logoBaseOutline = logo.style.outlineWidth;
  m_logoMenuTextW = 0.0f;
  if (m_refs.logoMenuFontSize > 0.0f) {
    // 右上に置いたときの文字列の幅（右端を揃えるため）
    auto menuStyle = logo.style;
    menuStyle.fontSize = m_refs.logoMenuFontSize;
    menuStyle.align = graphics::TextAlign::Left;
    if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
      const auto menuSlots =
          ctx.textRenderer->MeasureCharacterSlots(logo.text, menuStyle, 4000.0f);
      for (const auto &slot : menuSlots) {
        m_logoMenuTextW = std::max(m_logoMenuTextW, slot.left + slot.width);
      }
    }
    if (m_logoMenuTextW <= 0.0f) {
      m_logoMenuTextW = m_refs.logoMenuFontSize * 0.62f *
                        static_cast<float>(logo.text.size());
    }
  }

  const float logoWidth =
      logo.width > 0.0f ? logo.width : core::kVirtualScreenWidth;
  std::vector<graphics::TextCharacterSlot> slots;
  if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
    slots = ctx.textRenderer->MeasureCharacterSlots(logo.text, logo.style,
                                                    logoWidth);
  }
  if (slots.size() != logo.text.size()) {
    slots.clear();
    const float approxCharW = logo.style.fontSize * 0.62f;
    const float totalW =
        approxCharW * static_cast<float>(logo.text.size());
    const float startLeft = (logoWidth - totalW) * 0.5f;
    slots.reserve(logo.text.size());
    for (size_t i = 0; i < logo.text.size(); ++i) {
      slots.push_back(
          {startLeft + static_cast<float>(i) * approxCharW, approxCharW});
    }
  }

  constexpr float kLetterBoxWidth = 220.0f;
  size_t nonSpaceIdx = 0;
  for (size_t i = 0; i < logo.text.size(); ++i) {
    if (logo.text[i] == L' ') {
      continue;
    }
    const auto &slot = slots[i];
    const float slotCenterX = logo.x + slot.left + slot.width * 0.5f;
    const float wordPause = (nonSpaceIdx >= 4) ? 0.10f : 0.0f;
    const float startTime =
        13.90f + static_cast<float>(nonSpaceIdx) * 0.16f + wordPause;

    const ecs::Entity letterEntity = m_owner.Create(ctx.world);
    auto &lt = ctx.world.Add<components::UIText>(letterEntity);
    lt.text = std::wstring(1, logo.text[i]);
    lt.x = slotCenterX - kLetterBoxWidth * 0.5f;
    lt.y = logo.y;
    lt.width = kLetterBoxWidth;
    lt.height = 180.0f;
    lt.style = logo.style;
    lt.style.align = graphics::TextAlign::Center;
    lt.layer = logo.layer;
    lt.opacity = 0.0f;
    lt.visible = false;

    m_titleLetters.push_back({letterEntity, lt.x, lt.y, slotCenterX, startTime,
                              0.88f, logo.style.color});
    ++nonSpaceIdx;
  }
}

void TitleCinematicDirector::UpdateUiChoreography(core::GameContext &ctx,
                                                  float t,
                                                  bool forceComplete) {
  const auto easeCubicOut = [](float start, float dur, float curT) {
    const float p =
        std::clamp((curT - start) / std::max(dur, 1.0e-4f), 0.0f, 1.0f);
    const float inv = 1.0f - p;
    return 1.0f - inv * inv * inv;
  };

  std::unordered_set<ecs::Entity> handled;
  handled.reserve(m_animTexts.size() + m_animImages.size() +
                  m_animButtons.size() + 4);

  // メニューに入るとき、ロゴは中央の大きな姿から右上の小さな姿へ退く
  constexpr float kLogoRetreatStart = 16.02f;
  constexpr float kLogoRetreatEnd = 16.72f;
  const bool logoRetreats = m_refs.logoMenuFontSize > 0.0f && m_logoBaseFont > 0.0f;
  const float logoRetreat =
      !logoRetreats ? 0.0f
      : forceComplete ? 1.0f
                      : Smooth(kLogoRetreatStart, kLogoRetreatEnd, t);

  if (auto *orn =
          ctx.world.Get<components::UIText>(m_refs.titleOrnamentEntity)) {
    handled.insert(m_refs.titleOrnamentEntity);
    if (forceComplete) {
      orn->x = m_ornamentBaseX;
      orn->y = m_ornamentBaseY;
      orn->opacity = 1.0f - logoRetreat;
    } else {
      constexpr float kOrnStart = 14.55f;
      constexpr float kOrnDur = 1.15f;
      const float easeOut = easeCubicOut(kOrnStart, kOrnDur, t);
      orn->opacity = Smooth(kOrnStart, kOrnStart + kOrnDur, t) * (1.0f - logoRetreat);
      orn->x = m_ornamentBaseX;
      orn->y = m_ornamentBaseY - 10.0f * (1.0f - easeOut);
    }
  }

  const bool logoSettled =
      forceComplete || m_titleLetters.empty() || t >= 16.02f;
  if (auto *logo = ctx.world.Get<components::UIText>(m_refs.titleLogoEntity)) {
    handled.insert(m_refs.titleLogoEntity);
    logo->opacity = logoSettled ? 1.0f : 0.0f;
    if (logoRetreats) {
      const float k = logoRetreat;
      // 文字サイズは整数に丸め、縮む間に作られる文字の絵の種類を抑える
      const float fontSize =
          std::round(m_logoBaseFont + (m_refs.logoMenuFontSize - m_logoBaseFont) * k);
      const float sizeRatio = fontSize / m_logoBaseFont;
      const float baseCx = m_logoBaseX + m_logoBaseW * 0.5f;
      const float menuCx = m_refs.logoMenuRight - m_logoMenuTextW * 0.5f;
      const float cx = baseCx + (menuCx - baseCx) * k;
      logo->x = cx - m_logoBaseW * 0.5f;
      logo->width = m_logoBaseW;
      logo->y = m_logoBaseY + (m_refs.logoMenuTop - m_logoBaseY) * k;
      logo->style.fontSize = fontSize;
      logo->style.shadowOffsetX = m_logoBaseShadow * sizeRatio;
      logo->style.shadowOffsetY = m_logoBaseShadow * sizeRatio;
      logo->style.outlineWidth = std::max(1.2f, m_logoBaseOutline * sizeRatio);
    }
  }
  for (const auto &lr : m_titleLetters) {
    auto *lt = ctx.world.Get<components::UIText>(lr.entity);
    if (!lt) {
      continue;
    }
    if (logoSettled) {
      lt->visible = false;
      lt->opacity = 0.0f;
      continue;
    }
    const float p = std::clamp(
        (t - lr.startTime) / std::max(lr.duration, 1.0e-4f), 0.0f, 1.0f);
    const float alpha = Smooth(lr.startTime, lr.startTime + lr.duration, t);
    const float inv = 1.0f - p;
    const float easeOut = 1.0f - inv * inv * inv;
    lt->visible = alpha > 0.001f;
    lt->opacity = alpha;
    const float spreadX =
        (lr.slotCenterX - core::kVirtualScreenWidth * 0.5f) * 0.065f *
        (1.0f - easeOut);
    lt->x = lr.baseX + spreadX;
    lt->y = lr.baseY + 22.0f * (1.0f - easeOut);
    const float glint = std::sin(p * kPi) * 0.55f;
    lt->style.color = {
        lr.baseColor.x + (1.0f - lr.baseColor.x) * glint,
        lr.baseColor.y + (0.99f - lr.baseColor.y) * glint,
        lr.baseColor.z + (0.90f - lr.baseColor.z) * glint,
        lr.baseColor.w,
    };
  }

  for (const auto &rec : m_animTexts) {
    handled.insert(rec.entity);
    auto *ui = ctx.world.Get<components::UIText>(rec.entity);
    if (!ui) {
      continue;
    }
    if (forceComplete) {
      ui->x = rec.baseX;
      ui->y = rec.baseY;
      ui->opacity = 1.0f;
    } else {
      const float easeOut = easeCubicOut(rec.startTime, rec.duration, t);
      ui->opacity = Smooth(rec.startTime, rec.startTime + rec.duration, t);
      ui->x = rec.baseX + rec.offsetX * (1.0f - easeOut);
      ui->y = rec.baseY + rec.offsetY * (1.0f - easeOut);
    }
  }

  for (const auto &rec : m_animImages) {
    handled.insert(rec.entity);
    auto *ui = ctx.world.Get<components::UIImage>(rec.entity);
    if (!ui) {
      continue;
    }
    if (forceComplete) {
      ui->x = rec.baseX;
      ui->y = rec.baseY;
      ui->opacity = 1.0f;
    } else {
      const float easeOut = easeCubicOut(rec.startTime, rec.duration, t);
      ui->opacity = Smooth(rec.startTime, rec.startTime + rec.duration, t);
      ui->x = rec.baseX + rec.offsetX * (1.0f - easeOut);
      ui->y = rec.baseY + rec.offsetY * (1.0f - easeOut);
    }
  }

  for (const auto &rec : m_animButtons) {
    handled.insert(rec.entity);
    auto *btn = ctx.world.Get<components::UIButton>(rec.entity);
    if (!btn) {
      continue;
    }
    btn->visible = true;
    if (forceComplete) {
      btn->x = rec.baseX;
      btn->y = rec.baseY;
      btn->opacity = 1.0f;
    } else {
      const float easeOut = easeCubicOut(rec.startTime, rec.duration, t);
      btn->opacity = Smooth(rec.startTime, rec.startTime + rec.duration, t);
      btn->x = rec.baseX + rec.offsetX * (1.0f - easeOut);
      btn->y = rec.baseY + rec.offsetY * (1.0f - easeOut);
    }
  }

  const float fallbackReveal = forceComplete ? 1.0f : Smooth(15.20f, 16.20f, t);
  for (const auto e : m_refs.fadeTexts) {
    if (handled.find(e) != handled.end()) {
      continue;
    }
    if (auto *ui = ctx.world.Get<components::UIText>(e)) {
      ui->opacity = fallbackReveal;
    }
  }
  for (const auto e : m_refs.fadeImages) {
    if (handled.find(e) != handled.end()) {
      continue;
    }
    if (auto *ui = ctx.world.Get<components::UIImage>(e)) {
      ui->opacity = fallbackReveal;
    }
  }
  for (const auto e : m_refs.menuButtons) {
    if (handled.find(e) != handled.end()) {
      continue;
    }
    if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
      btn->visible = true;
      btn->opacity = fallbackReveal;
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
        origin.y + (0.24f + 0.18f * lobe) * rise * scale,
        origin.y + (0.42f + 0.34f * lobe) * rise * scale,
    };

    for (int r = 0; r < kCrownRings; ++r) {
      const size_t idx = static_cast<size_t>(r) * stride + c;
      auto &v = crown.vertices[idx];
      v.position = {origin.x + cosA * radii[r], heights[r],
                    origin.z + sinA * radii[r]};
      v.normal = {cosA, 0.35f, sinA};
      v.color = {0.92f, 0.98f, 1.04f, fade * (r == 2 ? 0.54f : 0.78f)};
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
  m_skipped = true;
  m_time = kDuration;
  m_biomes.Reset(ctx);
  if (auto *cover = ctx.world.Get<components::UIText>(m_introCover)) {
    cover->visible = false;
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_knowledgeNetwork.entity)) {
    mr->isVisible = false;
  }
  for (const auto node : m_knowledgeNodes) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(node)) {
      mr->isVisible = false;
    }
  }
  for (const auto article : m_extraArticles) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(article)) {
      mr->isVisible = false;
    }
  }
  for (const auto article : m_articleBurst) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(article)) {
      mr->isVisible = false;
    }
  }
  for (const auto mist : m_flyoverMist) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(mist)) {
      mr->isVisible = false;
    }
  }
  for (const auto &ring : m_linkImpactRings) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(ring.entity)) {
      mr->isVisible = false;
    }
  }
  for (const auto &ring : m_portalRings) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(ring.entity)) {
      mr->isVisible = false;
    }
  }
  for (const auto &wake : m_orbitWake) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(wake.entity)) {
      mr->isVisible = false;
    }
  }
  for (const auto &line : m_speedLines) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(line.entity)) {
      mr->isVisible = false;
    }
  }
  TitleFrameCapture::Instance().SetTimelineTime(m_time);

  if (auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity)) {
    camTr->position = kMenuCamPos;
    const XMMATRIX view = XMMatrixLookAtLH(
        XMLoadFloat3(&camTr->position), XMLoadFloat3(&kMenuCamLook),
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
    if (auto *sbMr =
            ctx.world.Get<components::MeshRenderer>(page.searchBarEntity)) {
      sbMr->isVisible = false;
    }
    if (auto *pvMr =
            ctx.world.Get<components::MeshRenderer>(page.previewEntity)) {
      pvMr->isVisible = false;
    }
  }
  for (auto &shard : m_shards) {
    shard.active = false;
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(shard.entity)) {
      mr->isVisible = false;
    }
  }
  m_clubTrailSamples.clear();
  m_approachLightSamples.clear();
  for (const auto e : {m_shotBallEntity, m_shotTeeEntity, m_golferEntity,
                       m_ballRibbon.entity, m_approachLightTrail.entity,
                       m_approachGlow, m_clubRibbon.entity,
                       m_impactShockRing.entity, m_meadowShockRing.entity,
                       m_birthSunburstEntity,
                       m_ballGlintEntity, m_shotImpactFlash, m_ballBirthHalo,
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
  for (const auto e : m_shotImpactStreaks) {
    if (auto *mr = ctx.world.Get<components::MeshRenderer>(e)) mr->isVisible = false;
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

  UpdateBirds(ctx, m_sceneClock, kTimelineEnd);
  UpdateLilyPads(ctx, m_sceneClock, kTimelineEnd);
  UpdateAzaleaPetals(ctx, m_sceneClock, kTimelineEnd);
  const XMFLOAT3 endCamPos = kMenuCamPos;
  const auto *endCamTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT4 endCamRot =
      endCamTr ? endCamTr->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};
  UpdateButterfliesAndLeaves(ctx, m_sceneClock, kTimelineEnd, endCamPos, true);
  UpdateSceneryShockwave(ctx, kTimelineEnd, true);
  UpdateSunShafts(ctx, kTimelineEnd, endCamPos, true);
  UpdateLensFlares(ctx, endCamPos, endCamRot, kTimelineEnd, true);
  ResetTitlePostProcess(ctx);
  UpdateUiChoreography(ctx, kTimelineEnd, true);
  ctx.input.SetMouseCursorVisible(true);
  m_finished = true;
}

void TitleCinematicDirector::UpdateMenuIdle(core::GameContext &ctx,
                                            float dt) {
  m_sceneClock += dt;
  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 camPos =
      camTr ? camTr->position : kMenuCamPos;
  const XMFLOAT4 camRot =
      camTr ? camTr->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};
  UpdateBirds(ctx, m_sceneClock, kTimelineEnd);
  UpdateLilyPads(ctx, m_sceneClock, kTimelineEnd);
  UpdateAzaleaPetals(ctx, m_sceneClock, kTimelineEnd);
  UpdateButterfliesAndLeaves(ctx, m_sceneClock, kTimelineEnd, camPos, true);
  UpdateSceneryShockwave(ctx, kTimelineEnd, true);
  UpdateSunShafts(ctx, kTimelineEnd, camPos, true);
  UpdateLensFlares(ctx, camPos, camRot, kTimelineEnd, true);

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

  for (size_t i = 0; i < m_motes.size(); ++i) {
    auto *mr = ctx.world.Get<components::MeshRenderer>(m_motes[i]);
    auto *tr = ctx.world.Get<components::Transform>(m_motes[i]);
    if (!mr || !tr) {
      continue;
    }
    if (i >= 36) {
      mr->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float phase =
        std::fmod(m_sceneClock * (0.10f + 0.015f * (i % 4)) + seed * 0.37f, 1.0f);
    const float alpha = std::sin(phase * kPi) * 0.26f;
    mr->isVisible = alpha > 0.01f;
    mr->color.w = alpha;
    if (mr->isVisible) {
      const float xPos =
          (static_cast<float>(i % 9) - 4.0f) * 1.9f +
          0.45f * std::sin(m_sceneClock * 0.8f + seed);
      const float zPos = -2.0f + static_cast<float>(i % 4) * 2.8f;
      tr->position = {xPos, 0.7f + phase * 3.6f, zPos};
      tr->rotation = camRot;
      const float sz = 0.028f + 0.014f * (i % 3);
      tr->scale = {sz, sz, sz};
    }
  }
}

void TitleCinematicDirector::BeginMenuLaunch(core::GameContext &ctx) {
  if (const auto *globe =
          ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    m_launchStart = globe->position;
    m_launchBaseRot = globe->rotation;
    m_launchBaseScale = globe->scale.y;
  }
  m_launchTime = 0.0f;
  m_launchTrail.clear();
  m_launchTrailClock = 0.0f;
  m_launchActive = true;
}

void TitleCinematicDirector::UpdateMenuLaunch(core::GameContext &ctx,
                                              float dt) {
  if (!m_launchActive) {
    return;
  }
  m_launchTime += dt;
  const float tau = m_launchTime;
  const float kBaseScale = m_launchBaseScale;

  // CSS の cubic-bezier(x1,y1,x2,y2) と同じ時間の曲げ方
  const auto cssBezier = [](float x1, float y1, float x2, float y2, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    float lo = 0.0f, hi = 1.0f, sp = t;
    for (int i = 0; i < 24; ++i) {
      sp = 0.5f * (lo + hi);
      const float inv = 1.0f - sp;
      const float x = 3.0f * inv * inv * sp * x1 + 3.0f * inv * sp * sp * x2 +
                      sp * sp * sp;
      (x < t ? lo : hi) = sp;
    }
    const float inv = 1.0f - sp;
    return 3.0f * inv * inv * sp * y1 + 3.0f * inv * sp * sp * y2 + sp * sp * sp;
  };

  const auto *camTr = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 camPos =
      camTr ? camTr->position : kMenuCamPos;
  const XMFLOAT4 camRot =
      camTr ? camTr->rotation : XMFLOAT4{0.0f, 0.0f, 0.0f, 1.0f};

  // 球（改善案 2 の HTML と同じ動き。0.76 秒、cubic-bezier(.45,0,.3,1)）
  // HTML は画面上の位置と大きさで動きを決めているので、その値を求めてから
  // カメラの視線に沿って 3D の位置へ戻す（大きさ 1/s は奥行き s 倍で表す）。
  //   18%: scale(1.06, .9) translateY(4%) で少し沈んでつぶれる
  //  100%: translate(55%, -150%) scale(.12) で右上の空の奥へ
  constexpr float kShotDuration = 0.76f;
  constexpr float kSquashAt = 0.18f;
  const float u = cssBezier(0.45f, 0.0f, 0.30f, 1.0f, tau / kShotDuration);
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    const XMVECTOR camP = XMLoadFloat3(&camPos);
    const XMMATRIX camM = XMMatrixRotationQuaternion(XMLoadFloat4(&camRot));
    const XMVECTOR right = camM.r[0];
    const XMVECTOR up = camM.r[1];
    const XMVECTOR fwd = camM.r[2];
    float fovY = XMConvertToRadians(45.0f);
    if (const auto *cam = ctx.world.Get<components::Camera>(m_refs.cameraEntity)) {
      fovY = cam->fov;
    }
    const float ty = std::tan(fovY * 0.5f);
    const float tx = ty * (core::kVirtualScreenWidth / core::kVirtualScreenHeight);

    // 打つ前の球を画面に写した位置と大きさ
    const XMVECTOR rel = XMVectorSubtract(XMLoadFloat3(&m_launchStart), camP);
    const float zc = std::max(0.1f, XMVectorGetX(XMVector3Dot(rel, fwd)));
    const float ndcX0 = XMVectorGetX(XMVector3Dot(rel, right)) / (zc * tx);
    const float ndcY0 = XMVectorGetX(XMVector3Dot(rel, up)) / (zc * ty);
    const float ballPx = kBaseScale / zc / (2.0f * ty) * core::kVirtualScreenHeight;

    // 画面上のずれ（px、下が正）と大きさ（横・縦）
    float offX = 0.0f, offY = 0.0f, scaleX = 1.0f, scaleY = 1.0f;
    const float squashDrop = 0.04f * ballPx * 0.90f;
    if (u < kSquashAt) {
      const float k = u / kSquashAt;
      offY = squashDrop * k;
      scaleX = 1.0f + 0.06f * k;
      scaleY = 1.0f - 0.10f * k;
    } else {
      const float k = (u - kSquashAt) / (1.0f - kSquashAt);
      offX = 0.55f * ballPx * k;
      offY = squashDrop + (-1.50f * ballPx - squashDrop) * k;
      scaleX = 1.06f + (0.12f - 1.06f) * k;
      scaleY = 0.90f + (0.12f - 0.90f) * k;
    }
    const float uniform = std::max(0.05f, 0.5f * (scaleX + scaleY));
    const float ndcX = ndcX0 + offX / (core::kVirtualScreenWidth * 0.5f);
    const float ndcY = ndcY0 - offY / (core::kVirtualScreenHeight * 0.5f);
    const float depth = zc / uniform;
    const XMVECTOR ray = XMVectorAdd(
        fwd, XMVectorAdd(XMVectorScale(right, ndcX * tx), XMVectorScale(up, ndcY * ty)));
    XMStoreFloat3(&globe->position, XMVectorAdd(camP, XMVectorScale(ray, depth)));
    globe->scale = {kBaseScale * scaleX / uniform, kBaseScale * scaleY / uniform,
                    kBaseScale * scaleX / uniform};

    // 打たれた球は前へ転がる向きに回る
    const float spinAngle = 14.0f * std::max(0.0f, u - kSquashAt);
    const XMVECTOR base = XMLoadFloat4(&m_launchBaseRot);
    const XMVECTOR spin = XMQuaternionRotationRollPitchYaw(spinAngle, 0.0f, 0.0f);
    XMStoreFloat4(&globe->rotation, XMQuaternionMultiply(base, spin));
  }

  // 光跡（HTML の .trail: 0.12 秒後から 0.76 秒、不透明度 0 → .9（半ば）→ 0）
  // 先頭が頭（球）、末尾が尾。UpdateBallAndRibbons の m_ballRibbon と同じ並び
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_ballRibbon.entity)) {
    const float trailT = (tau - 0.12f) / kShotDuration;
    if (u > kSquashAt && trailT <= 1.0f) {
      if (const auto *globe =
              ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
        // 点は 1/60 秒ごとに足す（フレームレートで光跡の長さが変わらないように）
        m_launchTrailClock += dt;
        if (m_launchTrail.empty() || m_launchTrailClock >= 1.0f / 60.0f) {
          m_launchTrailClock = 0.0f;
          m_launchTrail.push_back(globe->position);
          if (m_launchTrail.size() > 48) {
            m_launchTrail.erase(m_launchTrail.begin());
          }
        } else {
          m_launchTrail.back() = globe->position; // 頭は毎フレーム球に付いていく
        }
      }
    }
    const float trailAlpha =
        trailT <= 0.0f || trailT >= 1.0f ? 0.0f
        : trailT < 0.5f                  ? 0.9f * trailT / 0.5f
                                         : 0.9f * (1.0f - trailT) / 0.5f;
    if (m_launchTrail.size() >= 2 && trailAlpha > 0.01f) {
      // リボンの頂点数は固定なので、軌跡を segmentCount+1 点に補間する
      const size_t n = m_launchTrail.size();
      std::vector<XMFLOAT3> pts;
      pts.reserve(m_ballRibbon.segmentCount + 1);
      for (size_t i = 0; i <= m_ballRibbon.segmentCount; ++i) {
        const float f = static_cast<float>(i) /
                        static_cast<float>(m_ballRibbon.segmentCount) *
                        static_cast<float>(n - 1);
        const size_t fromHead = std::min(static_cast<size_t>(f), n - 2);
        const float mix = f - static_cast<float>(fromHead);
        const auto &p = m_launchTrail[n - 1 - fromHead];
        const auto &q = m_launchTrail[n - 2 - fromHead];
        pts.push_back({p.x + (q.x - p.x) * mix, p.y + (q.y - p.y) * mix,
                       p.z + (q.z - p.z) * mix});
      }
      mr->isVisible = true;
      // 遠い頭ほど太く、近い尾ほど細くして、画面上ではほぼ同じ太さの白い線に見せる
      UpdateRibbonGeometry(ctx, m_ballRibbon, pts, camPos, 0.9f, 0.1f,
                           {1.35f, 1.35f, 1.35f, trailAlpha},
                           {1.0f, 1.0f, 1.0f, 0.0f});
    } else {
      mr->isVisible = false;
    }
  }

  // 打った瞬間の小さな光（球のカメラ側の面）。広がる白い光は画面側（TitleMenuSheet）
  const XMFLOAT3 contact{m_launchStart.x, m_launchStart.y - 0.3f,
                         m_launchStart.z - 1.6f};
  const float flashP = std::clamp((tau - 0.10f) / 0.30f, 0.0f, 1.0f);
  const bool showFlash = tau >= 0.10f && tau <= 0.40f;
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_shotImpactFlash)) {
    mr->isVisible = showFlash;
    mr->color.w = showFlash ? 0.9f * (1.0f - flashP) : 0.0f;
  }
  if (auto *tr = ctx.world.Get<components::Transform>(m_shotImpactFlash)) {
    const float size = 1.0f + 3.0f * (1.0f - (1.0f - flashP) * (1.0f - flashP));
    tr->position = contact;
    tr->rotation = camRot;
    tr->scale = {size, size, size};
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_ballBirthHalo)) {
    mr->isVisible = false;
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
  m_introCover = 0;
  m_knowledgeNetwork.entity = 0;
  m_knowledgeNodes.fill(0);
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
