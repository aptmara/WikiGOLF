/**
 * @file SlopeVisualizationSystem.cpp
 * @brief SlopeVisualizationSystemの実装です。
*/

#include "SlopeVisualizationSystem.h"
#include "../../ecs/World.h"
#include "../components/MeshRenderer.h"
#include "../components/Transform.h"
#include "WikiTerrainSystem.h"
#include <algorithm>
#include <cmath>

namespace game::systems {

using namespace DirectX;
using namespace game::components;

namespace {
constexpr const char *kMeshName = "SlopeVisualizationOverlay";
} // namespace

void SlopeVisualizationSystem::Initialize(resources::ResourceManager &resource) {
  m_shader = resource.LoadShader(
      "SlopeOverlay", L"Assets/shaders/SlopeOverlayVS.hlsl",
      L"Assets/shaders/SlopeOverlayPS.hlsl");
}

void SlopeVisualizationSystem::Shutdown(ecs::World &world) {
  m_entityOwner.DestroyAll(world);
  m_overlayEntity = UINT32_MAX;
  m_fadeAlpha = 0.0f;
  m_hasMesh = false;
  m_lastBuildCenter = {1.0e9f, 0.0f, 1.0e9f};
}

bool SlopeVisualizationSystem::Update(SlopeOverlayRenderers renderers, float dt,
                                      bool visible,
                                      const DirectX::XMFLOAT3 &center,
                                      const WikiTerrainSystem *terrain) {
  // フェード係数を目標値(表示=1、非表示=0)へdt分だけ近づける
  const float target = (visible && terrain) ? 1.0f : 0.0f;
  const float step = (kFadeDuration > 0.0f) ? (dt / kFadeDuration) : 1.0f;
  if (m_fadeAlpha < target) {
    m_fadeAlpha = (std::min)(target, m_fadeAlpha + step);
  } else if (m_fadeAlpha > target) {
    m_fadeAlpha = (std::max)(target, m_fadeAlpha - step);
  }

  bool needsRebuild = false;
  if (visible && terrain) {
    const float dx = center.x - m_lastBuildCenter.x;
    const float dz = center.z - m_lastBuildCenter.z;
    needsRebuild =
        !m_hasMesh || std::sqrt(dx * dx + dz * dz) > kRebuildDistance;
  }

  ApplyFade(renderers.Get<MeshRenderer>(m_overlayEntity));
  return needsRebuild;
}

void SlopeVisualizationSystem::Rebuild(ecs::World &world,
                                       resources::ResourceManager &resource,
                                       const DirectX::XMFLOAT3 &center,
                                       const WikiTerrainSystem &terrain) {
  RebuildMesh(world, resource, center, terrain);
  m_lastBuildCenter = center;
  ApplyFade(world.Get<MeshRenderer>(m_overlayEntity));
}

void SlopeVisualizationSystem::ForceHide(SlopeOverlayRenderers renderers) {
  m_fadeAlpha = 0.0f;
  ApplyFade(renderers.Get<MeshRenderer>(m_overlayEntity));
}

void SlopeVisualizationSystem::ApplyFade(MeshRenderer *mr) const {
  if (!mr) return;
  mr->isVisible = m_fadeAlpha > 0.001f;
  mr->customFlags.x = m_fadeAlpha;
}

void SlopeVisualizationSystem::RebuildMesh(ecs::World &world,
                                           resources::ResourceManager &resource,
                                           const DirectX::XMFLOAT3 &center,
                                           const WikiTerrainSystem &terrain) {
  const auto terrainData = terrain.GetTerrainData();
  if (!terrainData) {
    return;
  }

  const auto built =
      SlopeVisualizationMeshBuilder::Build(*terrainData, center, m_config);
  if (built.IsEmpty()) {
    return;
  }

  const auto meshHandle =
      resource.CreateDynamicMesh(kMeshName, built.vertices, built.indices);

  if (m_overlayEntity == UINT32_MAX) {
    m_overlayEntity = m_entityOwner.Create(world);
    world.Add<Transform>(m_overlayEntity);

    auto &mr = world.Add<MeshRenderer>(m_overlayEntity);
    mr.mesh = meshHandle;
    mr.shader = m_shader;
    mr.color = {1.0f, 1.0f, 1.0f, 1.0f};
    mr.hasTexture = false;
    mr.hasNormalMap = false;
    mr.isTransparent = true;
    // 加算ブレンドにすることで、地面のHTML描画（ウィキ記事テクスチャ）を
    // 覆い隠さずに傾斜の色だけを重ねて表示する
    mr.blendMode = BlendMode::Add;
    mr.isVisible = false; // 直後のApplyFade()でフェード係数に応じて反映される
  } else if (auto *mr = world.Get<MeshRenderer>(m_overlayEntity)) {
    mr->mesh = meshHandle;
  }

  m_hasMesh = true;
}

} // namespace game::systems
