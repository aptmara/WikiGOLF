/**
 * @file TitleCourseScenery.cpp
 * @brief GLBを読み込み、配置表の各モデルを地表の高さに合わせて配置する。
 */
#include "TitleCourseScenery.h"
#include "TitleCoursePlacements.h"
#include "../../../core/GameContext.h"
#include "../../../ecs/World.h"
#include "../../components/GrassField.h"
#include "../../components/MeshRenderer.h"
#include "../../components/Transform.h"
#include "../../systems/GrassFieldBuilder.h"
#include <algorithm>
#include <span>

namespace game::scenes::title_cinematic {
using namespace DirectX;

resources::MeshHandle GetOrCreateHeroTeeMesh(core::GameContext &ctx) {
  return ctx.resource.LoadMesh(models::kTee);
}

namespace {
float SampleGroundHeight(core::GameContext &ctx, float x, float z, float fallbackY) {
  if (const auto *grass = ctx.world.GetGlobal<components::GrassFieldSource>();
      grass && grass->data) {
    return game::systems::SampleGrassFieldHeight(*grass->data, x, z);
  }
  return fallbackY;
}

enum class SceneryType { Tree, Plant, Rock };

/** @brief XZ座標から地面の高さを求め、植物は風と接触判定の対象にも登録する。 */
void PlaceModels(core::GameContext &ctx, ecs::EntityOwner &owner,
                 resources::ShaderHandle shader, const TitleTerrainLayout &layout,
                 std::span<const course::Placement> placements, SceneryType type,
                 float heightOffset, float fallbackHeight,
                 std::vector<ecs::Entity> *foliage) {
  for (const auto &item : placements) {
    float height = SampleGroundHeight(ctx, item.x, item.z, fallbackHeight) + heightOffset;
    if (type == SceneryType::Rock) {
      height = std::max(height, layout.pondWaterLevelY - 0.05f);
    }
    const auto entity = owner.Create(ctx.world);
    auto &transform = ctx.world.Add<components::Transform>(entity);
    transform.position = {item.x, height, item.z};
    transform.scale = item.scale;
    const auto &rotation = item.rotation;
    XMStoreFloat4(&transform.rotation,
                  XMQuaternionRotationRollPitchYaw(rotation.x, rotation.y, rotation.z));

    auto &renderer = ctx.world.Add<components::MeshRenderer>(entity);
    renderer.mesh = ctx.resource.LoadMesh(item.model);
    renderer.shader = shader;
    renderer.color = {item.tint.x, item.tint.y, item.tint.z, 1.0f};
    renderer.castShadow = item.castShadow;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = true;
    renderer.isTransparent = false;
    if (type == SceneryType::Tree) {
      renderer.customFlags.x = 1.0f;
      renderer.twoSided = true;
      renderer.boundsScale = 2.5f;
    } else if (type == SceneryType::Plant) {
      renderer.customFlags.x = 2.0f;
      renderer.boundsScale = 2.0f;
    }
    if (foliage && type != SceneryType::Rock) {
      foliage->push_back(entity);
    }
  }
}

void PlaceDistantForest(core::GameContext &ctx, ecs::EntityOwner &owner,
                        resources::ShaderHandle shader, ecs::Entity *outDistantForest) {
  const auto forest = owner.Create(ctx.world);
  ctx.world.Add<components::Transform>(forest);
  auto &renderer = ctx.world.Add<components::MeshRenderer>(forest);
  renderer.mesh = ctx.resource.LoadMesh(models::kDistantForest);
  renderer.shader = shader;
  renderer.customFlags.x = 1.0f;
  renderer.twoSided = true;
  renderer.castShadow = false;
  renderer.keepsVisibleAtDistance = true;
  renderer.boundsScale = 1.5f;
  if (outDistantForest) {
    *outDistantForest = forest;
  }
}

void PlaceCups(core::GameContext &ctx, ecs::EntityOwner &owner,
               resources::ShaderHandle sceneryShader, const TitleTerrainLayout &layout) {
  const auto cylinderMesh = ctx.resource.LoadMesh("builtin/cylinder");
  for (const auto &flag : course::kFlags) {
    const auto &fp = flag.position;
    const float groundY = SampleGroundHeight(ctx, fp.x, fp.y, layout.terrainOffsetY);

    const auto liner = owner.Create(ctx.world);
    auto &linerTransform = ctx.world.Add<components::Transform>(liner);
    linerTransform.position = {fp.x, groundY + 0.006f, fp.y};
    linerTransform.scale = {0.175f, 0.010f, 0.175f};
    auto &linerRenderer = ctx.world.Add<components::MeshRenderer>(liner);
    linerRenderer.mesh = cylinderMesh;
    linerRenderer.shader = sceneryShader;
    linerRenderer.color = {0.95f, 0.96f, 0.94f, 1.0f};
    linerRenderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    linerRenderer.castShadow = false;
    linerRenderer.isTransparent = false;
    linerRenderer.keepsVisibleAtDistance = true;
    linerRenderer.isVisible = true;

    const auto hole = owner.Create(ctx.world);
    auto &holeTransform = ctx.world.Add<components::Transform>(hole);
    holeTransform.position = {fp.x, groundY + 0.012f, fp.y};
    holeTransform.scale = {0.14f, 0.015f, 0.14f};
    auto &holeRenderer = ctx.world.Add<components::MeshRenderer>(hole);
    holeRenderer.mesh = cylinderMesh;
    holeRenderer.shader = sceneryShader;
    holeRenderer.color = {0.06f, 0.08f, 0.07f, 1.0f};
    holeRenderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    holeRenderer.castShadow = false;
    holeRenderer.isTransparent = false;
    holeRenderer.keepsVisibleAtDistance = true;
    holeRenderer.isVisible = true;
  }
}

void PlaceStakes(core::GameContext &ctx, ecs::EntityOwner &owner,
                 resources::ShaderHandle sceneryShader, const TitleTerrainLayout &layout) {
  const auto cylinderMesh = ctx.resource.LoadMesh("builtin/cylinder");
  for (const auto &sp : course::kStakes) {
    const float groundY = SampleGroundHeight(ctx, sp.x, sp.y, layout.terrainOffsetY);
    const auto post = owner.Create(ctx.world);
    auto &postTransform = ctx.world.Add<components::Transform>(post);
    postTransform.position = {sp.x, groundY + 0.34f, sp.y};
    postTransform.scale = {0.06f, 0.72f, 0.06f};
    auto &postRenderer = ctx.world.Add<components::MeshRenderer>(post);
    postRenderer.mesh = cylinderMesh;
    postRenderer.shader = sceneryShader;
    postRenderer.color = {0.95f, 0.96f, 0.94f, 1.0f};
    postRenderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    postRenderer.castShadow = true;
    postRenderer.isTransparent = false;
    postRenderer.keepsVisibleAtDistance = true;
    postRenderer.isVisible = true;

    const auto band = owner.Create(ctx.world);
    auto &bandTransform = ctx.world.Add<components::Transform>(band);
    bandTransform.position = {sp.x, groundY + 0.58f, sp.y};
    bandTransform.scale = {0.068f, 0.14f, 0.068f};
    auto &bandRenderer = ctx.world.Add<components::MeshRenderer>(band);
    bandRenderer.mesh = cylinderMesh;
    bandRenderer.shader = sceneryShader;
    bandRenderer.color = {0.94f, 0.76f, 0.24f, 1.0f};
    bandRenderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    bandRenderer.castShadow = false;
    bandRenderer.isTransparent = false;
    bandRenderer.keepsVisibleAtDistance = true;
    bandRenderer.isVisible = true;
  }
}
} // namespace

void PopulateTitleCourseScenery(core::GameContext &ctx, ecs::EntityOwner &owner,
                                const TitleTerrainLayout &layout,
                                std::vector<ecs::Entity> *outFoliageEntities,
                                ecs::Entity *outDistantForest) {
  auto sceneryShader =
      ctx.resource.LoadShader("TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
                              L"Assets/shaders/TitleSceneryPS.hlsl");
  PlaceModels(ctx, owner, sceneryShader, layout, course::kTrees, SceneryType::Tree, 0.0f,
              layout.terrainOffsetY, outFoliageEntities);
  PlaceDistantForest(ctx, owner, sceneryShader, outDistantForest);
  PlaceModels(ctx, owner, sceneryShader, layout, course::kMenuTrees, SceneryType::Tree, 0.0f,
              layout.terrainOffsetY, outFoliageEntities);
  PlaceCups(ctx, owner, sceneryShader, layout);
  PlaceModels(ctx, owner, sceneryShader, layout, course::kAzaleas, SceneryType::Plant, -0.04f,
              layout.terrainOffsetY, outFoliageEntities);
  PlaceStakes(ctx, owner, sceneryShader, layout);
  PlaceModels(ctx, owner, sceneryShader, layout, course::kFlowers, SceneryType::Plant, -0.01f,
              layout.terrainOffsetY, outFoliageEntities);
  PlaceModels(ctx, owner, sceneryShader, layout, course::kReeds, SceneryType::Plant, -0.02f,
              layout.pondWaterLevelY, outFoliageEntities);
  PlaceModels(ctx, owner, sceneryShader, layout, course::kRocks, SceneryType::Rock, -0.02f,
              layout.pondWaterLevelY, nullptr);
}
} // namespace game::scenes::title_cinematic
