/**
 * @file TitleCinematicWildlife.cpp
 * @brief 鳥・蝶・花びらと落ち葉の動き。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../systems/ParticleShapes.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::CreateBirds(core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  constexpr XMFLOAT3 kBasePos[12] = {
      {0.0f, 0.02f, 0.38f},   {0.0f, 0.05f, 0.04f},    {0.0f, 0.03f, -0.20f},
      {0.0f, 0.02f, -0.34f},  {-0.13f, 0.03f, -0.45f}, {0.13f, 0.03f, -0.45f},
      {-0.34f, 0.05f, 0.14f}, {-0.28f, 0.03f, -0.12f}, {-0.74f, 0.06f, -0.08f},
      {0.34f, 0.05f, 0.14f},  {0.28f, 0.03f, -0.12f},  {0.74f, 0.06f, -0.08f},
  };
  constexpr XMFLOAT4 kWhite{0.96f, 0.97f, 0.99f, 1.0f};
  constexpr XMFLOAT4 kTipBlue{0.62f, 0.72f, 0.84f, 1.0f};
  const std::vector<uint32_t> indices = {
      0, 6,  1, 1, 6, 7,  1, 7,  2,  6, 8, 7, 0, 1, 9,
      1, 10, 9, 1, 2, 10, 9, 10, 11, 2, 4, 3, 2, 3, 5,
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
      if (isTipOrTail) {
        vert.color = kTipBlue;
      } else {
        vert.color = kWhite;
      }
    }
    bird.mesh = ctx.resource.CreateDynamicSkinnedMesh(bird.vertices, indices);
    bird.entity = m_owner.Create(ctx.world);
    auto &transform = ctx.world.Add<components::Transform>(bird.entity);
    transform.scale = {1.25f, 1.25f, 1.25f};
    auto &renderer = ctx.world.Add<components::MeshRenderer>(bird.entity);
    renderer.mesh = bird.mesh;
    renderer.shader = sceneryShader;
    renderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
    renderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.isTransparent = false;
    renderer.boundsScale = 4.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = true;
  }
}

void TitleCinematicDirector::UpdateBirds(core::GameContext &ctx, float clock,
                                         float timelineT) {
  const float phaseBlend = Smooth(4.2f, 11.0f, timelineT);
  const auto evalPos = [&](size_t idx, float clk,
                           float timelineTime) -> XMFLOAT3 {
    const float phase = m_birds[idx].phase;
    const float shootClear = 3.6f * Smooth(2.2f, 4.2f, timelineTime);
    XMFLOAT3 flyoverPosition{};
    if (idx < 3) {
      const float fi = static_cast<float>(idx);
      flyoverPosition = {-10.5f + timelineTime * 3.4f + (fi - 1.0f) * 2.4f,
                         8.0f + fi * 0.85f +
                             0.42f * std::sin(clk * 1.1f + phase) + shootClear,
                         -22.0f + fi * 3.2f};
    } else {
      const float fi = static_cast<float>(idx - 3);
      flyoverPosition = {11.0f + timelineTime * 2.2f + fi * 3.0f,
                         9.6f + fi * 0.8f + 0.35f * std::sin(clk + phase) +
                             shootClear,
                         -17.5f + fi * 3.0f};
    }

    const bool isLeft = (idx % 2 == 0);
    XMFLOAT3 center{25.0f, 11.0f, 39.0f};
    float rx = 8.5f, speed = -0.25f, offset = 1.8f;
    if (isLeft) {
      center = {-23.0f, 10.2f, 36.0f};
      rx = 7.5f;
      speed = 0.28f;
      offset = 0.0f;
    }
    const float rz = 5.5f;
    const float ang = clk * speed + phase + offset;

    const XMFLOAT3 orbit{center.x + rx * std::cos(ang),
                         center.y + 0.55f * static_cast<float>(idx / 2) +
                             0.48f * std::sin(ang * 2.0f + phase),
                         center.z + rz * std::sin(ang)};

    const float b = Smooth(4.2f, 11.0f, timelineTime);
    return {flyoverPosition.x + (orbit.x - flyoverPosition.x) * b,
            flyoverPosition.y + (orbit.y - flyoverPosition.y) * b,
            flyoverPosition.z + (orbit.z - flyoverPosition.z) * b};
  };

  for (size_t i = 0; i < m_birds.size(); ++i) {
    auto &bird = m_birds[i];
    auto *transform = ctx.world.Get<components::Transform>(bird.entity);
    auto *renderer = ctx.world.Get<components::MeshRenderer>(bird.entity);
    if (!transform || !renderer) {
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
    float nextTime = timelineT;
    if (phaseBlend > 0.01f && phaseBlend < 0.99f) {
      nextTime += dtStep;
    }
    const XMFLOAT3 posAhead =
        evalPos(i, clock + dtStep, std::min(kTimelineEnd, nextTime));

    const float vx = posAhead.x - pos.x;
    const float vy = posAhead.y - pos.y;
    const float vz = posAhead.z - pos.z;
    float yaw;
    if ((vx * vx + vz * vz) > 1.0e-6f) {
      yaw = std::atan2(vx, vz);
    } else {
      yaw = 0.0f;
    }

    const float pitch =
        -std::atan2(vy, std::max(std::sqrt(vx * vx + vz * vz), 0.1f)) * 0.6f;
    float bank = 0.22f * phaseBlend;
    if (i % 2 == 0) {
      bank = -bank;
    }
    transform->position = pos;
    const float sc =
        1.15f + 0.20f * phaseBlend + 0.06f * static_cast<float>(i % 3);
    transform->scale = {sc, sc, sc};
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationRollPitchYaw(pitch, yaw, bank));
    renderer->isVisible = true;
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
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = m_azaleaPetalMesh;
    renderer.shader = sceneryShader;
    renderer.color = kTints[i % 3];
    renderer.customFlags = {1.0f, 1.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.isTransparent = false;
    renderer.boundsScale = 2.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
    m_azaleaPetals[i] = e;
  }
}

void TitleCinematicDirector::UpdateAzaleaPetals(core::GameContext &ctx,
                                                float clock,
                                                float timelineTime) {
  const float env = Smooth(13.50f, 15.10f, timelineTime);
  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 cameraEye = CameraPosition(cameraTransform);

  for (size_t i = 0; i < m_azaleaPetals.size(); ++i) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_azaleaPetals[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_azaleaPetals[i]);
    if (!renderer || !transform) {
      continue;
    }
    if (env <= 0.01f) {
      renderer->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(seed * 17.31f + 0.5f) * 8421.7f, 1.0f);
    const float u1 = WrapUnit(h1);
    const float h2 = std::fmod(std::sin(seed * 43.87f + 1.2f) * 5193.3f, 1.0f);
    const float u2 = WrapUnit(h2);

    const float cycle = std::fmod(
        clock * (0.045f + 0.009f * static_cast<float>(i % 4)) + seed * 0.21f,
        1.0f);
    float px = -10.5f + cycle * 21.0f;
    float py =
        1.05f + 2.85f * u1 + 0.38f * std::sin(clock * 1.15f + seed * 1.7f);
    float pz = -2.2f + 10.2f * u2;
    if (i < 8) {
      pz = -4.2f + 5.7f * u2;
    }
    pz += 0.45f * std::cos(clock * 0.85f + seed);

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
    const float cdx = px - cameraEye.x;
    const float cdy = py - cameraEye.y;
    const float cdz = pz - cameraEye.z;
    const float distToCam = std::sqrt(cdx * cdx + cdy * cdy + cdz * cdz);
    if (distToCam < 5.00f) {
      renderer->isVisible = false;
      continue;
    }

    const float edgeFade = std::sin(cycle * kPi);
    const float s =
        env * edgeFade * (0.88f + 0.28f * static_cast<float>(i % 3));
    if (s <= 0.02f) {
      renderer->isVisible = false;
      continue;
    }
    renderer->isVisible = true;
    transform->position = {px, py, pz};
    transform->scale = {s, s, s};
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationRollPitchYaw(
                      clock * 1.45f + seed * 1.1f, clock * 1.90f + seed * 1.7f,
                      clock * 1.10f + seed * 0.7f));
  }
}

void TitleCinematicDirector::CreateButterfliesAndLeaves(
    core::GameContext &ctx) {
  auto sceneryShader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");

  constexpr XMFLOAT3 kWingBase[8] = {
      {0.0f, 0.0f, 0.055f},       {0.0f, 0.0f, -0.055f},
      {-0.055f, 0.015f, 0.045f},  {-0.068f, 0.012f, -0.020f},
      {-0.036f, 0.008f, -0.048f}, {0.055f, 0.015f, 0.045f},
      {0.068f, 0.012f, -0.020f},  {0.036f, 0.008f, -0.048f},
  };
  const std::vector<uint32_t> butterflyIdx = {
      0, 2, 3, 0, 3, 4, 0, 4, 1, 0, 5, 6, 0, 6, 7, 0, 7, 1,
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
    bf.zone = 2;
    if (i < 3) {
      bf.zone = 0;
    } else if (i < 5) {
      bf.zone = 1;
    }
    bf.vertices.resize(8);
    const size_t pal = i % 3;
    for (size_t v = 0; v < 8; ++v) {
      auto &vert = bf.vertices[v];
      vert.position = kWingBase[v];
      vert.normal = {0.0f, 1.0f, 0.0f};
      vert.texCoord = {0.5f, 0.5f};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, 0.0f, 1.0f};
      if (v < 2) {
        vert.color = kButterflyInner[pal];
      } else {
        vert.color = kButterflyOuter[pal];
      }
    }
    bf.mesh = ctx.resource.CreateDynamicSkinnedMesh(bf.vertices, butterflyIdx);
    bf.entity = m_owner.Create(ctx.world);
    auto &transform = ctx.world.Add<components::Transform>(bf.entity);
    transform.scale = {1.45f, 1.45f, 1.45f};
    auto &renderer = ctx.world.Add<components::MeshRenderer>(bf.entity);
    renderer.mesh = bf.mesh;
    renderer.shader = sceneryShader;
    renderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
    renderer.customFlags = {1.0f, 1.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.isTransparent = false;
    renderer.boundsScale = 2.5f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = true;
  }

  constexpr XMFLOAT4 kLeafTints[3] = {
      {0.44f, 0.72f, 0.24f, 1.0f},
      {0.62f, 0.84f, 0.30f, 1.0f},
      {0.82f, 0.88f, 0.34f, 1.0f},
  };
  for (size_t i = 0; i < m_driftingLeaves.size(); ++i) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = m_azaleaPetalMesh;
    renderer.shader = sceneryShader;
    renderer.color = kLeafTints[i % 3];
    renderer.customFlags = {1.0f, 1.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.isTransparent = false;
    renderer.boundsScale = 2.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
    m_driftingLeaves[i] = e;
  }
}

void TitleCinematicDirector::UpdateButterfliesAndLeaves(
    core::GameContext &ctx, float clock, float timelineTime,
    const XMFLOAT3 &cameraEye, bool isMenuIdle) {
  constexpr float kWingSpread[8] = {0.0f,   0.0f,   0.058f, 0.072f,
                                    0.038f, 0.058f, 0.072f, 0.038f};
  const float pondY = m_refs.terrainLayout.pondWaterLevelY;

  for (size_t i = 0; i < m_butterflies.size(); ++i) {
    auto &bf = m_butterflies[i];
    auto *transform = ctx.world.Get<components::Transform>(bf.entity);
    auto *renderer = ctx.world.Get<components::MeshRenderer>(bf.entity);
    if (!transform || !renderer) {
      continue;
    }
    if (isMenuIdle && bf.zone != 2) {
      renderer->isVisible = false;
      continue;
    }
    if (!isMenuIdle && bf.zone == 0 && timelineTime > 5.0f) {
      renderer->isVisible = false;
      continue;
    }
    if (!isMenuIdle && bf.zone == 1 &&
        (timelineTime < 4.5f || timelineTime > 11.5f)) {
      renderer->isVisible = false;
      continue;
    }

    const float fi = static_cast<float>(i);
    const float ang =
        clock * (0.72f + 0.14f * static_cast<float>(i % 3)) + bf.phase;
    const auto sampleBfPos = [&](float a, float clk) -> XMFLOAT3 {
      float cx = 0.0f;
      float cz = 0.0f;
      float rx = 1.6f;
      float rz = 2.2f;
      float baseY = 0.55f;
      if (bf.zone == 0) {
        float side;
        if (i % 2 == 0) {
          side = -1.0f;
        } else {
          side = 1.0f;
        }
        cx = side * (2.6f + 0.7f * static_cast<float>(i));
        cz = -56.0f + fi * 4.5f;
        baseY = SampleGroundY(ctx, cx, cz) + 0.45f +
                0.20f * static_cast<float>(i % 2);
      } else if (bf.zone == 1) {
        cx = 4.6f;
        cz = -23.5f;
        if (i == 3) {
          cx = -4.4f;
          cz = -27.5f;
        }

        rx = 1.35f;
        rz = 1.85f;
        baseY = pondY + 0.48f;
      } else {
        const size_t local = i - 5;
        if (local % 2 == 0) {
          cx = -5.8f;
        } else {
          cx = 6.0f;
        }
        cz = -3.5f + static_cast<float>(local) * 3.4f;
        rx = 1.75f;
        rz = 2.4f;
        baseY = SampleGroundY(ctx, cx, cz) + 1.15f +
                0.25f * static_cast<float>(local);
      }
      return {cx + std::cos(a) * rx + 0.35f * std::sin(a * 2.1f),
              baseY + 0.32f * std::sin(clk * 2.4f + bf.phase) +
                  0.14f * std::cos(clk * 5.2f + bf.phase),
              cz + std::sin(a * 0.85f) * rz};
    };

    const XMFLOAT3 pos = sampleBfPos(ang, clock);
    const float dxCam = pos.x - cameraEye.x;
    const float dyCam = pos.y - cameraEye.y;
    const float dzCam = pos.z - cameraEye.z;
    if ((dxCam * dxCam + dyCam * dyCam + dzCam * dzCam) < 2.8f * 2.8f) {
      renderer->isVisible = false;
      continue;
    }

    const float flap = std::sin(clock * (13.5f + fi * 0.8f) + bf.phase);
    const float wingAngle = flap * 0.92f + 0.18f;
    const float cosW = std::cos(wingAngle);
    const float sinW = std::sin(wingAngle);
    for (int v = 2; v < 8; ++v) {
      float sign;
      if (v < 5) {
        sign = -1.0f;
      } else {
        sign = 1.0f;
      }
      bf.vertices[v].position.x = sign * kWingSpread[v] * cosW;
      bf.vertices[v].position.y = 0.012f + std::abs(kWingSpread[v]) * sinW;
    }
    if (auto *mesh = ctx.resource.GetMesh(bf.mesh)) {
      mesh->UpdateVertices(ctx.graphics.GetContext(), bf.vertices);
    }

    const XMFLOAT3 nextPos = sampleBfPos(ang + 0.06f, clock + 0.06f);
    const float yaw = std::atan2(nextPos.x - pos.x, nextPos.z - pos.z);
    renderer->isVisible = true;
    transform->position = pos;
    const float sc = 1.35f + 0.22f * static_cast<float>(i % 3);
    transform->scale = {sc, sc, sc};
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationRollPitchYaw(-0.18f, yaw, flap * 0.14f));
  }

  for (size_t i = 0; i < m_driftingLeaves.size(); ++i) {
    auto *renderer =
        ctx.world.Get<components::MeshRenderer>(m_driftingLeaves[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_driftingLeaves[i]);
    if (!renderer || !transform) {
      continue;
    }
    const float seed = static_cast<float>(i);
    const float h1 = std::fmod(std::sin(seed * 23.17f + 0.9f) * 9311.4f, 1.0f);
    const float u1 = WrapUnit(h1);
    const float h2 = std::fmod(std::sin(seed * 51.43f + 1.7f) * 6271.9f, 1.0f);
    const float u2 = WrapUnit(h2);

    const bool isCourseWing = (!isMenuIdle && i < 18);
    const float life = std::fmod(
        clock * (0.095f + 0.014f * static_cast<float>(i % 5)) + seed * 0.27f,
        1.0f);
    float px = 0.0f;
    float py = 0.0f;
    float pz = 0.0f;
    if (isCourseWing) {
      float side;
      if (i % 2 == 0) {
        side = -1.0f;
      } else {
        side = 1.0f;
      }
      px = side * (5.0f + 7.5f * u1) + life * 3.8f +
           0.55f * std::sin(clock * 1.9f + seed);
      pz = -54.0f + u2 * 50.0f + life * 2.6f;
      py = SampleGroundY(ctx, px, pz) + 4.4f * (1.0f - life) + 0.35f;
    } else {
      float side;
      if (i % 2 == 0) {
        side = -1.0f;
      } else {
        side = 1.0f;
      }
      px = side * (4.6f + 6.8f * u1) + life * 3.2f +
           0.48f * std::sin(clock * 1.6f + seed);
      pz = -6.0f + u2 * 26.0f + life * 2.2f;
      py = SampleGroundY(ctx, px, pz) + 4.6f * (1.0f - life) + 0.45f;
    }

    const float dx = px - cameraEye.x;
    const float dy = py - cameraEye.y;
    const float dz = pz - cameraEye.z;
    const float distSq = dx * dx + dy * dy + dz * dz;
    if (distSq < 4.2f * 4.2f || distSq > 48.0f * 48.0f ||
        (isMenuIdle && std::abs(px) < 3.4f && pz < -3.0f)) {
      renderer->isVisible = false;
      continue;
    }
    const float s = std::sin(life * kPi) * (0.90f + 0.35f * u1);
    if (s <= 0.03f) {
      renderer->isVisible = false;
      continue;
    }
    renderer->isVisible = true;
    transform->position = {px, py, pz};
    transform->scale = {s * 0.95f, s * 1.25f, s};
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationRollPitchYaw(
                      clock * 1.65f + seed * 1.3f, clock * 2.15f + seed * 1.7f,
                      clock * 1.25f + seed * 0.8f));
  }
}

} // namespace game::scenes::title_cinematic
