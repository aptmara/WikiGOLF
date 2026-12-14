/**
 * @file TitleCinematicWater.cpp
 * @brief 池の水面、睡蓮と水切りの波紋。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../systems/ParticleShapes.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::CreatePond(core::GameContext &ctx) {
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
  auto &pondTransform = ctx.world.Add<components::Transform>(m_pondEntity);
  pondTransform.position = {m_refs.terrainLayout.pondCenterXZ.x,
                            m_refs.terrainLayout.pondWaterLevelY,
                            m_refs.terrainLayout.pondCenterXZ.y};
  pondTransform.scale = {m_refs.terrainLayout.pondRadiusX * 2.30f, 1.0f,
                         m_refs.terrainLayout.pondRadiusZ * 2.30f};
  auto &pondRenderer = ctx.world.Add<components::MeshRenderer>(m_pondEntity);
  pondRenderer.mesh =
      ctx.resource.CreateDynamicMesh("TitlePondWater", pondVerts, pondIndices);
  pondRenderer.shader =
      ctx.resource.LoadShader("TitleWater", L"Assets/shaders/TitleWaterVS.hlsl",
                              L"Assets/shaders/TitleWaterPS.hlsl");
  pondRenderer.color = {0.0f, 1.0f, 1.0f, 1.0f};
  pondRenderer.isTransparent = true;
  pondRenderer.blendMode = components::BlendMode::Alpha;
  pondRenderer.castShadow = false;
  pondRenderer.boundsScale = 2.0f;
  pondRenderer.articleOverlayUv = {0.65f, -27.7f, -1.0f, -1.0f};
  pondRenderer.customFlags = {1.68f, -24.5f, 0.0f, 0.0f};
  pondRenderer.isVisible = true;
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
  const float w1 =
      std::exp(-d1 * d1 * 1.45f) * std::cos(d1 * 5.2f) * std::exp(-age * 0.40f);
  const float age2 = std::max(age - 0.22f, 0.0f);
  const float d2 = r - age2 * (speed * 0.88f);
  float w2 = 0.0f;
  if (age > 0.22f) {
    w2 = std::exp(-d2 * d2 * 1.65f) * std::cos(d2 * 4.8f) *
         std::exp(-age2 * 0.46f) * 0.65f;
  }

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
  float travel;
  if (age2 >= 0.0f) {
    travel = 1.0f;
  } else {
    travel = std::clamp(age1 / 0.64f, 0.0f, 1.0f);
  }

  if (u > travel + 0.02f) {
    return 0.0f;
  }
  const float clampedAlong = std::clamp(along, 0.0f, segLen);
  const float px = relX - dirX * clampedAlong;
  const float pz = relZ - dirZ * clampedAlong;
  const float perp = std::sqrt(px * px + pz * pz);
  const float fade = 1.0f - std::clamp((age1 - 0.5f) / 5.0f, 0.0f, 1.0f);
  const float env =
      std::exp(-perp * perp * 2.4f) * (fade * fade * (3.0f - 2.0f * fade));
  return std::sin(perp * 11.0f - along * 3.8f - clock * 7.0f) * 0.024f * env;
}

float EvalPondSurfaceOffset(float wx, float wz, float clock, float skip1Age,
                            float skip2Age) {
  float h = std::sin(wx * 1.15f + clock * 1.45f) * 0.0055f +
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
  const char *name = "TitlePondLilyPad";
  if (withFlower) {
    name = "TitlePondLilyPadFlower";
  }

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
    indices.insert(indices.end(), {centerIdx, m1, m0, m0, m1, r1, m0, r1, r0});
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
                                             0.022f + cosT * len * 0.32f),
                                     nrm, cBase);
        const uint32_t r1 = pushVert(toWorld(halfW * 0.72f, sinT * len * 0.32f,
                                             0.022f + cosT * len * 0.32f),
                                     nrm, cBase);
        const uint32_t l2 = pushVert(toWorld(-halfW * 0.82f, sinT * len * 0.72f,
                                             0.022f + cosT * len * 0.72f),
                                     nrm, cTip);
        const uint32_t r2 = pushVert(toWorld(halfW * 0.82f, sinT * len * 0.72f,
                                             0.022f + cosT * len * 0.72f),
                                     nrm, cTip);
        const uint32_t tip =
            pushVert(toWorld(0.0f, sinT * len, 0.022f + cosT * len), nrm, cTip);
        indices.insert(indices.end(),
                       {base, r1, l1, l1, r1, r2, l1, r2, l2, l2, r2, tip});
      }
    };
    addPetalRing(8, 0.0f, 0.42f, 0.135f, 0.036f, 0.022f, {0.72f, 0.72f, 0.66f},
                 {0.88f, 0.86f, 0.79f});
    addPetalRing(6, 0.38f, 0.82f, 0.095f, 0.028f, 0.030f, {0.70f, 0.68f, 0.61f},
                 {0.90f, 0.86f, 0.76f});

    constexpr int kStamenSlices = 8;
    const XMFLOAT3 cGold{0.96f, 0.82f, 0.24f};
    const uint32_t sCenter =
        pushVert({0.0f, 0.068f, 0.0f}, {0.0f, 1.0f, 0.0f}, cGold);
    const uint32_t sRimStart = static_cast<uint32_t>(verts.size());
    for (int s = 0; s <= kStamenSlices; ++s) {
      const float a =
          (static_cast<float>(s) / static_cast<float>(kStamenSlices)) * 2.0f *
          kPi;
      pushVert({std::cos(a) * 0.036f, 0.038f, std::sin(a) * 0.036f},
               {std::cos(a) * 0.35f, 0.93f, std::sin(a) * 0.35f}, cGold);
    }
    for (int s = 0; s < kStamenSlices; ++s) {
      indices.insert(indices.end(),
                     {sCenter, sRimStart + static_cast<uint32_t>(s) + 1u,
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

    auto &transform = ctx.world.Add<components::Transform>(pad.entity);
    transform.position = {spec.x, m_refs.terrainLayout.pondWaterLevelY + 0.014f,
                          spec.z};
    transform.scale = {spec.scale, spec.scale, spec.scale};
    XMStoreFloat4(&transform.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, spec.yaw, 0.0f));

    auto &renderer = ctx.world.Add<components::MeshRenderer>(pad.entity);
    if (spec.hasFlower) {
      renderer.mesh = flowerMesh;
    } else {
      renderer.mesh = leafMesh;
    }
    renderer.shader = sceneryShader;
    renderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
    renderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.isTransparent = false;
    renderer.boundsScale = 2.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = true;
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
    auto *transform = ctx.world.Get<components::Transform>(pad.entity);
    auto *renderer = ctx.world.Get<components::MeshRenderer>(pad.entity);
    if (!transform || !renderer) {
      continue;
    }
    const float h0 =
        EvalPondSurfaceOffset(pad.xz.x, pad.xz.y, clock, skip1Age, skip2Age);
    const float hx = EvalPondSurfaceOffset(pad.xz.x + 0.16f, pad.xz.y, clock,
                                           skip1Age, skip2Age);
    const float hz = EvalPondSurfaceOffset(pad.xz.x, pad.xz.y + 0.16f, clock,
                                           skip1Age, skip2Age);
    const float slopeX = (hx - h0) / 0.16f;
    const float slopeZ = (hz - h0) / 0.16f;

    transform->position = {
        pad.xz.x, m_refs.terrainLayout.pondWaterLevelY + h0 + 0.014f, pad.xz.y};
    transform->scale = {pad.scale, pad.scale, pad.scale};

    const XMVECTOR upVec =
        XMVector3Normalize(XMVectorSet(-slopeX, 1.0f, -slopeZ, 0.0f));
    const XMVECTOR heading =
        XMVectorSet(std::sin(pad.baseYaw), 0.0f, std::cos(pad.baseYaw), 0.0f);
    const XMVECTOR rightVec =
        XMVector3Normalize(XMVector3Cross(upVec, heading));
    const XMVECTOR fwdVec = XMVector3Normalize(XMVector3Cross(rightVec, upVec));
    XMMATRIX basis = XMMatrixIdentity();
    basis.r[0] = rightVec;
    basis.r[1] = upVec;
    basis.r[2] = fwdVec;
    XMStoreFloat4(&transform->rotation, XMQuaternionRotationMatrix(basis));
    renderer->isVisible = true;
  }
}

TitleCinematicDirector::WaterCrown
TitleCinematicDirector::CreateWaterCrown(core::GameContext &ctx,
                                         resources::ShaderHandle shader) {
  constexpr int kCrownRings = 3;
  constexpr int kCrownSlices = 32;
  constexpr int stride = kCrownSlices + 1;
  WaterCrown crown;
  crown.vertices.resize(static_cast<size_t>(kCrownRings) * stride);
  const float ringUvX[kCrownRings] = {0.16f, 0.50f, 0.90f};
  for (int r = 0; r < kCrownRings; ++r) {
    for (int c = 0; c <= kCrownSlices; ++c) {
      const float v = static_cast<float>(c) / static_cast<float>(kCrownSlices);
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
  auto &renderer = ctx.world.Add<components::MeshRenderer>(crown.entity);
  renderer.mesh = crown.mesh;
  renderer.shader = shader;
  renderer.isTransparent = true;
  renderer.blendMode = components::BlendMode::Add;
  renderer.twoSided = true;
  renderer.castShadow = false;
  renderer.boundsScale = 8.0f;
  renderer.keepsVisibleAtDistance = true;
  renderer.isVisible = false;
  return crown;
}

void TitleCinematicDirector::UpdateWaterCrown(core::GameContext &ctx,
                                              WaterCrown &crown,
                                              const XMFLOAT3 &origin, float age,
                                              float scale) {
  auto *renderer = ctx.world.Get<components::MeshRenderer>(crown.entity);
  if (!renderer) {
    return;
  }
  constexpr float kMaxAge = 0.46f;
  const bool visible = age >= 0.0f && age < kMaxAge;
  renderer->isVisible = visible;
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
      float opacity = 0.78f;
      if (r == 2) {
        opacity = 0.54f;
      }
      v.color = {0.92f, 0.98f, 1.04f, fade * opacity};
    }
  }
  if (auto *mesh = ctx.resource.GetMesh(crown.mesh)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), crown.vertices);
  }
}

void TitleCinematicDirector::UpdateWaterParticles(
    core::GameContext &ctx, float t, const DirectX::XMFLOAT4 &cameraRotation) {
  const XMFLOAT3 skipOrigins[2] = {
      {0.65f, m_refs.terrainLayout.pondWaterLevelY + 0.06f, -27.7f},
      {1.68f, m_refs.terrainLayout.pondWaterLevelY + 0.06f, -24.5f},
  };
  const float skipTimes[2] = {kWaterSkip1Time, kWaterSkip2Time};
  constexpr float skipEnergies[] = {1.0f, 0.72f};
  const float skipYaw[2] = {0.31f, 0.19f};
  const XMMATRIX camRotMat =
      XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
  const XMVECTOR camRight = XMVector3Normalize(camRotMat.r[0]);
  const XMVECTOR camUp = XMVector3Normalize(camRotMat.r[1]);

  for (size_t i = 0; i < m_waterDrops.size(); ++i) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_waterDrops[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_waterDrops[i]);
    if (!renderer || !transform) {
      continue;
    }
    const size_t group = i / 32;
    const size_t localIdx = i % 32;
    const float skipAge = t - skipTimes[group];
    float maxLife;
    if (group == 0) {
      maxLife = 1.15f;
    } else {
      maxLife = 1.05f;
    }
    const bool active = skipAge >= 0.0f && skipAge < maxLife;
    renderer->isVisible = active;
    if (!active) {
      continue;
    }

    const bool isMist = (localIdx % 5 == 0);
    const bool isSparkle = (!isMist && (localIdx % 2 == 0));
    const float fade = 1.0f - Smooth(0.18f, maxLife, skipAge);
    float opacity = 0.72f;
    float horizontalSpeed = 2.8f, verticalSpeed = 3.2f;
    if (isMist) {
      opacity = 0.24f;
      horizontalSpeed = 1.6f;
      verticalSpeed = 0.65f;
    } else if (isSparkle) {
      opacity = 0.88f;
    }
    renderer->color.w = fade * opacity;

    const float u = static_cast<float>(localIdx) / 31.0f;
    const float fan =
        (u - 0.5f) * 2.36f +
        0.24f * std::sin(static_cast<float>(localIdx) * 2.399963f);
    const float az = skipYaw[group] + fan;
    const float skipEnergy = skipEnergies[group];
    const float speed =
        (horizontalSpeed + static_cast<float>(localIdx % 6) * 0.62f) *
        skipEnergy;
    const float vy0 =
        (verticalSpeed + static_cast<float>(localIdx % 5) * 0.62f) * skipEnergy;

    const float vx = std::sin(az) * speed;
    const float vz = std::cos(az) * speed;
    const float vy = vy0 - 9.2f * skipAge;
    const XMFLOAT3 &origin = skipOrigins[group];
    transform->position = {origin.x + vx * skipAge,
                           origin.y + vy0 * skipAge - 4.6f * skipAge * skipAge,
                           origin.z + vz * skipAge};

    if (isMist) {
      transform->rotation = cameraRotation;
      const float sz = 0.16f + Smooth(0.0f, maxLife, skipAge) * 0.20f;
      transform->scale = {sz, sz, sz};
    } else {
      const XMVECTOR velVec = XMVectorSet(vx, vy, vz, 0.0f);
      const float vxCam = XMVectorGetX(XMVector3Dot(velVec, camRight));
      const float vyCam = XMVectorGetX(XMVector3Dot(velVec, camUp));
      const float zRoll = std::atan2(-vxCam, vyCam);
      XMStoreFloat4(
          &transform->rotation,
          XMQuaternionRotationAxis(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), zRoll));
      const float sz =
          (0.032f + 0.012f * (localIdx % 4)) * (0.65f + 0.50f * fade);
      if (isSparkle) {
        transform->scale = {sz * 0.55f, sz * 2.25f, sz * 0.55f};
      } else {
        transform->scale = {sz * 0.85f, sz * 1.45f, sz * 0.85f};
      }
    }
  }

  for (size_t g = 0; g < 2; ++g) {
    UpdateWaterCrown(ctx, m_waterCrowns[g], skipOrigins[g], t - skipTimes[g],
                     skipEnergies[g]);
  }

  for (size_t r = 0; r < m_waterRings.size(); ++r) {
    const size_t group = r / 2;
    const size_t ringInGroup = r % 2;
    const float ringAge =
        (t - skipTimes[group]) - static_cast<float>(ringInGroup) * 0.16f;
    const bool ringActive = ringAge >= 0.0f && ringAge < 1.05f;
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_waterRings[r]);
    auto *transform = ctx.world.Get<components::Transform>(m_waterRings[r]);
    if (!renderer || !transform) {
      continue;
    }
    renderer->isVisible = ringActive;
    if (ringActive) {
      const float ringFade = 1.0f - Smooth(0.18f, 1.05f, ringAge);
      const float dia = 0.42f + Smooth(0.0f, 1.05f, ringAge) * 1.45f;
      constexpr float opacity[] = {0.50f, 0.44f};
      renderer->color = {0.88f, 0.96f, 1.0f, ringFade * opacity[group]};
      transform->position = {skipOrigins[group].x,
                             m_refs.terrainLayout.pondWaterLevelY + 0.03f,
                             skipOrigins[group].z};
      transform->rotation = {0.0f, 0.0f, 0.0f, 1.0f};
      transform->scale = {dia, 0.02f, dia};
    }
  }
}

} // namespace game::scenes::title_cinematic
