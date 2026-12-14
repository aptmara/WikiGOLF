/**
 * @file TitleCinematicResources.cpp
 * @brief 光跡とパーティクルの生成。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../systems/ParticleShapes.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::CreateRibbonsAndPond(core::GameContext &ctx) {
  auto ribbonShader = ctx.resource.LoadShader(
      "TitleRibbon", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleRibbonPS.hlsl");

  m_ballRibbon = CreateRibbonStrip(ctx, 144, ribbonShader);
  m_approachLightTrail = CreateRibbonStrip(ctx, 48, ribbonShader);
  m_globeEdges.vertices.resize(30 * 4);
  std::vector<uint32_t> networkIndices;
  networkIndices.reserve(30 * 6);
  for (uint32_t i = 0; i < 30; ++i) {
    const uint32_t base = i * 4;
    networkIndices.insert(networkIndices.end(), {base, base + 2, base + 1,
                                                 base + 1, base + 2, base + 3});
    for (uint32_t j = 0; j < 4; ++j) {
      auto &vertex = m_globeEdges.vertices[base + j];
      constexpr float horizontalOffsets[] = {-30.0f, 30.0f};
      vertex.position = {horizontalOffsets[j % 2], 0.0f, 0.0f};
      vertex.normal = {0.0f, 1.0f, 0.0f};
      vertex.texCoord = {static_cast<float>(j % 2), static_cast<float>(j / 2)};
    }
  }
  m_globeEdges.mesh = ctx.resource.CreateDynamicSkinnedMesh(
      m_globeEdges.vertices, networkIndices);
  m_dynamicMeshes.push_back(m_globeEdges.mesh);
  m_globeEdges.entity = m_owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(m_globeEdges.entity);
  auto &globeEdgesRenderer =
      ctx.world.Add<components::MeshRenderer>(m_globeEdges.entity);
  globeEdgesRenderer.mesh = m_globeEdges.mesh;
  globeEdgesRenderer.shader = ribbonShader;
  globeEdgesRenderer.isTransparent = true;
  globeEdgesRenderer.blendMode = components::BlendMode::Add;
  globeEdgesRenderer.twoSided = true;
  globeEdgesRenderer.castShadow = false;
  globeEdgesRenderer.boundsScale = 60.0f;
  globeEdgesRenderer.keepsVisibleAtDistance = true;
  globeEdgesRenderer.isVisible = false;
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

  CreatePond(ctx);
  CreateSunburst(ctx, ribbonShader);
  CreateSunShafts(ctx, ribbonShader);
}

void TitleCinematicDirector::CreateShardsAndParticles(core::GameContext &ctx,
                                                       bool prepareFlyover) {
  auto particleShader =
      ctx.resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl",
                              L"Assets/shaders/ParticlePS.hlsl");
  auto quadMesh = ctx.resource.LoadMesh("builtin/quad");

  if (prepareFlyover) {
    auto pageShader = ctx.resource.LoadShader(
        "TitleArticlePage", L"Assets/shaders/TitleArticlePageVS.hlsl",
        L"Assets/shaders/TitleArticlePagePS.hlsl");
    CreatePaperShards(ctx, pageShader, quadMesh);
  }
  const auto makeParticle = [&](float shape, float variant, XMFLOAT4 color) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = quadMesh;
    renderer.shader = particleShader;
    renderer.customFlags = {shape, variant, 0.0f, 0.0f};
    renderer.color = color;
    renderer.isTransparent = true;
    renderer.blendMode = components::BlendMode::Add;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
    return e;
  };

  for (auto &node : m_globeNodes) {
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
        game::particle::shape::kIceShard, 0.0f, {1.6f, 1.28f, 0.55f, 0.0f}));
  }

  m_grassParticles.clear();
  for (int i = 0; i < 64; ++i) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = quadMesh;
    renderer.shader = particleShader;
    renderer.customFlags = {game::particle::shape::kGrassBlade, 0.0f, 0.0f,
                            0.0f};
    renderer.color = {0.46f, 0.78f, 0.26f, 0.92f};
    renderer.isTransparent = true;
    renderer.blendMode = components::BlendMode::Alpha;
    renderer.isVisible = false;
    m_grassParticles.push_back(e);
  }

  m_motes.clear();
  for (int i = 0; i < 112; ++i) {
    XMFLOAT4 moteColor{1.0f, 0.90f, 0.58f, 0.0f};
    if (i >= 80) {
      moteColor = {0.48f, 1.02f, 1.50f, 0.0f};
      if (i % 2 == 0) {
        moteColor = {1.40f, 1.12f, 0.46f, 0.0f};
      }
    } else if (i % 3 == 0) {
      moteColor = {1.05f, 0.96f, 0.72f, 0.0f};
    }

    m_motes.push_back(makeParticle(game::particle::shape::kNone,
                                   game::particle::variant::kCrossStar,
                                   moteColor));
  }

  m_waterDrops.clear();
  for (int i = 0; i < 64; ++i) {
    const int localIdx = i % 32;
    const bool isMist = (localIdx % 5 == 0);
    const bool isSparkle = (!isMist && (localIdx % 2 == 0));
    float shape = game::particle::shape::kWaterDrop;
    XMFLOAT4 dropColor{0.88f, 1.05f, 1.22f, 0.0f};
    if (isMist) {
      shape = game::particle::shape::kSoftCloud;
      dropColor = {0.92f, 0.97f, 1.0f, 0.0f};
    } else if (isSparkle) {
      shape = game::particle::shape::kIceShard;
      dropColor = {1.18f, 1.28f, 1.40f, 0.0f};
    }

    const auto e = makeParticle(shape, 0.0f, dropColor);
    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(e)) {
      if (isMist) {
        renderer->blendMode = components::BlendMode::Alpha;
      } else {
        renderer->blendMode = components::BlendMode::Add;
      }
    }
    m_waterDrops.push_back(e);
  }
  m_divotParticles.clear();
  for (int i = 0; i < 32; ++i) {
    const bool isMist = (i >= 22);
    float shape = game::particle::shape::kGrassBlade;
    XMFLOAT4 color{0.38f, 0.68f, 0.22f, 0.0f};
    if (isMist) {
      shape = game::particle::shape::kSoftCloud;
      color = {0.92f, 0.94f, 0.86f, 0.0f};
    }
    const auto e = makeParticle(shape, 0.0f, color);

    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(e)) {
      renderer->blendMode = components::BlendMode::Alpha;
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
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = cylMesh;
    renderer.shader = particleShader;
    renderer.customFlags = {game::particle::shape::kGroundRing, 0.90f, 0.0f,
                            0.0f};
    renderer.color = {0.85f, 0.95f, 1.0f, 0.0f};
    renderer.isTransparent = true;
    renderer.blendMode = components::BlendMode::Alpha;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
    m_waterRings[r] = e;
  }
  for (size_t r = 0; r < m_cupRings.size(); ++r) {
    const auto e = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = cylMesh;
    renderer.shader = particleShader;
    renderer.customFlags = {game::particle::shape::kGroundRing, 0.58f, 0.0f,
                            0.0f};
    if (r == 0) {
      renderer.color = XMFLOAT4{1.15f, 0.96f, 0.42f, 0.0f};
    } else {
      renderer.color = XMFLOAT4{0.48f, 0.95f, 1.35f, 0.0f};
    }

    renderer.isTransparent = true;
    renderer.blendMode = components::BlendMode::Add;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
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
    int sparkCount = 20;
    if (b == 4) {
      sparkCount = 64;
    } else if (b == 1) {
      sparkCount = 30;
    }
    for (int s = 0; s < sparkCount; ++s) {
      m_bursts[b].sparks.push_back(
          makeParticle(game::particle::shape::kEmber, 0.0f, burstColors[b]));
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

} // namespace game::scenes::title_cinematic
