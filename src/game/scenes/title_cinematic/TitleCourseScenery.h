#pragma once
/**
 * @file TitleCourseScenery.h
 * @brief タイトル演出用の遠景樹木群と3Dゴルフカップの配置ビルダー
 */

#include "TitleCinematicTerrain.h"
#include "../../../ecs/EntityOwner.h"

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/**
 * @brief タイトル演出用の遠景樹木群とフラッグ基部カップを生成します。
 * @param ctx ゲームコンテキスト
 * @param owner 生成エンティティを管理する所有者
 * @param layout 地形レイアウト情報
 */
void PopulateTitleCourseScenery(core::GameContext &ctx,
                                ecs::EntityOwner &owner,
                                const TitleTerrainLayout &layout);

} // namespace game::scenes::title_cinematic
