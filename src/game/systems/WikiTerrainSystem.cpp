/**
 * @file WikiTerrainSystem.cpp
 * @brief Wiki地形生成システム実装
*/

#include "WikiTerrainSystem.h"
#include "TerrainMaterialAssets.h"
#include "HtmlTerrainRegions.h"
#include "../utils/GameplayPhysicsConstants.h"
#include "../../core/DisplaySettings.h"
#include "../../core/Logger.h"
#include "../../core/StringUtils.h"
#include "../../ecs/World.h"
#include "../../resources/ResourceManager.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Camera.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "../scenes/TutorialCourseLayout.h"
#include "TerrainGenerator.h"
#include "TerrainLayoutRules.h"
#include "GlobeModel.h"
#include "SkyGlobeLayout.h"
#include "TerrainBackdrop.h"
#include "TerrainObstacleLayout.h"
#include "WikiClient.h"
#include "core/Profiler.h"
#include <DirectXMath.h>
#include "../../graphics/TangentGenerator.h"
#include <algorithm> // 最大値計算用
#include <cfloat>    // FLT_MAX
#include <cmath>     // std::lround
#include <random>    // 乱数生成用

namespace game::systems {

using namespace DirectX;
using namespace game::components;

/**
 * @brief 現在生成されている地形データを全削除します。
*/
void WikiTerrainSystem::Clear(ecs::World &world, resources::ResourceManager &resource) {
  // 非同期タスクが走っていれば待つ（デストラクタ前の安全確保）
  if (m_terrainFuture.valid()) {
    m_terrainFuture.get();
  }
  if (m_backdropFuture.valid()) {
    m_backdropFuture.get();
  }
  m_buildPhase   = BuildPhase::Idle;
  m_buildProgress = 0.0f;
  m_tileMeshCaches.clear();
  m_buildTileIndex = 0;
  m_buildTiles.clear();
  m_buildLinks.clear();
  ClearSurfaceGrass(world);

  for (auto e : m_entities) {
    if (world.IsAlive(e)) {
      world.DestroyEntity(e);
    }
  }
  m_entities.clear();
  m_floorEntity = 0xFFFFFFFF;
  m_hasBackdrop = false;
  m_skyGlobes.clear();
}

/**
 * @brief フィールドを再構築します（同期版）。
*/
void WikiTerrainSystem::BuildField(ecs::World &world, resources::ResourceManager &resource,
                                   const std::string &pageTitle,
                                   const graphics::WikiTextureResult &result,
                                   float fieldWidth, float fieldDepth,
                                   const std::vector<std::string> &pageCategories) {
  Clear(world, resource);

  LOG_INFO("WikiTerrain", "Building field {}x{} with {} tiles", fieldWidth,
           fieldDepth, (int)result.tiles.size());

  CreateFloor(world, resource, result, fieldWidth, fieldDepth, pageTitle, pageCategories);
  CreateWalls(world, resource, fieldWidth, fieldDepth);
  CreateBackdrop(world, resource, pageTitle);
  CreateSkyGlobes(world, resource, pageTitle);
  CreateDecorations(world, resource, fieldWidth, fieldDepth, m_biome);
  CreateSurfaceGrass(world);
}

/**
 * @brief 床オブジェクトを生成します。
*/
void WikiTerrainSystem::CreateFloor(ecs::World &world, resources::ResourceManager &resource,
                                    const graphics::WikiTextureResult &result,
                                    float width, float depth,
                                    const std::string &pageTitle,
                                    const std::vector<std::string> &pageCategories) {
  // 非同期生成経路と同じセル間隔・上限を使用する。
  const TerrainResolution terrainResolution =
      TerrainLayoutRules::CalculateResolution(width, depth);
  const int resX = terrainResolution.x;
  const int resZ = terrainResolution.z;

  TerrainConfig config;
  config.htmlCourse = result.layoutWidth > 0;
  config.htmlRegions = HtmlRegions(result);
  config.worldWidth = width;
  config.worldDepth = depth;
  config.resolutionX = resX;
  config.resolutionZ = resZ;
  config.heightScale = 1.5f;

  // バイオーム決定
  const Biome biome = TerrainLayoutRules::DetermineBiome(pageCategories, pageTitle);

  // configにバイオーム設定を反映
  config.biome = biome;

  XMFLOAT4 terrainColor = {1.0f, 1.0f, 1.0f, 1.0f};

  // 物理パラメータの統一 (環境によらず一定)
  config.friction = 0.5f;    // 標準的な芝の摩擦
  config.generateExtension = true; // コース外の延長地形も同じ規則で作る
  config.restitution = 0.3f; // 標準的な反発係数

  switch (biome) {
  case Biome::Grassland: // 草原 - 標準的なゴルフ場
    terrainColor = {0.4f, 0.8f, 0.4f, 1.0f};
    break;
  case Biome::Desert: // 砂漠 - 大きな砂丘
    config.heightScale = 2.5f;
    terrainColor = {0.9f, 0.8f, 0.5f, 1.0f};
    break;
  case Biome::Ice: // 氷原 - なだらかで広い
    config.heightScale = 1.0f;
    terrainColor = {0.8f, 0.9f, 1.0f, 1.0f};
    break;
  case Biome::Rock: // 岩場 - 急峻で複雑
    config.heightScale = 3.0f;
    terrainColor = {0.6f, 0.5f, 0.5f, 1.0f};
    break;
  }

  // バイオームID保存
  m_biome = biome;

  // 地形用テクスチャ配列のロード
  auto terrainAlbedoSRV =
      resource.LoadTextureArraySRV("TerrainAlbedoArray",
                                       TerrainAlbedoTexturePaths());
  auto terrainNormalSRV =
      resource.LoadTextureArraySRV("TerrainNormalArray",
                                       TerrainNormalTexturePaths());
  auto terrainShader = resource.LoadShader(
      "Terrain", L"Assets/shaders/TerrainVS.hlsl", L"Assets/shaders/TerrainPS.hlsl");

  std::string seedText = pageTitle;

  // リンクのワールド座標を計算
  std::vector<DirectX::XMFLOAT2> holePositions;
  float texW = (float)result.width;
  float texH = (float)result.height;

  for (const auto &link : result.links) {
    float texCenterX = link.x + link.width * 0.5f;
    float texCenterY = link.y + link.height * 0.5f;
    float worldX = (texCenterX / texW - 0.5f) * width;
    float worldZ = (0.5f - texCenterY / texH) * depth;
    holePositions.push_back({worldX, worldZ});
  }

  // 地形データの生成
  if (m_tutorialMode && scenes::TutorialCourseLayout::IsPresetPage(pageTitle)) {
    m_terrainData = std::make_shared<TerrainData>(
        TerrainGenerator::GenerateTutorialTerrain(config, holePositions));
  } else {
    m_terrainData = std::make_shared<TerrainData>(
        TerrainGenerator::GenerateTerrain(seedText, holePositions, config));
  }

  // 物理エンティティの作成
  {
    auto e = world.CreateEntity();
    auto &transform = world.Add<Transform>(e);
    transform.position = {0.0f, 0.0f, 0.0f};

    auto &rb = world.Add<RigidBody>(e);
    rb.isStatic = true;
    rb.restitution = config.restitution;
    rb.rollingFriction = config.friction;

    auto &tc = world.Add<TerrainCollider>(e);
    tc.data = m_terrainData;

    m_floorEntity = e;
    m_entities.push_back(e);
    world.Add<TerrainObject>(e);
  }

  // 各タイルのメッシュとエンティティ生成
  std::vector<graphics::WikiTextureResult::Tile> tilesToProcess;
  // グラフィックス名前空間で定義されたタイル型を使用してテクスチャ結果を取得

  if (result.tiles.empty()) {
    graphics::WikiTextureResult::Tile legacyTile;
    legacyTile.texture = result.texture;
    legacyTile.srv = result.srv;
    legacyTile.width = result.width;
    legacyTile.height = result.height;
    legacyTile.offsetY = 0.0f;
    tilesToProcess.push_back(legacyTile);
  } else {
    tilesToProcess = result.tiles;
  }

  for (const auto &tile : tilesToProcess) {
    if (!tile.srv)
      continue;

    float vStart = tile.offsetY / (float)result.height;
    float vEnd = (tile.offsetY + (float)tile.height) / (float)result.height;

    float zTop = depth * (0.5f - vStart);
    float zBottom = depth * (0.5f - vEnd);
    float tileDepth = zTop - zBottom;
    float zCenter = (zTop + zBottom) * 0.5f;

    int tileResZ =
        (std::max)(2, (int)(resZ * (tile.height / (float)result.height)));
    std::vector<graphics::Vertex> vertices;
    std::vector<uint32_t> indices;

    for (int z = 0; z < tileResZ; ++z) {
      float vLocal = (float)z / (tileResZ - 1); // 0..1 (Tile内UV)
      float vGlobal = vStart + vLocal * (vEnd - vStart);
      float worldZ = depth * (0.5f - vGlobal);

      for (int x = 0; x < resX; ++x) {
        float u = (float)x / (resX - 1);
        float worldX = width * (u - 0.5f);

        float h = GetHeight(worldX, worldZ);

        float hL = GetHeight(worldX - 0.1f, worldZ);
        float hR = GetHeight(worldX + 0.1f, worldZ);
        float hD = GetHeight(worldX, worldZ - 0.1f);
        float hU = GetHeight(worldX, worldZ + 0.1f);
        XMVECTOR n = XMVectorSet(hL - hR, 0.2f, hD - hU, 0.0f);
        n = XMVector3Normalize(n);
        XMFLOAT3 normal;
        XMStoreFloat3(&normal, n);

        // マテリアルマップから頂点カラー決定
        float gridU = worldX / width + 0.5f;
        float gridV = 0.5f - worldZ / depth;
        int gx = (std::clamp)(static_cast<int>(gridU * (resX - 1) + 0.5f), 0,
                              resX - 1);
        int gz = (std::clamp)(static_cast<int>(gridV * (resZ - 1) + 0.5f), 0,
                              resZ - 1);
        uint8_t mat = m_terrainData->materialMap[gz * resX + gx];

        // アルファにはマテリアルID(0-7)を入れる。精度誤差を防ぐため中央値を狙う。
        float matAlpha = (static_cast<float>(mat) + 0.5f) / 255.0f;
        XMFLOAT3 visualColor =
            TerrainLayoutRules::SampleVisualMaterialColor(
                *m_terrainData, gridU, gridV);
        XMFLOAT4 vcolor = {visualColor.x, visualColor.y, visualColor.z,
                           matAlpha};

        graphics::Vertex vert;
        vert.position = {worldX, h, worldZ};
        vert.normal = normal;
        vert.texCoord = {u * (width / 2.0f), vGlobal * (depth / 2.0f)}; // テクスチャリピート
        vert.color = vcolor;

        vertices.push_back(vert);
      }
    }

    for (int z = 0; z < tileResZ - 1; ++z) {
      for (int x = 0; x < resX - 1; ++x) {
        uint32_t i0 = z * resX + x;
        uint32_t i1 = z * resX + (x + 1);
        uint32_t i2 = (z + 1) * resX + x;
        uint32_t i3 = (z + 1) * resX + (x + 1);

        indices.push_back(i0);
        indices.push_back(i1);
        indices.push_back(i2);
        indices.push_back(i2);
        indices.push_back(i1);
        indices.push_back(i3);
      }
    }

    // 接線生成 (Normal Map用)
    graphics::ComputeTangents(vertices, indices);

    resources::MeshHandle handle = resource.CreateDynamicMesh(
        "TerrainTile_" + std::to_string(tile.offsetY), vertices, indices);

    auto e = world.CreateEntity();
    Transform &transform = world.Add<Transform>(e);
    transform.position = {0.0f, 0.0f, 0.0f};

    MeshRenderer &meshRenderer = world.Add<MeshRenderer>(e);
    meshRenderer.mesh = handle;
    meshRenderer.shader = terrainShader;
    meshRenderer.color = {1.0f, 1.0f, 1.0f, 1.0f};
    meshRenderer.textureSRV = terrainAlbedoSRV;
    meshRenderer.hasTexture = static_cast<bool>(terrainAlbedoSRV);
    meshRenderer.normalMapSRV = terrainNormalSRV;
    meshRenderer.hasNormalMap = static_cast<bool>(terrainNormalSRV);
    meshRenderer.isTransparent = false;
    meshRenderer.customFlags = {2.0f, 0.0f, 0.0f, 0.0f}; // x:UVスケール、y:未使用
    meshRenderer.minimapMode = MinimapRenderMode::VertexColor;
    // 記事は地形の描画で一緒に重ねる（オーバーレイのメッシュはミニマップ専用）
    meshRenderer.articleOverlaySRV = tile.srv;
    meshRenderer.articleOverlayUv =
        TerrainLayoutRules::ComputeArticleOverlayUv(width, depth, vStart, vEnd);
    meshRenderer.terrainBoundsXZ = {-width * 0.5f, zBottom, width * 0.5f, zTop};

    // ミニマップ専用の間引き済みメッシュ（本描画用のフル解像度メッシュとは別物）
    float tileMaxHeight = 0.0f;
    {
      std::vector<uint32_t> minimapIndices;
      std::vector<graphics::Vertex> minimapVerts =
          TerrainLayoutRules::BuildMinimapTerrainGrid(
              vertices, resX, tileResZ, minimapIndices);
      resources::MeshHandle minimapHandle = resource.CreateDynamicMesh(
          "TerrainTileMinimap_" + std::to_string(tile.offsetY), minimapVerts,
          minimapIndices);
      meshRenderer.minimapMesh = minimapHandle;
      tileMaxHeight = TerrainLayoutRules::ComputeMaxVertexHeight(vertices);
    }

    m_entities.push_back(e);
    world.Add<TerrainObject>(e);

    // オーバーレイの生成
    std::vector<graphics::Vertex> overlayVertices = vertices;
    for (size_t i = 0; i < overlayVertices.size(); ++i) {
      overlayVertices[i].position.y +=
          game::physics::kTerrainVisualSurfaceOffset;
      overlayVertices[i].color = {1.0f, 1.0f, 1.0f, 1.0f};

      // オーバーレイのUVは元の 0..1 に戻す
      float u = (float)(i % resX) / (resX - 1);
      int zIdx = (int)(i / resX);
      float vLocal = (float)zIdx / (tileResZ - 1);
      overlayVertices[i].texCoord = {u, vLocal};
    }

    resources::MeshHandle overlayHandle = resource.CreateDynamicMesh(
        "TerrainTileOverlay_" + std::to_string(tile.offsetY), overlayVertices,
        indices);

    auto overlayEntity = world.CreateEntity();
    Transform &overlayTransform = world.Add<Transform>(overlayEntity);
    overlayTransform.position = {0.0f, 0.0f, 0.0f};

    MeshRenderer &overlayRenderer = world.Add<MeshRenderer>(overlayEntity);
    overlayRenderer.mesh = overlayHandle;
    overlayRenderer.shader =
        resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                L"Assets/shaders/BasicPS.hlsl");
    overlayRenderer.color = {1.0f, 1.0f, 1.0f, 1.0f}; // 乗算描画時はアルファ1.0
    overlayRenderer.textureSRV = tile.srv;
    overlayRenderer.hasTexture = true;
    overlayRenderer.isTransparent = true;
    overlayRenderer.blendMode = BlendMode::Multiply;
    overlayRenderer.clipsGolfCupOpening = true;
    overlayRenderer.customFlags = {1.0f, 0.0f, 1.0f, 0.0f}; // readabilityMode=0 (乗算で対応)
    overlayRenderer.minimapMode = MinimapRenderMode::Textured;
    // 本描画では地形シェーダーが記事を重ねるので、ここはミニマップ専用
    overlayRenderer.drawInMainPass = false;

    // ミニマップ専用の平面2三角形メッシュ（本描画用の地形追従メッシュとは別物）
    {
      const float flatY = game::physics::ToVisualSurfaceHeight(tileMaxHeight);
      std::vector<uint32_t> minimapOvIndices;
      std::vector<graphics::Vertex> minimapOvVerts =
          TerrainLayoutRules::BuildMinimapOverlayQuad(
          width, zTop, zBottom, flatY, minimapOvIndices);
      resources::MeshHandle minimapOvHandle = resource.CreateDynamicMesh(
          "TerrainTileOverlayMinimap_" + std::to_string(tile.offsetY),
          minimapOvVerts, minimapOvIndices);
      overlayRenderer.minimapMesh = minimapOvHandle;
    }

    m_entities.push_back(overlayEntity);
    world.Add<TerrainObject>(overlayEntity);
  }
}

/**
 * @brief 延長地形（山並み）も含めた見た目上の地面の高さを返します。
*/
float WikiTerrainSystem::GetSceneryHeight(float x, float z) const {
  if (!m_terrainData) {
    return 0.0f;
  }
  const float halfW = m_terrainData->config.worldWidth * 0.5f;
  const float halfD = m_terrainData->config.worldDepth * 0.5f;
  const bool insideCourse = std::abs(x) <= halfW && std::abs(z) <= halfD;
  if (insideCourse || !m_hasBackdrop) {
    return GetHeight(std::clamp(x, -halfW, halfW), std::clamp(z, -halfD, halfD));
  }
  return SampleTerrainBackdrop(*m_terrainData, x, z, m_backdropSeed).height;
}

/**
 * @brief コース外側に見た目専用の山並みを生成します。
 * @details 物理は持たない。外周の壁の外にあるのでボールは届かない。
*/
void WikiTerrainSystem::CreateBackdrop(ecs::World &world, resources::ResourceManager &resource,
                                       const std::string &pageTitle) {
  if (!m_terrainData) {
    return;
  }
  const uint32_t seed = PrepareBackdrop(pageTitle);
  CreateBackdropMeshes(world, resource, BuildTerrainBackdrop(*m_terrainData, seed));
}

uint32_t WikiTerrainSystem::PrepareBackdrop(const std::string &pageTitle) {
  const uint32_t seed =
      static_cast<uint32_t>(std::hash<std::string>{}(pageTitle + "#backdrop"));
  m_backdropSeed = seed;
  m_hasBackdrop = true;
  return seed;
}

void WikiTerrainSystem::CreateBackdropMeshes(
    ecs::World &world, resources::ResourceManager &resource, const std::vector<TerrainBackdropChunk> &chunks) {
  PROFILE_SECTIONS(sections);
  PROFILE_SECTION(sections, "Backdrop.LoadMaterials");
  const auto shader = resource.LoadShader(
      "Terrain", L"Assets/shaders/TerrainVS.hlsl", L"Assets/shaders/TerrainPS.hlsl");
  const auto albedo = resource.LoadTextureArraySRV("TerrainAlbedoArray",
                                                       TerrainAlbedoTexturePaths());
  const auto normal = resource.LoadTextureArraySRV("TerrainNormalArray",
                                                       TerrainNormalTexturePaths());
  PROFILE_SECTION(sections, "Backdrop.CreateMeshes");
  for (size_t i = 0; i < chunks.size(); ++i) {
    auto handle = resource.CreateDynamicMesh(
        "TerrainBackdrop_" + std::to_string(i), chunks[i].vertices,
        chunks[i].indices);
    auto e = world.CreateEntity();
    world.Add<Transform>(e).position = {0.0f, 0.0f, 0.0f};
    auto &mr = world.Add<MeshRenderer>(e);
    mr.mesh = handle;
    mr.shader = shader;
    mr.textureSRV = albedo;
    mr.hasTexture = static_cast<bool>(albedo);
    mr.normalMapSRV = normal;
    mr.hasNormalMap = static_cast<bool>(normal);
    mr.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    // XZ 範囲（カップに掛からない山並みは、深度パスでくり抜き処理を省く）
    if (!chunks[i].vertices.empty()) {
      XMFLOAT4 bounds = {FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
      for (const auto &v : chunks[i].vertices) {
        bounds.x = (std::min)(bounds.x, v.position.x);
        bounds.y = (std::min)(bounds.y, v.position.z);
        bounds.z = (std::max)(bounds.z, v.position.x);
        bounds.w = (std::max)(bounds.w, v.position.z);
      }
      mr.terrainBoundsXZ = bounds;
    }
    m_entities.push_back(e);
    world.Add<TerrainObject>(e);
  }
}

/**
 * @brief 空に パズル地球儀をランダムに浮かべます。
 * @details タイトル画面・ロード画面と同じモデルを使う。物理は持たない。
*/
void WikiTerrainSystem::CreateSkyGlobes(ecs::World &world, resources::ResourceManager &resource,
                                        const std::string &pageTitle) {
  m_skyGlobes.clear();
  if (!m_terrainData) {
    return;
  }
  const uint32_t seed =
      static_cast<uint32_t>(std::hash<std::string>{}(pageTitle + "#skyglobes"));
  PROFILE_SECTIONS(sections);
  PROFILE_SECTION(sections, "SkyGlobes.Layout");
  const auto layout = BuildSkyGlobeLayout(
      m_terrainData->config.worldWidth, m_terrainData->config.worldDepth, seed,
      [this](float x, float z) { return GetSceneryHeight(x, z); });
  // LOD0 はタイトル画面と同じモデル。遠いものだけ軽いモデルに切り替える。
  // プレイ中の切り替えで止まらないよう、全 LOD を先に読み込んでおく。
  PROFILE_SECTION(sections, "SkyGlobes.LoadModels");
  for (const char *path : kGlobeLodModels) {
    resource.LoadMesh(path);
    resource.LoadModelTextures(path);
  }
  const auto shader = resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                              L"Assets/shaders/BasicPS.hlsl");
  PROFILE_SECTION(sections, "SkyGlobes.CreateEntities");
  m_skyGlobes.reserve(layout.size());
  for (const auto &placement : layout) {
    auto e = world.CreateEntity();
    auto &transform = world.Add<Transform>(e);
    transform.position = placement.position;
    transform.scale = {placement.scale, placement.scale, placement.scale};
    XMStoreFloat4(&transform.rotation,
                  XMQuaternionRotationRollPitchYaw(placement.tilt, placement.bobPhase, 0.0f));
    auto &mr = world.Add<MeshRenderer>(e);
    ApplyGlobeModel(mr, resource);
    mr.shader = shader;
    mr.color = {0.95f, 0.95f, 0.98f, 1.0f}; // タイトル画面の地球儀と同じ白
    mr.isVisible = true;
    // 大きな地球儀は遠くからも見えるよう、半径の分だけ描画距離を延ばす。
    mr.maxDrawDistance = 600.0f + placement.scale * kSkyGlobeModelRadius;
    mr.boundsScale = 1.0f;
    m_entities.push_back(e);

    SkyGlobe globe;
    globe.entity = e;
    globe.scale = placement.scale;
    globe.basePosition = placement.position;
    globe.tilt = placement.tilt;
    globe.spinSpeed = placement.spinSpeed;
    globe.bobPhase = placement.bobPhase;
    globe.bobHeight = placement.bobHeight;
    m_skyGlobes.push_back(globe);
  }
}

void WikiTerrainSystem::UpdateSkyGlobes(
    const ecs::EntitiesWith<const Transform, const Camera> &cameras,
    const ecs::EntitiesWith<Transform, MeshRenderer> &globes,
    const core::DisplaySettings *displaySettings,
    resources::ResourceManager &resource, float dt) {
  if (m_skyGlobes.empty()) {
    return;
  }
  m_skyGlobeTime += dt;

  // LOD はメインカメラからの距離で選ぶ。
  bool hasCamera = false;
  XMFLOAT3 cameraPosition = {0.0f, 0.0f, 0.0f};
  cameras.Each(
      [&](ecs::Entity, const Transform &cameraTransform, const Camera &camera) {
        if (camera.isMainCamera && !hasCamera) {
          cameraPosition = cameraTransform.position;
          hasCamera = true;
        }
      });

  // 画質プリセットで出し方を変える。設定画面で変えてもすぐ反映されるよう毎フレーム読む。
  core::GraphicsPreset preset = core::GraphicsPreset::High;
  if (displaySettings) {
    preset = displaySettings->GetEffectiveGraphicsPreset();
  }
  const SkyGlobeQuality quality = GetSkyGlobeQuality(preset);

  for (auto &globe : m_skyGlobes) {
    auto *transform = globes.Get<Transform>(globe.entity);
    if (!transform) {
      continue;
    }
    if (auto *renderer = globes.Get<MeshRenderer>(globe.entity)) {
      renderer->isVisible = quality.visible;
    }
    if (!quality.visible) {
      continue;
    }
    if (hasCamera || !quality.useDistanceLod) {
      const float dx = globe.basePosition.x - cameraPosition.x;
      const float dy = globe.basePosition.y - cameraPosition.y;
      const float dz = globe.basePosition.z - cameraPosition.z;
      const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
      const int distanceLod = SelectSkyGlobeLod(
          distance, globe.scale * kSkyGlobeModelRadius, globe.lod);
      const int lod = ApplySkyGlobeQualityToLod(quality, distanceLod);
      if (lod != globe.lod) {
        if (auto *renderer = globes.Get<MeshRenderer>(globe.entity)) {
          ApplyGlobeModel(*renderer, resource, lod);
        }
        globe.lod = lod;
      }
    }
    transform->position = globe.basePosition;
    transform->position.y +=
        std::sin(m_skyGlobeTime * 0.35f + globe.bobPhase) * globe.bobHeight;
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationRollPitchYaw(
                      globe.tilt, globe.bobPhase + m_skyGlobeTime * globe.spinSpeed,
                      0.0f));
  }
}

/**
 * @brief フィールド外周の壁オブジェクトを生成します。
*/
void WikiTerrainSystem::CreateWalls(ecs::World &world, resources::ResourceManager &resource, float width,
                                    float depth) {
  const auto walls = TerrainObstacleLayout::BuildWalls(width, depth);
  const auto createWall = [&](const WallLayout &layout) {
    auto e = world.CreateEntity();
    Transform &transform = world.Add<Transform>(e);
    transform.position = layout.position;
    transform.rotation = layout.rotation;
    transform.scale = layout.scale;

    auto &mr = world.Add<MeshRenderer>(e);
    mr.mesh = resource.LoadMesh("builtin/cube");
    mr.shader = resource.LoadShader("Wall", L"Assets/shaders/WallVS.hlsl",
                                        L"Assets/shaders/WallPS.hlsl");
    mr.color = {0.0f, 0.8f, 1.0f, 0.2f};
    mr.isTransparent = true;

    world.Add<Wall>(e);

    auto &rb = world.Add<RigidBody>(e);
    rb.isStatic = true;
    rb.restitution = 0.5f;

    auto &col = world.Add<Collider>(e);
    col.type = ColliderType::Box;
    col.size = layout.colliderSize;

    m_entities.push_back(e);
    world.Add<TerrainObject>(e);
  };
  for (const auto &wall : walls) {
    createWall(wall);
  }
}

/**
 * @brief 記事内の画像領域に対応した障害物オブジェクトを生成します。
*/
void WikiTerrainSystem::CreateImageObstacles(
    ecs::World &world, resources::ResourceManager &resource, const graphics::WikiTextureResult &result,
    float fieldWidth, float fieldDepth) {
  const auto obstacles = TerrainObstacleLayout::BuildImageObstacles(
      result, fieldWidth, fieldDepth);
  for (const auto &obstacle : obstacles) {
    auto e = world.CreateEntity();
    Transform &transform = world.Add<Transform>(e);
    transform.position = obstacle.position;
    transform.scale = obstacle.scale;

    auto &mr = world.Add<MeshRenderer>(e);
    mr.mesh = resource.LoadMesh("builtin/cube");
    mr.shader = resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl",
                                        L"Assets/shaders/BasicPS.hlsl");
    mr.color = {0.9f, 0.9f, 0.9f, 1.0f};

    auto &rb = world.Add<RigidBody>(e);
    rb.isStatic = true;
    rb.restitution = 0.5f;

    auto &col = world.Add<Collider>(e);
    col.type = ColliderType::Box;
    col.size = {1.0f, 1.0f, 1.0f};

    m_entities.push_back(e);
    world.Add<TerrainObject>(e);
  }
}

/**
 * @brief 見出し情報に対応した段差オブジェクトを生成します。
*/
void WikiTerrainSystem::CreateHeadingSteps(
    ecs::World &world, resources::ResourceManager &resource, const graphics::WikiTextureResult &result,
    float fieldWidth, float fieldDepth) {}

} // namespace game::systems
