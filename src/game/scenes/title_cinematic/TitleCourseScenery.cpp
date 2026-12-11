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
              ? -0.14f * std::max(0.0f, std::cos(ang * freq + phaseOffset))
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

void AppendTaperedSegment(std::vector<graphics::Vertex> &verts,
                          std::vector<uint32_t> &indices, const XMFLOAT3 &start,
                          const XMFLOAT3 &end, float rStart, float rEnd,
                          int slices, const XMFLOAT3 &colStart,
                          const XMFLOAT3 &colEnd, bool closeBottom,
                          bool closeTop) {
  const XMVECTOR pA = XMLoadFloat3(&start);
  const XMVECTOR pB = XMLoadFloat3(&end);
  const XMVECTOR diff = XMVectorSubtract(pB, pA);
  if (XMVectorGetX(XMVector3LengthSq(diff)) < 1.0e-6f || slices < 3) {
    return;
  }
  const XMVECTOR dir = XMVector3Normalize(diff);
  const XMVECTOR ref =
      std::abs(XMVectorGetY(dir)) < 0.90f ? XMVectorSet(0, 1, 0, 0) : XMVectorSet(1, 0, 0, 0);
  const XMVECTOR uAxis = XMVector3Normalize(XMVector3Cross(dir, ref));
  const XMVECTOR vAxis = XMVector3Normalize(XMVector3Cross(uAxis, dir));

  const int stride = slices + 1;
  const uint32_t baseIdx = static_cast<uint32_t>(verts.size());

  for (int r = 0; r < 2; ++r) {
    const XMVECTOR center = (r == 0) ? pA : pB;
    const float rad = (r == 0) ? rStart : rEnd;
    const XMFLOAT3 &col = (r == 0) ? colStart : colEnd;
    const float vCoord = static_cast<float>(r);
    for (int s = 0; s <= slices; ++s) {
      const float uCoord = static_cast<float>(s) / static_cast<float>(slices);
      const float ang = uCoord * 2.0f * kPi;
      const XMVECTOR radial = XMVectorAdd(
          XMVectorScale(uAxis, std::cos(ang) * rad),
          XMVectorScale(vAxis, std::sin(ang) * rad));
      XMFLOAT3 pos{};
      XMStoreFloat3(&pos, XMVectorAdd(center, radial));
      AppendVertex(verts, pos, {uCoord, vCoord}, col);
    }
  }

  for (int s = 0; s < slices; ++s) {
    const uint32_t b0 = baseIdx + static_cast<uint32_t>(s);
    const uint32_t b1 = b0 + 1;
    const uint32_t t0 = b0 + stride;
    const uint32_t t1 = t0 + 1;
    EmitTriangle(verts, indices, b0, t0, t1);
    EmitTriangle(verts, indices, b0, t1, b1);
  }

  if (closeBottom) {
    const uint32_t botIdx = AppendVertex(verts, start, {0.5f, 0.0f}, colStart);
    for (int s = 0; s < slices; ++s) {
      EmitTriangle(verts, indices, botIdx, baseIdx + s, baseIdx + s + 1);
    }
  }
  if (closeTop) {
    const uint32_t topIdx = AppendVertex(verts, end, {0.5f, 1.0f}, colEnd);
    const uint32_t topStart = baseIdx + static_cast<uint32_t>(stride);
    for (int s = 0; s < slices; ++s) {
      EmitTriangle(verts, indices, topIdx, topStart + s + 1, topStart + s);
    }
  }
}

void AppendOrganicBlob(std::vector<graphics::Vertex> &verts,
                       std::vector<uint32_t> &indices, const XMFLOAT3 &center,
                       float rx, float ry, float rz, int rings, int slices,
                       float seed, const XMFLOAT3 &colBottom,
                       const XMFLOAT3 &colMid, const XMFLOAT3 &colTop) {
  if (rings < 2 || slices < 3) {
    return;
  }
  const auto lerpColor = [](const XMFLOAT3 &a, const XMFLOAT3 &b, float t) {
    return XMFLOAT3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                    a.z + (b.z - a.z) * t};
  };
  const int stride = slices + 1;
  const uint32_t baseIdx = static_cast<uint32_t>(verts.size());

  for (int r = 0; r < rings; ++r) {
    const float tLat = static_cast<float>(r) / static_cast<float>(rings - 1);
    const float phi = (-0.43f + 0.86f * tLat) * kPi;
    const float cosPhi = std::cos(phi);
    const float sinPhi = std::sin(phi);
    const float h = std::clamp(sinPhi * 0.5f + 0.5f, 0.0f, 1.0f);
    const XMFLOAT3 col = (h < 0.5f) ? lerpColor(colBottom, colMid, h * 2.0f)
                                    : lerpColor(colMid, colTop, (h - 0.5f) * 2.0f);
    for (int s = 0; s <= slices; ++s) {
      const float uCoord = static_cast<float>(s) / static_cast<float>(slices);
      const float ang = uCoord * 2.0f * kPi;
      const float dx = cosPhi * std::cos(ang);
      const float dy = sinPhi;
      const float dz = cosPhi * std::sin(ang);
      const float mod = std::max(
          0.72f,
          1.0f + 0.14f * std::sin(ang * 3.0f + seed + dy * 2.4f) +
              0.09f * std::cos(ang * 5.0f - seed * 1.7f + phi * 2.0f) +
              0.06f * std::sin(dy * 7.0f + seed * 2.3f));
      AppendVertex(verts,
                   {center.x + dx * rx * mod, center.y + dy * ry * mod,
                    center.z + dz * rz * mod},
                   {uCoord, tLat}, col);
    }
  }

  for (int r = 0; r + 1 < rings; ++r) {
    for (int s = 0; s < slices; ++s) {
      const uint32_t b0 = baseIdx + static_cast<uint32_t>(r) * stride + s;
      const uint32_t b1 = b0 + 1;
      const uint32_t t0 = b0 + stride;
      const uint32_t t1 = t0 + 1;
      EmitTriangle(verts, indices, b0, t0, t1);
      EmitTriangle(verts, indices, b0, t1, b1);
    }
  }

  const float botMod = std::max(0.72f, 1.0f + 0.06f * std::sin(-7.0f + seed * 2.3f));
  const uint32_t botIdx = AppendVertex(
      verts, {center.x, center.y - ry * botMod, center.z}, {0.5f, 0.0f}, colBottom);
  for (int s = 0; s < slices; ++s) {
    EmitTriangle(verts, indices, botIdx, baseIdx + s, baseIdx + s + 1);
  }

  const float topMod = std::max(0.72f, 1.0f + 0.06f * std::sin(7.0f + seed * 2.3f));
  const uint32_t topIdx = AppendVertex(
      verts, {center.x, center.y + ry * topMod, center.z}, {0.5f, 1.0f}, colTop);
  const uint32_t topStart = baseIdx + static_cast<uint32_t>(rings - 1) * stride;
  for (int s = 0; s < slices; ++s) {
    EmitTriangle(verts, indices, topIdx, topStart + s + 1, topStart + s);
  }
}

void AppendConiferBranches(std::vector<graphics::Vertex> &verts,
                           std::vector<uint32_t> &indices, float height,
                           float maxRadius, bool narrow) {
  constexpr int kLayers = 32;
  for (int layer = 0; layer < kLayers; ++layer) {
    const float u = (static_cast<float>(layer) + 0.5f) / kLayers;
    const float y = 1.0f + u * (height - 1.0f);
    const float taper = std::pow(1.0f - u, narrow ? 0.55f : 0.80f);
    const float layerRadius = maxRadius * taper *
        (0.88f + 0.12f * std::sin(static_cast<float>(layer) * 2.17f));
    constexpr int kBranches = 9;
    for (int branch = 0; branch < kBranches; ++branch) {
      const float seed = static_cast<float>(layer * kBranches + branch);
      const float branchY = y + 0.10f * std::sin(seed * 3.17f);
      const float angle = static_cast<float>(branch) * 2.0f * kPi / kBranches +
                          static_cast<float>(layer) * 1.17f;
      const XMVECTOR direction = XMVectorSet(std::cos(angle), 0.0f,
                                             std::sin(angle), 0.0f);
      const XMVECTOR side = XMVectorSet(-std::sin(angle), 0.0f,
                                         std::cos(angle), 0.0f);
      const float reach = layerRadius * (0.75f + 0.25f * (0.5f + 0.5f * std::sin(seed * 2.13f)));
      XMFLOAT3 branchEnd{};
      XMStoreFloat3(&branchEnd, XMVectorAdd(
          XMVectorSet(0.0f, branchY, 0.0f, 0.0f),
          XMVectorAdd(XMVectorScale(direction, reach), XMVectorSet(0.0f, -0.08f * reach, 0.0f, 0.0f))));
      AppendTaperedSegment(verts, indices, {0.0f, branchY, 0.0f}, branchEnd,
                           0.026f * (1.0f - u) + 0.008f, 0.004f, 4,
                           {0.25f, 0.21f, 0.13f}, {0.28f, 0.25f, 0.15f}, false, false);
      for (int tuft = 0; tuft < 9; ++tuft) {
        const float t = 0.20f + 0.08f * static_cast<float>(tuft);
        const float spread = (0.10f + 0.30f * (1.0f - t)) *
                             (0.7f + 0.3f * taper);
        const XMVECTOR center = XMVectorAdd(XMVectorSet(0.0f, branchY, 0.0f, 0.0f),
            XMVectorAdd(XMVectorScale(direction, reach * t),
                        XMVectorSet(0.0f, -0.08f * reach * t, 0.0f, 0.0f)));
        for (int wing = -1; wing <= 1; wing += 2) {
          const XMVECTOR tip = XMVectorAdd(center,
              XMVectorAdd(XMVectorScale(direction, 0.15f + 0.12f * taper),
                          XMVectorAdd(XMVectorScale(side, spread * static_cast<float>(wing)),
                                      XMVectorSet(0.0f, 0.11f + 0.23f * std::sin(seed + tuft * 1.7f), 0.0f, 0.0f))));
          const XMVECTOR back = XMVectorSubtract(center, XMVectorScale(direction, 0.11f));
          XMFLOAT3 v0{}, v1{}, v2{}, v3{};
          XMStoreFloat3(&v0, back);
          XMStoreFloat3(&v1, XMVectorAdd(center, XMVectorScale(side, 0.08f)));
          XMStoreFloat3(&v2, tip);
          XMStoreFloat3(&v3, XMVectorSubtract(center, XMVectorScale(side, 0.08f)));
          const float shade = 0.80f + 0.20f * (0.5f + 0.5f * std::sin(seed * 1.91f + tuft));
          const XMFLOAT3 color{0.11f * shade, 0.29f * shade, 0.14f * shade};
          const uint32_t i0 = AppendVertex(verts, v0, {0.0f, 0.0f}, color);
          const uint32_t i1 = AppendVertex(verts, v1, {0.0f, 1.0f}, color);
          const uint32_t i2 = AppendVertex(verts, v2, {1.0f, 1.0f}, color);
          const uint32_t i3 = AppendVertex(verts, v3, {1.0f, 0.0f}, color);
          EmitTriangle(verts, indices, i0, i1, i2);
          EmitTriangle(verts, indices, i0, i2, i3);
        }
      }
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
      {-0.38f, 0.34f, {0.28f, 0.19f, 0.12f}, 0.0f},
      {0.08f, 0.24f, {0.33f, 0.22f, 0.14f}, 0.0f},
      {0.85f, 0.17f, {0.37f, 0.25f, 0.16f}, 0.0f},
      {1.75f, 0.12f, {0.40f, 0.27f, 0.18f}, 0.0f},
      {2.65f, 0.07f, {0.42f, 0.29f, 0.19f}, 0.0f},
  };
  AppendLatheSection(verts, indices, trunk, 10, 1.0f, 0.0f, false, 0.0f,
                     {0.28f, 0.19f, 0.12f}, true, 0.05f, {0.42f, 0.29f, 0.19f});

  AppendTaperedSegment(verts, indices, {0.0f, 2.50f, 0.0f},
                       {0.0f, 6.25f, 0.0f}, 0.075f, 0.012f, 7,
                       {0.34f, 0.25f, 0.16f}, {0.30f, 0.24f, 0.16f}, false, true);
  AppendConiferBranches(verts, indices, 6.45f, 2.25f, false);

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
      {-0.38f, 0.22f, {0.29f, 0.19f, 0.12f}, 0.0f},
      {0.48f, 0.15f, {0.35f, 0.24f, 0.16f}, 0.0f},
      {1.35f, 0.10f, {0.39f, 0.27f, 0.18f}, 0.0f},
  };
  AppendLatheSection(verts, indices, trunk, 10, 1.0f, 0.0f, false, 0.0f,
                     {0.29f, 0.19f, 0.12f}, true, 0.04f, {0.39f, 0.27f, 0.18f});

  AppendTaperedSegment(verts, indices, {0.0f, 1.25f, 0.0f},
                       {0.0f, 7.25f, 0.0f}, 0.10f, 0.012f, 7,
                       {0.35f, 0.24f, 0.16f}, {0.31f, 0.24f, 0.16f}, false, true);
  AppendConiferBranches(verts, indices, 7.45f, 1.05f, true);

  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

resources::MeshHandle GetOrCreateOakMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitleCourseOakTree";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;

  const std::vector<RingSpec> trunk = {
      {-0.38f, 0.38f, {0.27f, 0.18f, 0.11f}, 0.0f},
      {0.25f, 0.26f, {0.32f, 0.22f, 0.14f}, 0.0f},
      {1.45f, 0.21f, {0.36f, 0.25f, 0.16f}, 0.0f},
      {2.65f, 0.17f, {0.38f, 0.27f, 0.18f}, 0.0f},
  };
  AppendLatheSection(verts, indices, trunk, 10, 1.0f, 0.0f, false, 0.0f,
                     {0.27f, 0.18f, 0.11f}, true, 0.06f, {0.38f, 0.27f, 0.18f});

  AppendTaperedSegment(verts, indices, {0.0f, 1.85f, 0.0f},
                       {-1.15f, 2.95f, 0.42f}, 0.14f, 0.07f, 8,
                       {0.34f, 0.24f, 0.15f}, {0.38f, 0.27f, 0.18f}, false, true);
  AppendTaperedSegment(verts, indices, {0.0f, 2.05f, 0.0f},
                       {1.12f, 3.08f, -0.36f}, 0.13f, 0.06f, 8,
                       {0.35f, 0.24f, 0.16f}, {0.38f, 0.27f, 0.18f}, false, true);

  // 幹から細枝を分岐させ、それぞれに個別の葉を配置する。
  // 面の向き・大きさ・色を変え、樹冠の向こう側にも光が通る形にする。
  constexpr int kBranches = 28;
  for (int branch = 0; branch < kBranches; ++branch) {
    const float b = static_cast<float>(branch);
    const float angle = b * 2.399963f;
    const float height = 1.9f + 2.35f * (b / (kBranches - 1));
    const float reach = 1.35f + 0.85f * std::sin((b + 2.0f) * 1.73f) * 0.5f + 0.42f;
    const XMFLOAT3 branchStart{0.0f, height, 0.0f};
    const XMFLOAT3 branchEnd{std::cos(angle) * reach,
                             height + 0.85f + 0.25f * std::sin(b * 2.1f),
                             std::sin(angle) * reach};
    AppendTaperedSegment(verts, indices, branchStart, branchEnd,
                         0.085f, 0.028f, 6, {0.30f, 0.22f, 0.13f},
                         {0.37f, 0.29f, 0.17f}, false, false);
    for (int twig = 0; twig < 4; ++twig) {
      const float u = 0.32f + 0.19f * static_cast<float>(twig);
      const float twigAngle = angle + (twig == 1 ? -0.72f : 0.65f);
      const XMFLOAT3 twigStart{branchEnd.x * u,
                               height + (branchEnd.y - height) * u,
                               branchEnd.z * u};
      const XMFLOAT3 twigEnd{twigStart.x + std::cos(twigAngle) * 0.78f,
                             twigStart.y + 0.48f + 0.08f * twig,
                             twigStart.z + std::sin(twigAngle) * 0.78f};
      AppendTaperedSegment(verts, indices, twigStart, twigEnd,
                           0.022f, 0.007f, 4, {0.30f, 0.24f, 0.15f},
                           {0.36f, 0.31f, 0.19f}, false, false);
      for (int leaf = 0; leaf < 18; ++leaf) {
        const float seed = b * 41.0f + static_cast<float>(twig * 18 + leaf);
        const float along = (static_cast<float>(leaf) + 0.5f) / 18.0f;
        const float sideSign = (leaf % 2 == 0) ? 1.0f : -1.0f;
        const float leafAngle = twigAngle + sideSign * (0.75f + 0.25f * std::sin(seed));
        const float len = 0.38f + 0.18f * (0.5f + 0.5f * std::sin(seed * 2.7f));
        const float width = len * (0.34f + 0.08f * (0.5f + 0.5f * std::sin(seed * 1.3f)));
        const XMFLOAT3 base{twigStart.x + (twigEnd.x - twigStart.x) * along,
                            twigStart.y + (twigEnd.y - twigStart.y) * along,
                            twigStart.z + (twigEnd.z - twigStart.z) * along};
        const XMVECTOR root = XMLoadFloat3(&base);
        const XMVECTOR axis = XMVector3Normalize(XMVectorSet(
            std::cos(leafAngle), 0.18f + 0.32f * std::sin(seed * 1.9f),
            std::sin(leafAngle), 0.0f));
        const XMVECTOR side = XMVector3Normalize(XMVector3Cross(
            axis, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)));
        const XMVECTOR mid = XMVectorAdd(root, XMVectorScale(axis, len * 0.52f));
        XMFLOAT3 tip{}, left{}, right{}, ridge{};
        XMStoreFloat3(&tip, XMVectorAdd(root, XMVectorScale(axis, len)));
        XMStoreFloat3(&left, XMVectorAdd(mid, XMVectorScale(side, width)));
        XMStoreFloat3(&right, XMVectorSubtract(mid, XMVectorScale(side, width)));
        XMStoreFloat3(&ridge, XMVectorAdd(mid, XMVectorSet(0.0f, 0.035f, 0.0f, 0.0f)));
        const float variation = 0.82f + 0.18f * (0.5f + 0.5f * std::sin(seed * 3.17f));
        const XMFLOAT3 color{0.19f * variation, 0.44f * variation, 0.13f * variation};
        const uint32_t v0 = AppendVertex(verts, base, {0.5f, 0.0f}, color);
        const uint32_t v1 = AppendVertex(verts, left, {0.0f, 0.5f}, color);
        const uint32_t v2 = AppendVertex(verts, tip, {0.5f, 1.0f}, color);
        const uint32_t v3 = AppendVertex(verts, right, {1.0f, 0.5f}, color);
        const uint32_t vc = AppendVertex(verts, ridge, {0.5f, 0.5f}, color);
        EmitTriangle(verts, indices, v0, v1, vc);
        EmitTriangle(verts, indices, v1, v2, vc);
        EmitTriangle(verts, indices, v2, v3, vc);
        EmitTriangle(verts, indices, v3, v0, vc);
      }
    }
  }

  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

resources::MeshHandle GetOrCreateReedClusterMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitlePondReedCluster";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;

  const std::array<float, 7> heights = {
      {0.58f, 0.86f, 0.72f, 1.04f, 0.65f, 0.94f, 0.78f}};
  const std::array<float, 7> leans = {
      {0.18f, 0.12f, 0.22f, 0.08f, 0.20f, 0.14f, 0.16f}};
  const XMFLOAT3 colRoot{0.14f, 0.31f, 0.11f};
  const XMFLOAT3 colMid{0.25f, 0.46f, 0.16f};
  const XMFLOAT3 colTip{0.32f, 0.54f, 0.19f};
  const XMFLOAT3 colCattail{0.36f, 0.20f, 0.10f};

  for (int i = 0; i < 7; ++i) {
    const float ang = static_cast<float>(i) * (2.0f * kPi / 7.0f) + 0.25f;
    const float bx = std::cos(ang) * (0.04f + 0.03f * static_cast<float>(i % 3));
    const float bz = std::sin(ang) * (0.04f + 0.03f * static_cast<float>(i % 3));
    const float h = heights[i];
    const float lean = leans[i];
    const XMFLOAT3 base{bx, 0.0f, bz};
    const XMFLOAT3 mid{bx + std::cos(ang) * lean * 0.42f, h * 0.52f,
                       bz + std::sin(ang) * lean * 0.42f};
    const XMFLOAT3 tip{bx + std::cos(ang) * lean, h,
                       bz + std::sin(ang) * lean};
    AppendTaperedSegment(verts, indices, base, mid, 0.017f, 0.012f, 4, colRoot,
                         colMid, false, false);
    AppendTaperedSegment(verts, indices, mid, tip, 0.012f, 0.004f, 4, colMid,
                         colTip, false, true);

    if (i == 1 || i == 3) {
      const auto lerpPt = [](const XMFLOAT3 &a, const XMFLOAT3 &b, float t) {
        return XMFLOAT3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                        a.z + (b.z - a.z) * t};
      };
      const XMFLOAT3 podA = lerpPt(mid, tip, 0.36f);
      const XMFLOAT3 podB = lerpPt(mid, tip, 0.74f);
      AppendTaperedSegment(verts, indices, podA, podB, 0.024f, 0.024f, 6,
                           colCattail, colCattail, true, true);
    }
  }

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

resources::MeshHandle GetOrCreateAzaleaMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitleCourseAzalea";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;

  struct ShrubBlob {
    XMFLOAT3 center;
    float rx;
    float ry;
    float rz;
    float seed;
  };
  const std::array<ShrubBlob, 3> leafBlobs = {{
      {{0.00f, 0.36f, 0.00f}, 0.78f, 0.42f, 0.72f, 1.2f},
      {{-0.42f, 0.28f, 0.18f}, 0.56f, 0.34f, 0.52f, 3.1f},
      {{0.44f, 0.30f, -0.16f}, 0.58f, 0.36f, 0.54f, 5.4f},
  }};
  const XMFLOAT3 leafBot{0.06f, 0.19f, 0.08f};
  const XMFLOAT3 leafMid{0.11f, 0.29f, 0.11f};
  const XMFLOAT3 leafTop{0.17f, 0.38f, 0.14f};
  for (const auto &b : leafBlobs) {
    AppendOrganicBlob(verts, indices, b.center, b.rx, b.ry, b.rz, 8, 12,
                      b.seed, leafBot, leafMid, leafTop);
  }

  const std::array<ShrubBlob, 4> flowerBlobs = {{
      {{-0.27f, 0.62f, 0.20f}, 0.22f, 0.15f, 0.20f, 2.3f},
      {{0.29f, 0.65f, -0.13f}, 0.24f, 0.16f, 0.22f, 4.7f},
      {{0.02f, 0.77f, -0.16f}, 0.20f, 0.14f, 0.19f, 6.8f},
      {{-0.06f, 0.55f, 0.39f}, 0.19f, 0.13f, 0.18f, 8.9f},
  }};
  const XMFLOAT3 flBot{0.34f, 0.39f, 0.25f};
  const XMFLOAT3 flMid{0.59f, 0.61f, 0.44f};
  const XMFLOAT3 flTop{0.78f, 0.79f, 0.63f};
  for (const auto &b : flowerBlobs) {
    AppendOrganicBlob(verts, indices, b.center, b.rx, b.ry, b.rz, 8, 12,
                      b.seed, flBot, flMid, flTop);
  }

  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

resources::MeshHandle GetOrCreateMeadowFlowerMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitleMeadowFlower";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;

  AppendTaperedSegment(verts, indices, {0.0f, -0.08f, 0.0f},
                       {0.0f, 0.12f, 0.0f}, 0.008f, 0.006f, 4,
                       {0.10f, 0.28f, 0.08f}, {0.20f, 0.46f, 0.14f}, false,
                       true);
  AppendOrganicBlob(verts, indices, {0.0f, 0.125f, 0.0f}, 0.028f, 0.014f,
                    0.028f, 4, 8, 1.3f, {0.90f, 0.68f, 0.12f},
                    {0.96f, 0.80f, 0.22f}, {0.99f, 0.88f, 0.32f});
  for (int p = 0; p < 5; ++p) {
    const float ang = static_cast<float>(p) * (2.0f * kPi / 5.0f);
    const XMFLOAT3 petalCenter{std::cos(ang) * 0.052f, 0.132f,
                               std::sin(ang) * 0.052f};
    AppendOrganicBlob(verts, indices, petalCenter, 0.036f, 0.011f, 0.036f, 4,
                      8, 2.5f + static_cast<float>(p) * 1.1f,
                      {0.92f, 0.92f, 0.88f}, {0.97f, 0.97f, 0.94f},
                      {1.00f, 1.00f, 0.98f});
  }

  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

resources::MeshHandle GetOrCreateRiverRockMesh(core::GameContext &ctx, int variant) {
  constexpr const char *kNames[] = {"TitleCourseRiverRock0", "TitleCourseRiverRock1",
                                     "TitleCourseRiverRock2"};
  const char *kName = kNames[variant];
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;
  const float seed = static_cast<float>(variant);
  AppendOrganicBlob(verts, indices, {0.0f, 0.04f, 0.0f}, 0.52f, 0.34f, 0.44f,
                    10, 18, 3.7f + seed * 2.9f, {0.28f, 0.26f, 0.24f}, {0.50f, 0.48f, 0.44f},
                    {0.46f, 0.50f, 0.40f});
  AppendOrganicBlob(verts, indices, {0.24f, -0.02f, 0.16f}, 0.34f, 0.24f,
                    0.30f, 8, 14, 7.1f + seed * 3.2f, {0.28f, 0.26f, 0.24f},
                    {0.50f, 0.48f, 0.44f}, {0.46f, 0.50f, 0.40f});
  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

} // namespace

resources::MeshHandle GetOrCreateHeroTeeMesh(core::GameContext &ctx) {
  constexpr const char *kName = "TitleHeroGolfTee";
  if (const auto cached = ctx.resource.FindMesh(kName); cached.IsValid()) {
    return cached;
  }

  std::vector<graphics::Vertex> verts;
  std::vector<uint32_t> indices;
  const std::vector<RingSpec> profile = {
      {-0.960f, 0.006f, {0.76f, 0.67f, 0.52f}, 0.0f},
      {-0.820f, 0.028f, {0.82f, 0.74f, 0.60f}, 0.0f},
      {-0.450f, 0.046f, {0.88f, 0.82f, 0.70f}, 0.0f},
      {-0.050f, 0.058f, {0.93f, 0.89f, 0.80f}, 0.0f},
      {0.160f, 0.064f, {0.95f, 0.92f, 0.84f}, 0.0f},
      {0.175f, 0.068f, {0.90f, 0.74f, 0.30f}, 0.0f},
      {0.245f, 0.071f, {0.94f, 0.79f, 0.36f}, 0.0f},
      {0.258f, 0.071f, {0.95f, 0.92f, 0.85f}, 0.0f},
      {0.266f, 0.071f, {0.95f, 0.92f, 0.85f}, 0.0f},
      {0.275f, 0.072f, {0.95f, 0.81f, 0.38f}, 0.0f},
      {0.292f, 0.073f, {0.95f, 0.81f, 0.38f}, 0.0f},
      {0.305f, 0.075f, {0.95f, 0.92f, 0.85f}, 0.0f},
      {0.360f, 0.088f, {0.96f, 0.93f, 0.87f}, 0.0f},
      {0.440f, 0.155f, {0.97f, 0.95f, 0.90f}, 0.0f},
      {0.505f, 0.255f, {0.98f, 0.96f, 0.92f}, 0.0f},
      {0.525f, 0.285f, {0.96f, 0.94f, 0.89f}, 0.0f},
      {0.510f, 0.235f, {0.84f, 0.80f, 0.72f}, 0.0f},
      {0.470f, 0.080f, {0.78f, 0.74f, 0.66f}, 0.0f},
  };
  AppendLatheSection(verts, indices, profile, 24, 1.0f, 0.0f, true, -0.02f,
                     {0.76f, 0.67f, 0.52f}, true, -0.01f,
                     {0.76f, 0.72f, 0.64f});
  FinalizeNormals(verts);
  return ctx.resource.CreateDynamicMesh(kName, verts, indices);
}

void PopulateTitleCourseScenery(
    core::GameContext &ctx, ecs::EntityOwner &owner,
    const TitleTerrainLayout &layout,
    std::vector<ecs::Entity> *outFoliageEntities,
    ecs::Entity *outDistantForest) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  const auto pineMesh = GetOrCreatePineMesh(ctx);
  const auto cypressMesh = GetOrCreateCypressMesh(ctx);
  const auto oakMesh = GetOrCreateOakMesh(ctx);
  const auto reedMesh = GetOrCreateReedClusterMesh(ctx);
  const auto azaleaMesh = GetOrCreateAzaleaMesh(ctx);
  const auto flowerMesh = GetOrCreateMeadowFlowerMesh(ctx);
  const std::array<resources::MeshHandle, 3> riverRockMeshes = {
      GetOrCreateRiverRockMesh(ctx, 0), GetOrCreateRiverRockMesh(ctx, 1),
      GetOrCreateRiverRockMesh(ctx, 2)};
  const auto cylinderMesh = ctx.resource.LoadMesh("builtin/cylinder");
  const auto sphereMesh = ctx.resource.LoadMesh("builtin/sphere");

  struct TreeSpot {
    float x;
    float z;
  };
  constexpr std::array<TreeSpot, 54> kSpots = {{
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
      {-19.5f, 64.0f},  {-25.0f, 58.0f},  {-31.5f, 65.0f},  {-38.0f, 59.0f},
      {-44.5f, 66.0f},  {-51.0f, 58.0f},  {-22.0f, 70.0f},
      {21.0f, 63.0f},   {26.5f, 57.0f},   {32.5f, 65.0f},   {39.0f, 58.0f},
      {46.0f, 66.0f},   {52.0f, 57.0f},   {24.0f, 70.0f},
  }};

  for (size_t i = 0; i < kSpots.size(); ++i) {
    auto spot = kSpots[i];
    if (!IsPlacementClear(spot.x, spot.z, layout)) {
      continue;
    }

    const float idxF = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(idxF * 12.9898f) * 43758.5453f, 1.0f);
    const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
    const float h2 = std::fmod(std::sin(idxF * 78.233f) * 29731.137f, 1.0f);
    const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;
    spot.x += (u1 - 0.5f) * 3.2f;
    spot.z += (u2 - 0.5f) * 3.2f;
    if (!IsPlacementClear(spot.x, spot.z, layout)) continue;

    const float distScale = (spot.z >= 52.0f) ? 1.25f : 1.0f;
    const float scale = (0.85f + 0.60f * u1) * distScale;
    const float yaw = u2 * 2.0f * kPi;
    const float groundY =
        SampleGroundHeight(ctx, spot.x, spot.z, layout.terrainOffsetY);
    const size_t species = i % 3;

    const auto e = owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(e);
    tr.position = {spot.x, groundY, spot.z};
    tr.scale = {scale * (0.86f + 0.22f * u2), scale * (0.92f + 0.20f * u1),
                scale * (0.91f + 0.18f * (1.0f - u2))};
    XMStoreFloat4(&tr.rotation, XMQuaternionRotationRollPitchYaw(
        (u1 - 0.5f) * 0.045f, yaw, (u2 - 0.5f) * 0.045f));

    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = (species == 0) ? oakMesh : ((species == 1) ? cypressMesh : pineMesh);
    mr.shader = sceneryShader;
    mr.color = {0.90f + 0.18f * u1, 0.94f + 0.12f * u2, 0.88f + 0.16f * u1,
                1.0f};
    mr.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
    mr.castShadow = (spot.z < 52.0f);
    mr.twoSided = true;
    mr.isTransparent = false;
    mr.boundsScale = 2.5f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
    if (outFoliageEntities) {
      outFoliageEntities->push_back(e);
    }
  }

  // 主木の周辺に若木を混ぜ、樹列の間に不均一な奥行きを作る。
  for (size_t i = 0; i < kSpots.size(); i += 2) {
    const float seed = static_cast<float>(i) + 31.0f;
    const float angle = seed * 2.399963f;
    const float radius = 3.0f + 1.6f * (0.5f + 0.5f * std::sin(seed * 2.1f));
    const float x = kSpots[i].x + std::cos(angle) * radius;
    const float z = kSpots[i].z + std::sin(angle) * radius;
    if (std::abs(x) > 70.0f || std::abs(z) > 70.0f ||
        !IsPlacementClear(x, z, layout)) continue;
    const float variation = 0.5f + 0.5f * std::sin(seed * 3.71f);
    const float scale = 0.45f + 0.30f * variation;
    const auto entity = owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(entity);
    tr.position = {x, SampleGroundHeight(ctx, x, z, layout.terrainOffsetY), z};
    tr.scale = {scale * 0.92f, scale * (1.0f + 0.12f * variation), scale};
    XMStoreFloat4(&tr.rotation, XMQuaternionRotationRollPitchYaw(
        0.015f * std::sin(seed), angle, 0.02f * std::cos(seed)));
    auto &mr = ctx.world.Add<components::MeshRenderer>(entity);
    mr.mesh = (i % 4 == 0) ? oakMesh : pineMesh;
    mr.shader = sceneryShader;
    mr.color = {0.83f + 0.10f * variation, 0.90f + 0.08f * variation,
                0.82f + 0.10f * variation, 1.0f};
    mr.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
    mr.twoSided = true;
    mr.castShadow = z < 35.0f;
    mr.boundsScale = 2.5f;
    mr.keepsVisibleAtDistance = true;
    if (outFoliageEntities) outFoliageEntities->push_back(entity);
  }

  // 遠景は低ポリゴンの樹冠を一つのメッシュにまとめ、山肌の高さへ配置する。
  {
    std::vector<graphics::Vertex> distantVertices;
    std::vector<uint32_t> distantIndices;
    const float halfWidth = layout.worldWidth * 0.5f;
    const float halfDepth = layout.worldDepth * 0.5f;
    const auto hash = [](float x) {
      const float value = std::sin(x * 91.173f + 13.71f) * 43758.545f;
      return value - std::floor(value);
    };
    for (int group = 0; group < 30; ++group) {
      const float groupSeed = static_cast<float>(group);
      const float groupAngle = groupSeed * 2.399963f;
      const float groupDistance = 110.0f + 70.0f * hash(groupSeed + 0.1f);
      const float centerX = std::cos(groupAngle) * groupDistance;
      const float centerZ = std::sin(groupAngle) * groupDistance;
      for (int tree = 0; tree < 14; ++tree) {
        const float seed = groupSeed * 19.0f + static_cast<float>(tree);
        const float angle = seed * 2.399963f;
        const float spread = 3.0f + 15.0f * hash(seed + 2.0f);
        const float x = centerX + std::cos(angle) * spread;
        const float z = centerZ + std::sin(angle) * spread;
        const float factor = std::max(std::abs(x) / halfWidth, std::abs(z) / halfDepth);
        if (factor < 1.03f || factor > 3.75f) continue;
        const float boundaryX = x / factor;
        const float boundaryZ = z / factor;
        const float extension = (factor - 1.0f) * halfWidth;
        constexpr float kRings[] = {0.0f, 15.0f, 40.0f, 80.0f, 140.0f, 220.0f};
        size_t ring = 0;
        while (ring + 1 < std::size(kRings) - 1 && extension > kRings[ring + 1])
          ++ring;
        const auto ringHeight = [&](float distance) {
          const float ringScale = 1.0f + distance / halfWidth;
          const float rx = boundaryX * ringScale;
          const float rz = boundaryZ * ringScale;
          const float u = std::clamp(distance / 140.0f, 0.0f, 1.0f);
          const float landscape = u * u * (3.0f - 2.0f * u);
          return (5.0f + 2.8f * std::sin(rx * 0.027f + rz * 0.018f) +
                  1.8f * std::cos(rz * 0.036f - rx * 0.011f)) * landscape;
        };
        const float mix = std::clamp((extension - kRings[ring]) /
            (kRings[ring + 1] - kRings[ring]), 0.0f, 1.0f);
        const float ground = SampleGroundHeight(ctx, boundaryX, boundaryZ,
            layout.terrainOffsetY) + ringHeight(kRings[ring]) * (1.0f - mix) +
            ringHeight(kRings[ring + 1]) * mix - 0.35f;
        const float height = 5.5f + 5.5f * hash(seed + 4.0f);
        const float radius = height * (0.17f + 0.07f * hash(seed + 8.0f));
        const float tint = 0.72f + 0.25f * hash(seed + 15.0f);
        AppendTaperedSegment(distantVertices, distantIndices,
            {x, ground - 0.25f, z}, {x, ground + height * 0.82f, z},
            0.12f, 0.025f, 4, {0.25f, 0.22f, 0.16f},
            {0.29f, 0.26f, 0.18f}, false, false);
        for (int tier = 0; tier < 9; ++tier) {
          const float u = (static_cast<float>(tier) + 0.5f) / 9.0f;
          const float y = ground + height * (0.25f + 0.68f * u);
          const float r = radius * std::pow(1.0f - u, 0.75f);
          const XMFLOAT3 color{0.12f * tint, 0.27f * tint, 0.15f * tint};
          for (int plane = 0; plane < 3; ++plane) {
            const float a = static_cast<float>(plane) * kPi / 3.0f + seed * 0.17f;
            const XMFLOAT3 left{x - std::cos(a) * r, y, z - std::sin(a) * r};
            const XMFLOAT3 right{x + std::cos(a) * r, y, z + std::sin(a) * r};
            const XMFLOAT3 tip{x, y + height * 0.14f, z};
            const uint32_t i0 = AppendVertex(distantVertices, left, {0.0f, 0.0f}, color);
            const uint32_t i1 = AppendVertex(distantVertices, right, {1.0f, 0.0f}, color);
            const uint32_t i2 = AppendVertex(distantVertices, tip, {0.5f, 1.0f}, color);
            EmitTriangle(distantVertices, distantIndices, i0, i2, i1);
          }
        }
      }
    }
    if (!distantVertices.empty()) {
      FinalizeNormals(distantVertices);
      const auto entity = owner.Create(ctx.world);
      ctx.world.Add<components::Transform>(entity);
      auto &mr = ctx.world.Add<components::MeshRenderer>(entity);
      mr.mesh = ctx.resource.CreateDynamicMesh("TitleDistantForest",
                                               distantVertices, distantIndices);
      mr.shader = sceneryShader;
      mr.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
      mr.twoSided = true;
      mr.castShadow = false;
      mr.keepsVisibleAtDistance = true;
      mr.boundsScale = 1.5f;
      if (outDistantForest) *outDistantForest = entity;
    }
  }

  // メニュー背景用の木。IsPlacementClear を通さず、専用の簡単な除外だけ行う。
  // species: 0=oak, 1=cypress, 2=pine
  struct BackdropSpot {
    float x;
    float z;
    int species;
    float scale;
  };
  constexpr std::array<BackdropSpot, 11> kMenuBackdropSpots = {{
      // 右側: 手前から奥へ層になるように
      {17.5f, 20.0f, 1, 1.5f},  // 右端で画面を縁取る
      {14.0f, 23.5f, 0, 1.25f},  // 球に重ならないよう右へ寄せる
      {18.0f, 26.0f, 0, 1.3f},
      {13.0f, 30.0f, 2, 1.4f},
      {8.0f, 36.0f, 1, 1.3f},
      {20.0f, 33.0f, 1, 1.5f},
      {15.0f, 40.0f, 0, 1.5f},
      {11.0f, 47.0f, 2, 1.6f},
      // 左側: グリーンと旗の後ろ
      {-12.0f, 33.0f, 0, 1.3f},
      {-16.0f, 39.0f, 1, 1.5f},
      {-8.0f, 45.0f, 2, 1.5f},
  }};
  const auto isBackdropClear = [](float x, float z) {
    if (z < 12.0f) {
      return false;
    }
    const auto nearPoint = [&](float cx, float cz, float r) {
      const float dx = x - cx;
      const float dz = z - cz;
      return dx * dx + dz * dz < r * r;
    };
    // バンカー / グリーン / 旗
    return !(nearPoint(6.2f, 18.2f, 6.0f) || nearPoint(-5.8f, 21.6f, 8.0f) ||
             nearPoint(-7.2f, 21.0f, 8.0f));
  };
  for (size_t i = 0; i < kMenuBackdropSpots.size(); ++i) {
    const auto &spot = kMenuBackdropSpots[i];
    if (!isBackdropClear(spot.x, spot.z)) {
      continue;
    }
    const float idxF = static_cast<float>(i) + 101.0f;
    const float h1 = std::fmod(std::sin(idxF * 12.9898f) * 43758.5453f, 1.0f);
    const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
    const float h2 = std::fmod(std::sin(idxF * 78.233f) * 29731.137f, 1.0f);
    const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;
    const float scale = spot.scale * (0.92f + 0.16f * u1);
    const float groundY =
        SampleGroundHeight(ctx, spot.x, spot.z, layout.terrainOffsetY);

    const auto e = owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(e);
    tr.position = {spot.x, groundY, spot.z};
    tr.scale = {scale, scale, scale};
    XMStoreFloat4(&tr.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, u2 * 2.0f * kPi, 0.0f));

    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = (spot.species == 0)   ? oakMesh
              : (spot.species == 1) ? cypressMesh
                                    : pineMesh;
    mr.shader = sceneryShader;
    mr.color = {0.90f + 0.18f * u1, 0.94f + 0.12f * u2, 0.88f + 0.16f * u1,
                1.0f};
    mr.customFlags = {1.0f, 0.0f, 0.0f, 0.0f};
    mr.castShadow = true;
    mr.twoSided = true;
    mr.isTransparent = false;
    mr.boundsScale = 2.5f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
    if (outFoliageEntities) {
      outFoliageEntities->push_back(e);
    }
  }

  constexpr std::array<XMFLOAT2, 4> kFlagPositions = {
      {{-5.2f, -48.5f}, {-5.6f, -25.0f}, {8.5f, -15.5f}, {-7.2f, 21.0f}}};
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

  constexpr std::array<XMFLOAT2, 12> kAzaleaCoords = {{
      {-12.4f, 16.0f}, {-15.8f, 19.5f}, {-11.5f, 22.8f}, {-18.2f, 25.2f},
      {12.2f, 15.2f},  {15.4f, 18.8f},  {11.8f, 22.2f},  {17.6f, 24.8f},
      {-14.8f, -51.5f}, {13.8f, -49.5f}, {-13.6f, -41.5f}, {13.8f, -41.0f},
  }};
  for (size_t i = 0; i < kAzaleaCoords.size(); ++i) {
    const auto &ap = kAzaleaCoords[i];
    const float idxF = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(idxF * 31.71f) * 17329.4f, 1.0f);
    const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
    const float h2 = std::fmod(std::sin(idxF * 59.17f) * 24183.7f, 1.0f);
    const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;
    const float groundY =
        SampleGroundHeight(ctx, ap.x, ap.y, layout.terrainOffsetY);
    const float scale = (i >= 8) ? (0.62f + 0.16f * u1) : (0.95f + 0.40f * u1);
    const float yaw = u2 * 2.0f * kPi;

    const auto shrub = owner.Create(ctx.world);
    auto &tr = ctx.world.Add<components::Transform>(shrub);
    tr.position = {ap.x, groundY - 0.04f, ap.y};
    tr.scale = {scale, scale, scale};
    XMStoreFloat4(&tr.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, yaw, 0.0f));
    auto &mr = ctx.world.Add<components::MeshRenderer>(shrub);
    mr.mesh = azaleaMesh;
    mr.shader = sceneryShader;
    mr.color = {0.94f + 0.10f * u1, 0.86f + 0.16f * u2, 0.88f + 0.12f * u2,
                1.0f};
    mr.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    mr.castShadow = true;
    mr.isTransparent = false;
    mr.boundsScale = 2.0f;
    mr.keepsVisibleAtDistance = true;
    mr.isVisible = true;
    if (outFoliageEntities) {
      outFoliageEntities->push_back(shrub);
    }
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
    const float flScale = 0.95f + 0.40f * u;
    flTr.position = {fx, groundY - 0.01f, fz};
    flTr.scale = {flScale, flScale, flScale};
    XMStoreFloat4(&flTr.rotation,
                  XMQuaternionRotationRollPitchYaw(
                      (u - 0.5f) * 0.25f,
                      static_cast<float>(idx) * 2.399f,
                      (u - 0.5f) * 0.20f));
    auto &flMr = ctx.world.Add<components::MeshRenderer>(fl);
    flMr.mesh = flowerMesh;
    flMr.shader = sceneryShader;
    constexpr XMFLOAT4 kFlowerPalette[3] = {
        {0.94f, 0.94f, 0.86f, 1.0f},
        {0.96f, 0.84f, 0.28f, 1.0f},
        {0.76f, 0.84f, 0.98f, 1.0f},
    };
    flMr.color = kFlowerPalette[idx % 3];
    flMr.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    flMr.castShadow = false;
    flMr.isTransparent = false;
    flMr.boundsScale = 2.0f;
    flMr.keepsVisibleAtDistance = true;
    flMr.isVisible = true;
    if (outFoliageEntities) {
      outFoliageEntities->push_back(fl);
    }
  };

  for (int f = 0; f < 48; ++f) {
    const float frac = static_cast<float>(f) / 47.0f;
    const float h = std::fmod(std::sin(static_cast<float>(f) * 19.37f) * 9157.4f, 1.0f);
    const float u = h < 0.0f ? (h + 1.0f) : h;
    const float fz = -62.0f + frac * 21.0f;
    const float pathX = layout.teePositionXZ.x +
                        2.4f * std::sin((fz - layout.teePositionXZ.y) * 0.14f);
    const float sideSign = (f % 2 == 0) ? 1.0f : -1.0f;
    const float lat = 1.6f + u * 3.8f;
    spawnFlower(f, pathX + sideSign * lat, fz);
  }
  for (int f = 0; f < 24; ++f) {
    const float frac = static_cast<float>(f) / 23.0f;
    const float h = std::fmod(std::sin(static_cast<float>(f + 48) * 27.13f) * 7319.8f, 1.0f);
    const float u = h < 0.0f ? (h + 1.0f) : h;
    const float fz = -7.5f + frac * 14.0f;
    const float sideSign = (f % 2 == 0) ? 1.0f : -1.0f;
    const float fx = sideSign * (4.0f + u * 7.5f);
    spawnFlower(48 + f, fx, fz);
  }

  std::vector<float> safePondAngles;
  safePondAngles.reserve(64);
  for (int k = 0; k < 64; ++k) {
    const float a = static_cast<float>(k) / 64.0f * (2.0f * kPi);
    const float pondJitter = 1.0f + 0.11f * std::sin(a * 3.0f + 0.6f) +
                             0.06f * std::cos(a * 5.0f - 1.1f);
    const float wx =
        layout.pondCenterXZ.x + std::cos(a) * layout.pondRadiusX * pondJitter * 1.035f;
    const float wz =
        layout.pondCenterXZ.y + std::sin(a) * layout.pondRadiusZ * pondJitter * 1.035f;
    if (std::abs(wx - layout.pondCenterXZ.x) < 2.4f) {
      continue;
    }
    if (wz < layout.pondCenterXZ.y - 2.6f &&
        std::abs(wx - layout.pondCenterXZ.x) < 4.0f) {
      continue;
    }
    safePondAngles.push_back(a);
  }

  if (!safePondAngles.empty()) {
    for (int f = 0; f < 16; ++f) {
      const size_t angleIdx =
          (static_cast<size_t>(f) * safePondAngles.size()) / 16u;
      const float a = safePondAngles[angleIdx];
      const float h = std::fmod(std::sin(static_cast<float>(f + 72) * 33.91f) * 11293.1f, 1.0f);
      const float u = h < 0.0f ? (h + 1.0f) : h;
      const float pondJitter = 1.0f + 0.11f * std::sin(a * 3.0f + 0.6f) +
                               0.06f * std::cos(a * 5.0f - 1.1f);
      const float normDist = 1.12f + 0.22f * u;
      const float fx = layout.pondCenterXZ.x +
                       std::cos(a) * layout.pondRadiusX * pondJitter * normDist;
      const float fz = layout.pondCenterXZ.y +
                       std::sin(a) * layout.pondRadiusZ * pondJitter * normDist;
      spawnFlower(72 + f, fx, fz);
    }

    for (int r = 0; r < 20; ++r) {
      const float idxF = static_cast<float>(r);
      const float h1 = std::fmod(std::sin(idxF * 37.19f) * 14891.2f, 1.0f);
      const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
      const float h2 = std::fmod(std::sin(idxF * 63.47f) * 23179.6f, 1.0f);
      const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;
      const size_t angleIdx =
          (static_cast<size_t>(r) * safePondAngles.size()) / 20u;
      const float a = safePondAngles[angleIdx];
      const float pondJitter = 1.0f + 0.11f * std::sin(a * 3.0f + 0.6f) +
                               0.06f * std::cos(a * 5.0f - 1.1f);
      const float normDist = 1.01f + 0.05f * u1;
      const float wx = layout.pondCenterXZ.x +
                       std::cos(a) * layout.pondRadiusX * pondJitter * normDist;
      const float wz = layout.pondCenterXZ.y +
                       std::sin(a) * layout.pondRadiusZ * pondJitter * normDist;
      if (std::abs(wx - layout.pondCenterXZ.x) < 2.4f ||
          (wz < layout.pondCenterXZ.y - 2.6f &&
           std::abs(wx - layout.pondCenterXZ.x) < 4.0f)) {
        continue;
      }
      const float groundY =
          SampleGroundHeight(ctx, wx, wz, layout.pondWaterLevelY);
      const float scale = 0.90f + 0.35f * u2;
      const auto e = owner.Create(ctx.world);
      auto &tr = ctx.world.Add<components::Transform>(e);
      tr.position = {wx, groundY - 0.02f, wz};
      tr.scale = {scale, scale, scale};
      XMStoreFloat4(&tr.rotation,
                    XMQuaternionRotationRollPitchYaw(0.0f, u1 * 2.0f * kPi, 0.0f));
      auto &mr = ctx.world.Add<components::MeshRenderer>(e);
      mr.mesh = reedMesh;
      mr.shader = sceneryShader;
      mr.color = {0.92f + 0.12f * u1, 0.96f + 0.10f * u2, 0.88f + 0.10f * u1, 1.0f};
      mr.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
      mr.castShadow = true;
      mr.isTransparent = false;
      mr.boundsScale = 2.0f;
      mr.keepsVisibleAtDistance = true;
      mr.isVisible = true;
      if (outFoliageEntities) {
        outFoliageEntities->push_back(e);
      }
    }

    for (int s = 0; s < 22; ++s) {
      const float idxF = static_cast<float>(s);
      const float h1 = std::fmod(std::sin(idxF * 53.11f) * 19471.7f, 1.0f);
      const float u1 = h1 < 0.0f ? (h1 + 1.0f) : h1;
      const float h2 = std::fmod(std::sin(idxF * 89.29f) * 31907.3f, 1.0f);
      const float u2 = h2 < 0.0f ? (h2 + 1.0f) : h2;
      const size_t angleIdx =
          ((static_cast<size_t>(s) * 2u + 1u) * safePondAngles.size()) / 44u;
      const float a = safePondAngles[std::min(angleIdx, safePondAngles.size() - 1u)];
      const float pondJitter = 1.0f + 0.11f * std::sin(a * 3.0f + 0.6f) +
                               0.06f * std::cos(a * 5.0f - 1.1f);
      const float normDist = 0.94f + 0.18f * u1;
      const float wx = layout.pondCenterXZ.x +
                       std::cos(a) * layout.pondRadiusX * pondJitter * normDist;
      const float wz = layout.pondCenterXZ.y +
                       std::sin(a) * layout.pondRadiusZ * pondJitter * normDist;
      if (std::abs(wx - layout.pondCenterXZ.x) < 2.4f ||
          (wz < layout.pondCenterXZ.y - 2.6f &&
           std::abs(wx - layout.pondCenterXZ.x) < 4.0f)) {
        continue;
      }
      const float groundY =
          SampleGroundHeight(ctx, wx, wz, layout.pondWaterLevelY);
      const auto e = owner.Create(ctx.world);
      auto &tr = ctx.world.Add<components::Transform>(e);
      tr.position = {wx, std::max(groundY - 0.02f, layout.pondWaterLevelY - 0.05f), wz};
      const float rScale = 0.22f + 0.56f * u1 * u1;
      tr.scale = {rScale * (0.72f + 0.36f * u2),
                  rScale * (0.38f + 0.28f * u2),
                  rScale * (0.76f + 0.38f * u1)};
      XMStoreFloat4(&tr.rotation,
                    XMQuaternionRotationRollPitchYaw(0.0f, u1 * 2.0f * kPi, 0.0f));
      auto &mr = ctx.world.Add<components::MeshRenderer>(e);
      mr.mesh = riverRockMeshes[static_cast<size_t>(s) % riverRockMeshes.size()];
      mr.shader = sceneryShader;
      mr.color = {0.70f + 0.22f * u1, 0.70f + 0.14f * u2,
                  0.66f + 0.16f * u1, 1.0f};
      mr.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
      mr.castShadow = false;
      mr.isTransparent = false;
      mr.keepsVisibleAtDistance = true;
      mr.isVisible = true;
    }
  }
}

} // namespace game::scenes::title_cinematic
