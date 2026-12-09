/**
 * @file TitleCourseScenery.cpp
 * @brief TitleCourseScenery の実装
 */

#include "TitleCourseScenery.h"
#include "../../../core/GameContext.h"
#include "../../../ecs/World.h"
#include "../../components/GrassField.h"
#include "../../components/MeshRenderer.h"
#include "../../components/Transform.h"
#include "../../systems/GrassFieldBuilder.h"
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace game::scenes::title_cinematic {
namespace {

using namespace DirectX;

constexpr float kPi = 3.14159265358979323846f;

struct RingSpec {
  float y;
  float radius;
  XMFLOAT3 color;
  float waveAmp;
};

void EmitTriangle(std::vector<graphics::Vertex> &verts,
                  std::vector<uint32_t> &indices, uint32_t i0, uint32_t i1,
                  uint32_t i2) {
  indices.push_back(i0);
  indices.push_back(i1);
  indices.push_back(i2);

  const XMVECTOR p0 = XMLoadFloat3(&verts[i0].position);
  const XMVECTOR p1 = XMLoadFloat3(&verts[i1].position);
  const XMVECTOR p2 = XMLoadFloat3(&verts[i2].position);
  const XMVECTOR faceN =
      XMVector3Cross(XMVectorSubtract(p1, p0), XMVectorSubtract(p2, p0));

  for (const uint32_t idx : {i0, i1, i2}) {
    const XMVECTOR accum = XMVectorAdd(XMLoadFloat3(&verts[idx].normal), faceN);
    XMStoreFloat3(&verts[idx].normal, accum);
  }
}

uint32_t AppendVertex(std::vector<graphics::Vertex> &verts, const XMFLOAT3 &pos,
                      const XMFLOAT2 &uv, const XMFLOAT3 &col) {
  graphics::Vertex v{};
  v.position = pos;
  v.normal = {0.0f, 0.0f, 0.0f};
  v.texCoord = uv;
  v.color = {col.x, col.y, col.z, 1.0f};
  v.tangent = {1.0f, 0.0f, 0.0f};
  v.bitangent = {0.0f, 0.0f, 1.0f};
  verts.push_back(v);
  return static_cast<uint32_t>(verts.size() - 1);
}

void AppendLatheSection(std::vector<graphics::Vertex> &verts,
                        std::vector<uint32_t> &indices,
                        const std::vector<RingSpec> &rings, int segments,
                        float freq, float phaseOffset, bool closeBottom,
                        float bottomCenterOffsetY, const XMFLOAT3 &bottomColor,
                        bool closeTop, float topCenterOffsetY,
                        const XMFLOAT3 &topColor) {
  if (rings.size() < 2 || segments < 3) {
    return;
  }
  const int stride = segments + 1;
  const uint32_t baseIdx = static_cast<uint32_t>(verts.size());

  for (size_t r = 0; r < rings.size(); ++r) {
    const float vCoord =
        static_cast<float>(r) / static_cast<float>(rings.size() - 1);
    const auto &ring = rings[r];
    for (int s = 0; s <= segments; ++s) {
      const float uCoord =
          static_cast<float>(s) / static_cast<float>(segments);
      const float ang = uCoord * 2.0f * kPi;
      const float mod =
          1.0f + ring.waveAmp * std::cos(ang * freq + phaseOffset +
                                         static_cast<float>(r) * 0.75f);
      const float rActual = ring.radius * mod;
      const float yDrop =
          (ring.waveAmp > 0.0f && r == 0)
              ? -0.10f * std::max(0.0f, std::cos(ang * freq + phaseOffset))
              : 0.0f;
      AppendVertex(verts,
                   {rActual * std::cos(ang), ring.y + yDrop,
                    rActual * std::sin(ang)},
                   {uCoord, vCoord}, ring.color);
    }
  }

  for (size_t r = 0; r + 1 < rings.size(); ++r) {
    for (int s = 0; s < segments; ++s) {
      const uint32_t b0 = baseIdx + static_cast<uint32_t>(r) * stride + s;
      const uint32_t b1 = b0 + 1;
      const uint32_t t0 = b0 + stride;
      const uint32_t t1 = t0 + 1;
      EmitTriangle(verts, indices, b0, t0, t1);
      EmitTriangle(verts, indices, b0, t1, b1);
    }
  }

  if (closeBottom) {
    const uint32_t centerIdx = AppendVertex(
        verts, {0.0f, rings.front().y + bottomCenterOffsetY, 0.0f},
        {0.5f, 0.0f}, bottomColor);
    for (int s = 0; s < segments; ++s) {
      const uint32_t r0 = baseIdx + s;
      const uint32_t r1 = r0 + 1;
      EmitTriangle(verts, indices, centerIdx, r0, r1);
    }
  }

  if (closeTop) {
    const uint32_t topStart =
        baseIdx + static_cast<uint32_t>(rings.size() - 1) * stride;
    const uint32_t centerIdx = AppendVertex(
        verts, {0.0f, rings.back().y + topCenterOffsetY, 0.0f}, {0.5f, 1.0f},
        topColor);
    for (int s = 0; s < segments; ++s) {
      const uint32_t r0 = topStart + s;
      const uint32_t r1 = r0 + 1;
      EmitTriangle(verts, indices, centerIdx, r1, r0);
    }
  }
}

void FinalizeNormals(std::vector<graphics::Vertex> &verts) {
  for (auto &v : verts) {
    const XMVECTOR n = XMLoadFloat3(&v.normal);
    if (XMVectorGetX(XMVector3LengthSq(n)) > 1.0e-8f) {
      XMStoreFloat3(&v.normal, XMVector3Normalize(n));
    } else {
      v.normal = {0.0f, 1.0f, 0.0f};
    }
  }
}

resources::MeshHandle GetOrCreatePineMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitleCoursePineTree";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;

  const std::vector<RingSpec> trunk = {
      {-0.35f, 0.26f, {0.30f, 0.20f, 0.13f}, 0.0f},
      {0.45f, 0.19f, {0.36f, 0.24f, 0.16f}, 0.0f},
      {1.55f, 0.13f, {0.40f, 0.27f, 0.18f}, 0.0f},
      {2.40f, 0.07f, {0.42f, 0.29f, 0.19f}, 0.0f},
  };
  AppendLatheSection(verts, indices, trunk, 8, 1.0f, 0.0f, false, 0.0f,
                     {0.30f, 0.20f, 0.13f}, true, 0.05f, {0.42f, 0.29f, 0.19f});

  struct TierSpec {
    float yBot;
    float yTop;
    float rBot;
    float rTop;
    float phase;
    XMFLOAT3 colBot;
    XMFLOAT3 colMid;
    XMFLOAT3 colTop;
  };
  const std::array<TierSpec, 4> tiers = {{
      {1.60f, 3.05f, 2.05f, 0.42f, 0.0f, {0.10f, 0.24f, 0.11f}, {0.20f, 0.44f, 0.17f}, {0.30f, 0.54f, 0.20f}},
      {2.60f, 4.10f, 1.68f, 0.34f, 0.9f, {0.12f, 0.27f, 0.12f}, {0.22f, 0.47f, 0.18f}, {0.32f, 0.56f, 0.21f}},
      {3.65f, 5.15f, 1.28f, 0.24f, 1.8f, {0.15f, 0.31f, 0.14f}, {0.25f, 0.50f, 0.19f}, {0.34f, 0.58f, 0.22f}},
      {4.65f, 6.20f, 0.85f, 0.04f, 2.7f, {0.18f, 0.36f, 0.15f}, {0.28f, 0.53f, 0.20f}, {0.36f, 0.60f, 0.22f}},
  }};

  for (size_t t = 0; t < tiers.size(); ++t) {
    const auto &tier = tiers[t];
    const float yMid = 0.5f * (tier.yBot + tier.yTop);
    const float rMid = 0.5f * (tier.rBot + tier.rTop) * 0.96f;
    const std::vector<RingSpec> rings = {
        {tier.yBot, tier.rBot, tier.colBot, 0.12f},
        {yMid, rMid, tier.colMid, 0.08f},
        {tier.yTop, tier.rTop, tier.colTop, 0.03f},
    };
    AppendLatheSection(verts, indices, rings, 12, 5.0f, tier.phase, true,
                       0.22f, {0.08f, 0.20f, 0.10f}, t + 1 == tiers.size(),
                       0.14f, tier.colTop);
  }

  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

resources::MeshHandle GetOrCreateCypressMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitleCourseCypressTree";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;

  const std::vector<RingSpec> trunk = {
      {-0.35f, 0.18f, {0.30f, 0.20f, 0.13f}, 0.0f},
      {0.55f, 0.14f, {0.35f, 0.24f, 0.16f}, 0.0f},
      {1.35f, 0.10f, {0.39f, 0.27f, 0.18f}, 0.0f},
  };
  AppendLatheSection(verts, indices, trunk, 8, 1.0f, 0.0f, false, 0.0f,
                     {0.30f, 0.20f, 0.13f}, true, 0.04f, {0.39f, 0.27f, 0.18f});

  const std::vector<RingSpec> canopy = {
      {1.00f, 0.42f, {0.08f, 0.22f, 0.12f}, 0.14f},
      {1.80f, 0.88f, {0.11f, 0.27f, 0.13f}, 0.16f},
      {2.35f, 0.68f, {0.13f, 0.30f, 0.14f}, 0.14f},
      {3.20f, 0.98f, {0.16f, 0.36f, 0.16f}, 0.16f},
      {3.90f, 0.74f, {0.18f, 0.39f, 0.17f}, 0.14f},
      {4.75f, 0.88f, {0.21f, 0.44f, 0.18f}, 0.15f},
      {5.55f, 0.62f, {0.24f, 0.48f, 0.19f}, 0.14f},
      {6.45f, 0.44f, {0.26f, 0.50f, 0.20f}, 0.12f},
      {7.35f, 0.14f, {0.28f, 0.52f, 0.21f}, 0.04f},
  };
  AppendLatheSection(verts, indices, canopy, 12, 6.0f, 0.35f, true, 0.15f,
                     {0.07f, 0.19f, 0.10f}, true, 0.28f,
                     {0.28f, 0.52f, 0.21f});

  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

bool IsPlacementClear(float x, float z, const TitleTerrainLayout &layout) {
  if (std::abs(x) < 11.5f && z > -60.0f && z < 10.0f) {
    return false;
  }
  if (std::abs(x) < 10.5f && z >= 0.0f) {
    return false;
  }
  const float dxPond = (x - layout.pondCenterXZ.x) / (layout.pondRadiusX * 1.7f);
  const float dzPond = (z - layout.pondCenterXZ.y) / (layout.pondRadiusZ * 1.7f);
  if ((dxPond * dxPond + dzPond * dzPond) <= 1.0f) {
    return false;
  }
  return true;
}

float SampleGroundHeight(core::GameContext &ctx, float x, float z,
                         float fallbackY) {
  if (const auto *grass = ctx.world.GetGlobal<components::GrassFieldSource>();
      grass && grass->data) {
    return game::systems::SampleGrassFieldHeight(*grass->data, x, z);
  }
  return fallbackY;
}

} // namespace

void PopulateTitleCourseScenery(core::GameContext &ctx,
                                ecs::EntityOwner &owner,
                                const TitleTerrainLayout &layout) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  const auto pineMesh = GetOrCreatePineMesh(ctx);
  const auto cypressMesh = GetOrCreateCypressMesh(ctx);
  const auto cylinderMesh = ctx.resource.LoadMesh("builtin/cylinder");
  const auto sphereMesh = ctx.resource.LoadMesh("builtin/sphere");

  struct TreeSpot {
    float x;
    float z;
  };
  constexpr std::array<TreeSpot, 40> kSpots = {{
      {-16.5f, -54.0f}, {-21.0f, -49.0f}, {-14.5f, -45.0f}, {-24.0f, -42.0f},
      {-18.0f, -37.0f},
      {14.0f, -55.0f},  {18.5f, -48.0f},  {13.5f, -43.0f},  {22.0f, -39.0f},
      {16.5f, -34.0f},
      {14.8f, -29.0f},  {17.5f, -24.0f},  {21.5f, -21.0f},  {15.5f, -17.0f},
      {24.5f, -28.0f},
      {-15.5f, -30.0f}, {-19.5f, -24.0f}, {-14.0f, -18.0f}, {-22.5f, -14.0f},
      {-16.0f, -8.0f},
      {14.5f, -10.0f},  {19.0f, -5.0f},   {15.5f, 2.0f},    {22.5f, 5.0f},
      {-14.5f, 16.0f},  {-20.5f, 22.0f},  {-27.0f, 28.0f},  {-17.5f, 34.0f},
      {-33.0f, 38.0f},
      {14.5f, 15.0f},   {21.0f, 21.0f},   {28.0f, 27.0f},   {18.0f, 34.0f},
      {34.0f, 38.0f},
      {-26.0f, 46.0f},  {-36.0f, 50.0f},  {-44.0f, 44.0f},
      {25.0f, 45.0f},   {35.0f, 50.0f},   {43.0f, 44.0f},
  }};

  for (size_t i = 0; i < kSpots.size(); ++i) {
    const auto spot = kSpots[i];
    if (!IsPlacementClear(spot.x, spot.z, layout)) {
      continue;
    }

    const float idxF = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(idxF * 12.9898f) * 43758.5453f, 1.0f);
    const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
    const float h2 = std::fmod(std::sin(idxF * 78.233f) * 29731.137f, 1.0f);
    const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;

    const float scale = 0.85f + 0.60f * u1;
    const float yaw = u2 * 2.0f * kPi;
    const float groundY =
        SampleGroundHeight(ctx, spot.x, spot.z, layout.terrainOffsetY);
    const bool isCypress = (i % 3 == 1);

    const auto e = owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(e);
    tr.position = {spot.x, groundY, spot.z};
    tr.scale = {scale, scale, scale};
    XMStoreFloat4(&tr.rotation, XMQuaternionRotationRollPitchYaw(0.0f, yaw, 0.0f));

    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = isCypress ? cypressMesh : pineMesh;
    mr.shader = sceneryShader;
    mr.color = {0.90f + 0.18f * u1, 0.94f + 0.12f * u2, 0.88f + 0.16f * u1,
                1.0f};
    mr.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
    mr.castShadow = true;
    mr.isTransparent = false;
    mr.boundsScale = 2.5f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
  }

  constexpr std::array<XMFLOAT2, 3> kFlagPositions = {
      {{-5.2f, -48.5f}, {-5.6f, -25.0f}, {8.5f, -15.5f}}};
  for (const auto &fp : kFlagPositions) {
    const float groundY =
        SampleGroundHeight(ctx, fp.x, fp.y, layout.terrainOffsetY);

    const auto liner = owner.Create(ctx.world);
    auto &linerTr = ctx.world.Add<components::Transform>(liner);
    linerTr.position = {fp.x, groundY + 0.006f, fp.y};
    linerTr.scale = {0.175f, 0.010f, 0.175f};
    auto &linerMr = ctx.world.Add<components::MeshRenderer>(liner);
    linerMr.mesh = cylinderMesh;
    linerMr.shader = sceneryShader;
    linerMr.color = {0.95f, 0.96f, 0.94f, 1.0f};
    linerMr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    linerMr.castShadow = false;
    linerMr.isTransparent = false;
    linerMr.keepsVisibleAtDistance = true;
    linerMr.isVisible = true;

    const auto hole = owner.Create(ctx.world);
    auto &holeTr = ctx.world.Add<components::Transform>(hole);
    holeTr.position = {fp.x, groundY + 0.012f, fp.y};
    holeTr.scale = {0.14f, 0.015f, 0.14f};
    auto &holeMr = ctx.world.Add<components::MeshRenderer>(hole);
    holeMr.mesh = cylinderMesh;
    holeMr.shader = sceneryShader;
    holeMr.color = {0.06f, 0.08f, 0.07f, 1.0f};
    holeMr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    holeMr.castShadow = false;
    holeMr.isTransparent = false;
    holeMr.keepsVisibleAtDistance = true;
    holeMr.isVisible = true;
  }

  constexpr std::array<XMFLOAT2, 2> kStakeCoords = {
      {{-7.8f, -43.5f}, {6.8f, -35.5f}}};
  for (const auto &sp : kStakeCoords) {
    const float groundY =
        SampleGroundHeight(ctx, sp.x, sp.y, layout.terrainOffsetY);
    const auto post = owner.Create(ctx.world);
    auto &postTr = ctx.world.Add<components::Transform>(post);
    postTr.position = {sp.x, groundY + 0.34f, sp.y};
    postTr.scale = {0.06f, 0.72f, 0.06f};
    auto &postMr = ctx.world.Add<components::MeshRenderer>(post);
    postMr.mesh = cylinderMesh;
    postMr.shader = sceneryShader;
    postMr.color = {0.95f, 0.96f, 0.94f, 1.0f};
    postMr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    postMr.castShadow = true;
    postMr.isTransparent = false;
    postMr.keepsVisibleAtDistance = true;
    postMr.isVisible = true;

    const auto band = owner.Create(ctx.world);
    auto &bandTr = ctx.world.Add<components::Transform>(band);
    bandTr.position = {sp.x, groundY + 0.58f, sp.y};
    bandTr.scale = {0.068f, 0.14f, 0.068f};
    auto &bandMr = ctx.world.Add<components::MeshRenderer>(band);
    bandMr.mesh = cylinderMesh;
    bandMr.shader = sceneryShader;
    bandMr.color = {0.94f, 0.76f, 0.24f, 1.0f};
    bandMr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    bandMr.castShadow = false;
    bandMr.isTransparent = false;
    bandMr.keepsVisibleAtDistance = true;
    bandMr.isVisible = true;
  }

  const auto spawnFlower = [&](int idx, float fx, float fz) {
    const float h = std::fmod(std::sin(static_cast<float>(idx) * 41.73f) * 18421.3f, 1.0f);
    const float u = h < 0.0f ? (h + 1.0f) : h;
    const float groundY =
        SampleGroundHeight(ctx, fx, fz, layout.terrainOffsetY);
    const auto fl = owner.Create(ctx.world);
    auto &flTr = ctx.world.Add<components::Transform>(fl);
    flTr.position = {fx, groundY + 0.12f + 0.06f * u, fz};
    flTr.scale = {0.072f, 0.052f, 0.072f};
    auto &flMr = ctx.world.Add<components::MeshRenderer>(fl);
    flMr.mesh = sphereMesh;
    flMr.shader = sceneryShader;
    flMr.color = (idx % 2 == 0) ? XMFLOAT4{0.98f, 0.97f, 0.90f, 1.0f}
                                : XMFLOAT4{0.98f, 0.84f, 0.28f, 1.0f};
    flMr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    flMr.castShadow = false;
    flMr.isTransparent = false;
    flMr.keepsVisibleAtDistance = true;
    flMr.isVisible = true;
  };

  for (int f = 0; f < 30; ++f) {
    const float frac = static_cast<float>(f) / 29.0f;
    const float h = std::fmod(std::sin(static_cast<float>(f) * 19.37f) * 9157.4f, 1.0f);
    const float u = h < 0.0f ? (h + 1.0f) : h;
    const float fz = -59.0f + frac * 17.0f;
    const float pathX = layout.teePositionXZ.x +
                        2.4f * std::sin((fz - layout.teePositionXZ.y) * 0.14f);
    const float sideSign = (f % 2 == 0) ? 1.0f : -1.0f;
    const float lat = 1.7f + u * 3.3f;
    spawnFlower(f, pathX + sideSign * lat, fz);
  }
  for (int f = 0; f < 12; ++f) {
    const float frac = static_cast<float>(f) / 11.0f;
    const float h = std::fmod(std::sin(static_cast<float>(f + 30) * 27.13f) * 7319.8f, 1.0f);
    const float u = h < 0.0f ? (h + 1.0f) : h;
    const float fz = -7.5f + frac * 13.0f;
    const float sideSign = (f % 2 == 0) ? 1.0f : -1.0f;
    const float fx = sideSign * (4.2f + u * 7.0f);
    spawnFlower(30 + f, fx, fz);
  }
}

} // namespace game::scenes::title_cinematic
