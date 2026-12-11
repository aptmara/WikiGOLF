#pragma once
/**
 * @file TitleCourseScenery.h
 * @brief タイトル演出用の遠景樹木群と3Dゴルフカップの配置ビルダー
 */

#include "TitleCinematicTerrain.h"
#include "../../../ecs/EntityOwner.h"
#include "../../../resources/ResourceManager.h"
#include <vector>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/**
 * @brief 原点タイトル球用の旋盤造形3D木製ティーメッシュを取得・生成します。
 * @param ctx ゲームコンテキスト
 * @return ヒーローティーのメッシュハンドル
 */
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
