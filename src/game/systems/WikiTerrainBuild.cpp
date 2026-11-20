/**
 * @file WikiTerrainBuild.cpp
 * @brief インクリメンタルな地形構築を実装します。
*/

#include "WikiTerrainSystem.h"
#include "HtmlTerrainRegions.h"
#include "../../core/GameContext.h"
#include "../../core/Logger.h"
#include "../../core/Profiler.h"
#include "../../ecs/World.h"
#include "../../resources/ResourceManager.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "TerrainLayoutRules.h"
#include "../scenes/TutorialCourseLayout.h"
#include "TerrainMaterialAssets.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "../utils/ParRules.h"
#include "../../graphics/TangentGenerator.h"
#include <DirectXMath.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <memory>
#include <string>

namespace game::systems {

using namespace DirectX;
using namespace game::components;

/**
 * @brief インクリメンタルな地形構築を開始します。
*/
void WikiTerrainSystem::BeginBuildField(
    const std::string              &pageTitle,
    const graphics::WikiTextureResult &textureResult,
    float fieldWidth, float fieldDepth,
    const std::vector<std::string> &pageCategories)
{
  // 既存の非同期タスクが残っていれば回収
  if (m_terrainFuture.valid()) {
    m_terrainFuture.get();
  }
  if (m_backdropFuture.valid()) {
    m_backdropFuture.get();
  }

  m_buildPageTitle      = pageTitle;
  m_buildFieldWidth     = fieldWidth;
  m_buildFieldDepth     = fieldDepth;
  m_buildPageCategories = pageCategories;
  m_buildTexWidth       = textureResult.width;
  m_buildTexHeight      = textureResult.height;
  m_buildLinks          = textureResult.links;

  // タイルコピー（Tile は ComPtr を持つので浅コピーで参照カウントが増える）
  m_buildTiles = textureResult.tiles;
  if (m_buildTiles.empty() && textureResult.texture) {
    // 旧APIとの後方互換：単一テクスチャをタイルとして扱う
    graphics::WikiTextureResult::Tile t;
    t.texture  = textureResult.texture;
    t.srv      = textureResult.srv;
    t.width    = textureResult.width;
    t.height   = textureResult.height;
    t.offsetY  = 0.0f;
    m_buildTiles.push_back(t);
  }

  m_buildTileIndex = 0;
  m_tileMeshCaches.clear();
  m_buildProgress  = 0.0f;

  // フィールド寸法に対してセル間隔が大きくなりすぎない解像度を使用する。
  const TerrainResolution terrainResolution =
      TerrainLayoutRules::CalculateResolution(fieldWidth, fieldDepth);
  m_buildResX = terrainResolution.x;
  m_buildResZ = terrainResolution.z;

  // TerrainGenerator を別スレッドで開始（CPU演算のみ、ECS/GPU不使用）
  const std::string seedText  = pageTitle;
  const Biome biome =
      TerrainLayoutRules::DetermineBiome(pageCategories, pageTitle);
  m_biome = biome;

  TerrainConfig config;
  config.htmlCourse = textureResult.layoutWidth > 0;
  config.htmlRegions = HtmlRegions(textureResult);
  config.worldWidth   = fieldWidth;
  config.worldDepth   = fieldDepth;
  config.resolutionX  = m_buildResX;
  config.resolutionZ  = m_buildResZ;
  config.heightScale  = 1.5f;
  config.biome        = biome;
  config.friction     = 0.5f;
  config.generateExtension = true; // コース外の延長地形も同じ規則で作る
  config.restitution  = 0.3f;
  switch (biome) {
    case Biome::Desert: config.heightScale = 2.5f; break;
    case Biome::Ice: config.heightScale = 1.0f; break;
    case Biome::Rock: config.heightScale = 3.0f; break;
    default: break;
  }

  // ホール位置を計算してTerrainGeneratorに渡す
  std::vector<DirectX::XMFLOAT2> holePositions;
  float texW = (float)m_buildTexWidth;
  float texH = (float)m_buildTexHeight;
  if (texW > 0 && texH > 0) {
    for (const auto &link : m_buildLinks) {
      float cx = link.x + link.width  * 0.5f;
      float cy = link.y + link.height * 0.5f;
      holePositions.push_back({
          (cx / texW - 0.5f) * fieldWidth,
          (0.5f - cy / texH) * fieldDepth
      });
    }
  }

  const bool useTutorialPreset =
      m_tutorialMode && scenes::TutorialCourseLayout::IsPresetPage(pageTitle);

  // ラムダにコピーして非同期実行（thisへの参照を持たない）
  m_terrainFuture = std::async(
      std::launch::async,
      [seedText, holePositions, config, useTutorialPreset]() mutable {
          if (useTutorialPreset) {
              return TerrainGenerator::GenerateTutorialTerrain(config, holePositions);
          }
          return TerrainGenerator::GenerateTerrain(seedText, holePositions, config);
      });

  m_buildPhase = BuildPhase::TerrainGenAsync;
  LOG_INFO("WikiTerrain", "BeginBuildField: async terrain gen started ({}x{})",
           m_buildResX, m_buildResZ);
}

/**
 * @brief 地形構築を1ステップ進めます。
 * @return 完了したら true
*/
bool WikiTerrainSystem::StepBuildField(core::GameContext &ctx)
{
  PROFILE_SCOPE("StepBuildField");
  switch (m_buildPhase) {

  // 非同期待ち
  case BuildPhase::TerrainGenAsync: {
    PROFILE_SCOPE("StepBuildField.TerrainGenAsync");
    auto status = m_terrainFuture.wait_for(std::chrono::milliseconds(0));
    if (status != std::future_status::ready) {
      return false; // まだ完成していない
    }
    m_terrainData = std::make_shared<TerrainData>(m_terrainFuture.get());
    LOG_INFO("WikiTerrain", "StepBuildField: terrain data ready");

    // 山並みの生成はページによって数百msかかるため別スレッドで行う。
    // 地形データは生成後に書き換えられないので、完成後は共有して読める。
    // 注意: Profilerはスレッドセーフではないのでワーカー内で計測しないこと。
    {
      const uint32_t backdropSeed = PrepareBackdrop(m_buildPageTitle);
      std::shared_ptr<const TerrainData> terrainData = m_terrainData;
      m_backdropFuture = std::async(
          std::launch::async, [terrainData, backdropSeed]() {
            return BuildTerrainBackdrop(*terrainData, backdropSeed);
          });
    }

    m_buildPhase   = BuildPhase::CreatePhysics;
    m_buildProgress = 0.10f;
    return false;
  }

  // 物理エンティティの作成
  case BuildPhase::CreatePhysics: {
    PROFILE_SCOPE("StepBuildField.CreatePhysics");
    using namespace game::components;

    auto e = ctx.world.CreateEntity();
    auto &transform = ctx.world.Add<Transform>(e);
    transform.position = {0.0f, 0.0f, 0.0f};

    auto &rb = ctx.world.Add<RigidBody>(e);
    rb.isStatic      = true;
    rb.restitution   = m_terrainData->config.restitution;
    rb.rollingFriction = m_terrainData->config.friction;

    auto &tc = ctx.world.Add<TerrainCollider>(e);
    tc.data = m_terrainData;

    m_floorEntity = e;
    m_entities.push_back(e);
    ctx.world.Add<TerrainObject>(e);

    m_buildPhase = BuildPhase::LoadTerrainAlbedo;
    m_buildProgress = 0.11f;
    LOG_INFO("WikiTerrain", "StepBuildField: physics entity created");
    return false;
  }

  case BuildPhase::LoadTerrainAlbedo: {
    PROFILE_SCOPE("StepBuildField.LoadTerrainAlbedo");
    m_buildAlbedoSRV =
        ctx.resource.LoadTextureArraySRV("TerrainAlbedoArray",
                                         TerrainAlbedoTexturePaths());
    m_buildPhase = BuildPhase::LoadTerrainNormal;
    m_buildProgress = 0.12f;
    return false;
  }

  case BuildPhase::LoadTerrainNormal: {
    PROFILE_SCOPE("StepBuildField.LoadTerrainNormal");
    m_buildNormalSRV =
        ctx.resource.LoadTextureArraySRV("TerrainNormalArray",
                                         TerrainNormalTexturePaths());
    m_buildPhase = BuildPhase::LoadTerrainShader;
    m_buildProgress = 0.13f;
    return false;
  }

  case BuildPhase::LoadTerrainShader: {
    PROFILE_SCOPE("StepBuildField.LoadTerrainShader");
    m_buildTerrainShader = ctx.resource.LoadShader(
        "Terrain", L"Assets/shaders/TerrainVS.hlsl", L"Assets/shaders/TerrainPS.hlsl");
    m_buildPhase = BuildPhase::LoadBasicShader;
    m_buildProgress = 0.14f;
    return false;
  }

  case BuildPhase::LoadBasicShader: {
    PROFILE_SCOPE("StepBuildField.LoadBasicShader");
    m_buildBasicShader = ctx.resource.LoadShader(
        "Basic", L"Assets/shaders/BasicVS.hlsl", L"Assets/shaders/BasicPS.hlsl");

    m_buildTileIndex = 0;
    m_tileMeshCaches.clear();
    m_buildPhase   = BuildPhase::CreateTileMesh;
    m_buildProgress = 0.15f;
    return false;
  }

  // ビジュアルメッシュの生成
  case BuildPhase::CreateTileMesh: {
    PROFILE_SCOPE("StepBuildField.CreateTileMesh");
    if (m_buildTileIndex >= m_buildTiles.size()) {
      // 全タイル処理完了 → オーバーレイへ
      m_buildTileIndex = 0;
      m_buildPhase   = BuildPhase::CreateTileOverlay;
      m_buildProgress = 0.60f;
      return false;
    }

    const auto &tile = m_buildTiles[m_buildTileIndex];
    if (!tile.srv) {
      ++m_buildTileIndex;
      return false;
    }

    const int   resX      = m_buildResX;
    const int   totalResZ = m_buildResZ;
    const float fieldW    = m_buildFieldWidth;
    const float fieldD    = m_buildFieldDepth;
    const float totalH    = (float)m_buildTexHeight;

    float vStart = tile.offsetY / totalH;
    float vEnd   = (tile.offsetY + (float)tile.height) / totalH;

    int tileResZ = (std::max)(2, (int)(totalResZ * (tile.height / totalH)));

    std::vector<graphics::Vertex> vertices;
    std::vector<uint32_t>         indices;
    vertices.reserve(resX * tileResZ);
    indices.reserve((resX - 1) * (tileResZ - 1) * 6);

    for (int z = 0; z < tileResZ; ++z) {
      float vLocal  = (float)z / (tileResZ - 1);
      float vGlobal = vStart + vLocal * (vEnd - vStart);
      float worldZ  = fieldD * (0.5f - vGlobal);

      for (int x = 0; x < resX; ++x) {
        float u      = (float)x / (resX - 1);
        float worldX = fieldW * (u - 0.5f);
        float h      = GetHeight(worldX, worldZ);

        float hL = GetHeight(worldX - 0.1f, worldZ);
        float hR = GetHeight(worldX + 0.1f, worldZ);
        float hD = GetHeight(worldX, worldZ - 0.1f);
        float hU = GetHeight(worldX, worldZ + 0.1f);
        DirectX::XMVECTOR n = DirectX::XMVectorSet(hL - hR, 0.2f, hD - hU, 0.0f);
        n = DirectX::XMVector3Normalize(n);
        DirectX::XMFLOAT3 normal;
        DirectX::XMStoreFloat3(&normal, n);

        float gridU = worldX / fieldW + 0.5f;
        float gridV = 0.5f - worldZ / fieldD;
        int gx = (std::clamp)(static_cast<int>(gridU * (resX - 1) + 0.5f), 0, resX - 1);
        int gz = (std::clamp)(static_cast<int>(gridV * (totalResZ - 1) + 0.5f), 0, totalResZ - 1);
        uint8_t mat = m_terrainData->materialMap[gz * resX + gx];

        float matAlpha = (static_cast<float>(mat) + 0.5f) / 255.0f;
        XMFLOAT3 visualColor =
            TerrainLayoutRules::SampleVisualMaterialColor(
                *m_terrainData, gridU, gridV);
        DirectX::XMFLOAT4 vcolor = {visualColor.x, visualColor.y,
                                    visualColor.z, matAlpha};

        graphics::Vertex vert;
        vert.position = {worldX, h, worldZ};
        vert.normal   = normal;
        vert.texCoord = {u * (fieldW / 2.0f), vGlobal * (fieldD / 2.0f)};
        vert.color    = vcolor;
        vertices.push_back(vert);
      }
    }

    for (int z = 0; z < tileResZ - 1; ++z) {
      for (int x = 0; x < resX - 1; ++x) {
        uint32_t i0 = z * resX + x;
        uint32_t i1 = z * resX + (x + 1);
        uint32_t i2 = (z + 1) * resX + x;
        uint32_t i3 = (z + 1) * resX + (x + 1);
        indices.insert(indices.end(), {i0, i1, i2, i2, i1, i3});
      }
    }

    graphics::ComputeTangents(vertices, indices);

    auto handle = ctx.resource.CreateDynamicMesh(
        "TerrainTile_" + std::to_string(tile.offsetY), vertices, indices);

    auto e = ctx.world.CreateEntity();
    auto &transform = ctx.world.Add<game::components::Transform>(e);
    transform.position = {0.0f, 0.0f, 0.0f};

    auto &mr     = ctx.world.Add<game::components::MeshRenderer>(e);
    mr.mesh      = handle;
    mr.shader    = m_buildTerrainShader;
    mr.color     = {1.0f, 1.0f, 1.0f, 1.0f};
    mr.textureSRV   = m_buildAlbedoSRV;
    mr.hasTexture   = static_cast<bool>(m_buildAlbedoSRV);
    mr.normalMapSRV = m_buildNormalSRV;
    mr.hasNormalMap = static_cast<bool>(m_buildNormalSRV);
    mr.isTransparent = false;
    mr.customFlags   = {2.0f, 0.0f, 0.0f, 0.0f};
    mr.minimapMode   = game::components::MinimapRenderMode::VertexColor;
    // 記事は地形の描画で一緒に重ねる（オーバーレイのメッシュはミニマップ専用）
    mr.articleOverlaySRV = tile.srv;
    mr.articleOverlayUv =
        TerrainLayoutRules::ComputeArticleOverlayUv(fieldW, fieldD, vStart, vEnd);
    mr.terrainBoundsXZ = {-fieldW * 0.5f, fieldD * (0.5f - vEnd),
                          fieldW * 0.5f, fieldD * (0.5f - vStart)};

    // ミニマップ専用の間引き済みメッシュ（本描画用のフル解像度メッシュとは別物）
    {
      std::vector<uint32_t> minimapIndices;
      std::vector<graphics::Vertex> minimapVerts =
          TerrainLayoutRules::BuildMinimapTerrainGrid(
              vertices, resX, tileResZ, minimapIndices);
      auto minimapHandle = ctx.resource.CreateDynamicMesh(
          "TerrainTileMinimap_" + std::to_string(tile.offsetY), minimapVerts,
          minimapIndices);
      mr.minimapMesh = minimapHandle;
    }

    m_entities.push_back(e);
    ctx.world.Add<game::components::TerrainObject>(e);

    // Overlay用にキャッシュ保存
    TileMeshCache cache;
    cache.vertices  = vertices;
    cache.indices   = indices;
    cache.resX      = resX;
    cache.tileResZ  = tileResZ;
    cache.vStart    = vStart;
    cache.vEnd      = vEnd;
    cache.maxHeight = TerrainLayoutRules::ComputeMaxVertexHeight(vertices);
    m_tileMeshCaches.push_back(std::move(cache));

    float tileProgress = (float)(m_buildTileIndex + 1) / (float)(std::max<size_t>(1, m_buildTiles.size()));
    m_buildProgress = 0.15f + 0.45f * tileProgress;
    ++m_buildTileIndex;
    return false;
  }

  // オーバーレイの生成
  case BuildPhase::CreateTileOverlay: {
    PROFILE_SCOPE("StepBuildField.CreateTileOverlay");
    if (m_buildTileIndex >= m_buildTiles.size()) {
      m_buildPhase   = BuildPhase::CreateWalls;
      m_buildProgress = 0.90f;
      return false;
    }
    if (m_buildTileIndex >= m_tileMeshCaches.size()) {
      ++m_buildTileIndex;
      return false;
    }

    const auto &tile  = m_buildTiles[m_buildTileIndex];
    const auto &cache = m_tileMeshCaches[m_buildTileIndex];

    if (!tile.srv) {
      ++m_buildTileIndex;
      return false;
    }

    const int resX = cache.resX;
    int tileResZ   = cache.tileResZ;
    std::vector<graphics::Vertex> ov = cache.vertices;
    for (size_t i = 0; i < ov.size(); ++i) {
      ov[i].position.y += game::physics::kTerrainVisualSurfaceOffset;
      ov[i].color = {1.0f, 1.0f, 1.0f, 1.0f};
      float u      = (float)(i % resX) / (resX - 1);
      int   zIdx   = (int)(i / resX);
      float vLocal = (float)zIdx / (tileResZ - 1);
      ov[i].texCoord = {u, vLocal};
    }

    auto ovHandle = ctx.resource.CreateDynamicMesh(
        "TerrainTileOverlay_" + std::to_string(tile.offsetY), ov, cache.indices);

    auto ovE = ctx.world.CreateEntity();
    auto &ovT = ctx.world.Add<game::components::Transform>(ovE);
    ovT.position = {0.0f, 0.0f, 0.0f};

    auto &ovMr     = ctx.world.Add<game::components::MeshRenderer>(ovE);
    ovMr.mesh      = ovHandle;
    ovMr.shader    = m_buildBasicShader;
    ovMr.color     = {1.0f, 1.0f, 1.0f, 1.0f};
    ovMr.textureSRV  = tile.srv;
    ovMr.hasTexture  = true;
    ovMr.isTransparent = true;
    ovMr.blendMode   = game::components::BlendMode::Multiply;
    ovMr.clipsGolfCupOpening = true;
    ovMr.customFlags = {1.0f, 0.0f, 1.0f, 0.0f};
    ovMr.minimapMode = game::components::MinimapRenderMode::Textured;
    // 本描画では地形シェーダーが記事を重ねるので、ここはミニマップ専用
    ovMr.drawInMainPass = false;

    // ミニマップ専用の平面2三角形メッシュ（本描画用の地形追従メッシュとは別物）
    {
      const float zTop = m_buildFieldDepth * (0.5f - cache.vStart);
      const float zBottom = m_buildFieldDepth * (0.5f - cache.vEnd);
      const float flatY = game::physics::ToVisualSurfaceHeight(cache.maxHeight);
      std::vector<uint32_t> minimapOvIndices;
      std::vector<graphics::Vertex> minimapOvVerts =
          TerrainLayoutRules::BuildMinimapOverlayQuad(
          m_buildFieldWidth, zTop, zBottom, flatY, minimapOvIndices);
      auto minimapOvHandle = ctx.resource.CreateDynamicMesh(
          "TerrainTileOverlayMinimap_" + std::to_string(tile.offsetY),
          minimapOvVerts, minimapOvIndices);
      ovMr.minimapMesh = minimapOvHandle;
    }

    m_entities.push_back(ovE);
    ctx.world.Add<game::components::TerrainObject>(ovE);

    float ovProgress = (float)(m_buildTileIndex + 1) / (float)(std::max<size_t>(1, m_buildTiles.size()));
    m_buildProgress = 0.60f + 0.30f * ovProgress;
    ++m_buildTileIndex;
    return false;
  }

  // 壁の生成
  case BuildPhase::CreateWalls: {
    PROFILE_SCOPE("StepBuildField.CreateWalls");
    CreateWalls(ctx, m_buildFieldWidth, m_buildFieldDepth);
    m_buildPhase   = BuildPhase::CreateBackdrop;
    m_buildProgress = 0.92f;
    return false;
  }

  // 山並みと空の地球儀の生成
  case BuildPhase::CreateBackdrop: {
    PROFILE_SCOPE("StepBuildField.CreateBackdrop");
    if (m_backdropFuture.valid()) {
      if (m_backdropFuture.wait_for(std::chrono::milliseconds(0)) !=
          std::future_status::ready) {
        return false; // まだ完成していない
      }
      CreateBackdropMeshes(ctx, m_backdropFuture.get());
    }
    CreateSkyGlobes(ctx, m_buildPageTitle);
    m_buildPhase   = BuildPhase::CreateDecorations;
    m_buildProgress = 0.94f;
    return false;
  }

  // 装飾の生成
  case BuildPhase::CreateDecorations: {
    PROFILE_SCOPE("StepBuildField.CreateDecorations");
    CreateDecorations(ctx, m_buildFieldWidth, m_buildFieldDepth, m_biome);
    m_buildPhase   = BuildPhase::CreateSurfaceGrass;
    m_buildProgress = 0.96f;
    return false;
  }

  case BuildPhase::CreateSurfaceGrass: {
    PROFILE_SCOPE("StepBuildField.CreateSurfaceGrass");
    CreateSurfaceGrass(ctx);
    m_buildPhase   = BuildPhase::Done;
    m_buildProgress = 1.0f;
    m_tileMeshCaches.clear(); // メモリ解放
    LOG_INFO("WikiTerrain", "StepBuildField: complete (tiles={}, entities={})",
             m_buildTiles.size(), m_entities.size());
    return true;
  }

  case BuildPhase::Done:
    return true;

  default:
    return true;
  }
}


} // namespace game::systems

