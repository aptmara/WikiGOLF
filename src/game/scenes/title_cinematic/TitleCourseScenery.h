#pragma once
/**
 * @file TitleCourseScenery.h
 * @brief タイトルの木、草花、岩、カップの配置。
 */

#include "TitleCinematicTerrain.h"
#include "../../../ecs/EntityOwner.h"
#include "../../../resources/ResourceManager.h"
#include <vector>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/** @brief ティーのGLBを読み込み、登録済みの場合は同じメッシュを返す。 */
resources::MeshHandle GetOrCreateHeroTeeMesh(core::GameContext &ctx);

/**
 * @brief タイトル演出用の遠景樹木群とフラッグ基部カップを生成します。
 * @param ctx ゲームコンテキスト
 * @param owner 生成エンティティを管理する所有者
 * @param layout 地形レイアウト情報
 */
void PopulateTitleCourseScenery(
    core::GameContext &ctx, ecs::EntityOwner &owner,
    const TitleTerrainLayout &layout,
    std::vector<ecs::Entity> *outFoliageEntities = nullptr,
    ecs::Entity *outDistantForest = nullptr);

} // namespace game::scenes::title_cinematic
