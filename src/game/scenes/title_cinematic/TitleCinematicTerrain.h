#pragma once
/**
 * @file TitleCinematicTerrain.h
 * @brief タイトル演出用の地形レイアウトと彫刻処理
 */

#include "../../systems/TerrainGenerator.h"
#include <DirectXMath.h>

namespace game::scenes::title_cinematic {

/** @brief タイトル演出地形のコース配置設定 */
struct TitleTerrainLayout {
  float worldWidth = 150.0f;
  float worldDepth = 150.0f;
  int resolutionX = 160;
  int resolutionZ = 160;
  float terrainOffsetY = -0.5f;
  DirectX::XMFLOAT2 teePositionXZ{-2.2f, -39.5f};
  DirectX::XMFLOAT2 pondCenterXZ{1.8f, -26.5f};
  float pondRadiusX = 7.2f;
  float pondRadiusZ = 5.4f;
  float pondWaterLevelY = -0.35f;
};

/**
 * @brief タイトル演出用の地形データを生成しコース形状を彫刻します。
 * @param layout 地形およびコース要所の配置設定
 * @return 彫刻済みの地形データ
 */
game::systems::TerrainData
BuildTitleCinematicTerrain(const TitleTerrainLayout &layout);

} // namespace game::scenes::title_cinematic
