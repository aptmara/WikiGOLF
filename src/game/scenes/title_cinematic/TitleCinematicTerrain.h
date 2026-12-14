#pragma once
#include "TitleCourseLayout.h"
#include "../../systems/TerrainGenerator.h"

namespace game::scenes::title_cinematic {

/** @brief 高さ、地表の材質、描画用の頂点とインデックスを生成する。 */
game::systems::TerrainData
BuildTitleCinematicTerrain(const TitleTerrainLayout &layout);

} // namespace game::scenes::title_cinematic
