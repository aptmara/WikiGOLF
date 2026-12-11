/**
 * @file TitleCinematicTerrain.cpp
 * @brief TitleCinematicTerrain の実装
 */

#include "TitleCinematicTerrain.h"
#include "../../components/WikiComponents.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace game::scenes::title_cinematic {
namespace {

float SmoothStep(float edge0, float edge1, float x) {
  const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float Lerp(float a, float b, float t) { return a + (b - a) * t; }

float SanctuaryWeight(float wx, float wz) {
  const float distGlobe = std::sqrt(wx * wx + wz * wz);
  const float distEndCam = std::sqrt(wx * wx + (wz + 12.0f) * (wz + 12.0f));
  return std::max(1.0f - SmoothStep(9.5f, 14.5f, distGlobe),
                  1.0f - SmoothStep(4.0f, 8.0f, distEndCam));
}

} // namespace

game::systems::TerrainData
BuildTitleCinematicTerrain(const TitleTerrainLayout &layout) {
  using game::components::TerrainMaterial;
  using game::components::ToMaterialId;

  game::systems::TerrainConfig tconf;
  tconf.worldWidth = layout.worldWidth;
  tconf.worldDepth = layout.worldDepth;
  tconf.resolutionX = layout.resolutionX;
  tconf.resolutionZ = layout.resolutionZ;
  tconf.baseHeight = 0.0f;
  tconf.heightScale = 2.5f;
  tconf.biome = game::systems::Biome::Grassland;

  auto data = game::systems::TerrainGenerator::GenerateTerrain("TitleSeed", {}, tconf);
  const int resX = data.config.resolutionX;
  const int resZ = data.config.resolutionZ;
  const float halfW = data.config.worldWidth * 0.5f;
  const float halfD = data.config.worldDepth * 0.5f;

  for (int z = 0; z < resZ; ++z) {
    const float v = static_cast<float>(z) / static_cast<float>(resZ - 1);
    const float wz = (0.5f - v) * data.config.worldDepth;
    for (int x = 0; x < resX; ++x) {
      const float u = static_cast<float>(x) / static_cast<float>(resX - 1);
      const float wx = (u - 0.5f) * data.config.worldWidth;
      const size_t idx = static_cast<size_t>(z) * resX + x;

      if (wx < -halfW || wx > halfW || wz < -halfD || wz > halfD) {
        continue;
      }

      const float sanctuaryWeight = SanctuaryWeight(wx, wz);

      const float originalWorldY = data.heightMap[idx] + layout.terrainOffsetY;
      float worldY = originalWorldY;
      uint8_t material = ToMaterialId(TerrainMaterial::Rough);

      if (wz < -38.0f) {
        const float glideMask = 1.0f - SmoothStep(-42.0f, -36.0f, wz);
        const float pathCenterX =
            layout.teePositionXZ.x +
            2.4f * std::sin((wz + 39.5f) * 0.14f);
        const float lateral = std::abs(wx - pathCenterX);
        const float valleyFloor =
            0.05f + 0.14f * std::sin(wz * 0.18f + wx * 0.08f);
        const float bank =
            SmoothStep(3.8f, 13.5f, lateral) * 0.95f *
            (1.0f - SmoothStep(16.0f, 26.0f, lateral));
        const float sculptedGlideY = valleyFloor + bank;
        worldY = Lerp(worldY, sculptedGlideY, glideMask * (1.0f - sanctuaryWeight));
      }

      const float dxTee = wx - layout.teePositionXZ.x;
      const float dzTee = wz - layout.teePositionXZ.y;
      const float distTee = std::sqrt(dxTee * dxTee + dzTee * dzTee);
      if (distTee < 6.8f) {
        const float teePlateau = 1.0f - SmoothStep(3.4f, 6.8f, distTee);
        worldY = Lerp(worldY, 0.38f, teePlateau * (1.0f - sanctuaryWeight));
      }

      struct BunkerSpec {
        float cx;
        float cz;
        float rx;
        float rz;
        float depth;
      };
      constexpr BunkerSpec bunkers[3] = {
          {-6.8f, -27.5f, 3.4f, 2.1f, 0.30f},
          {7.2f, -20.5f, 3.6f, 2.2f, 0.28f},
          {6.2f, 18.2f, 3.6f, 2.2f, 0.44f},
      };
      if (sanctuaryWeight < 0.35f) {
        for (const auto &b : bunkers) {
          const float bdx = (wx - b.cx) / b.rx;
          const float bdz = (wz - b.cz) / b.rz;
          const float bDist = std::sqrt(bdx * bdx + bdz * bdz);
          if (bDist < 1.35f) {
            const float bowl = 1.0f - SmoothStep(0.35f, 1.05f, bDist);
            const float lip = SmoothStep(0.90f, 1.12f, bDist) *
                              (1.0f - SmoothStep(1.12f, 1.35f, bDist));
            worldY +=
                (-b.depth * bowl + 0.12f * lip) * (1.0f - sanctuaryWeight);
            if (bDist < 0.98f) {
              material = ToMaterialId(TerrainMaterial::Bunker);
            }
          }
        }
      }

      const float dxPond = (wx - layout.pondCenterXZ.x) / layout.pondRadiusX;
      const float dzPond = (wz - layout.pondCenterXZ.y) / layout.pondRadiusZ;
      const float pondAngle = std::atan2(dzPond, dxPond);
      const float pondJitter =
          1.0f + 0.11f * std::sin(pondAngle * 3.0f + 0.6f) +
          0.06f * std::cos(pondAngle * 5.0f - 1.1f);
      const float pondNormDist =
          std::sqrt(dxPond * dxPond + dzPond * dzPond) / pondJitter;

      if (pondNormDist < 1.38f) {
        const float basin = 1.0f - SmoothStep(0.55f, 1.06f, pondNormDist);
        const float rim =
            SmoothStep(0.92f, 1.12f, pondNormDist) *
            (1.0f - SmoothStep(1.12f, 1.38f, pondNormDist));
        const float targetPondY =
            layout.pondWaterLevelY - 1.05f * basin + 0.22f * rim;
        const float pondBlend =
            (1.0f - SmoothStep(1.08f, 1.38f, pondNormDist)) *
            (1.0f - sanctuaryWeight);
        worldY = Lerp(worldY, targetPondY, pondBlend);
        if (pondNormDist < 0.96f) {
          material = ToMaterialId(TerrainMaterial::Water);
        } else if (pondNormDist < 1.10f) {
          material = ToMaterialId(TerrainMaterial::Bunker);
        }
      }

      if (distTee < 2.35f &&
          material == ToMaterialId(TerrainMaterial::Rough)) {
        material = ToMaterialId(TerrainMaterial::Fairway);
      }

      constexpr float flagCoords[3][2] = {
          {-5.2f, -48.5f}, {-5.6f, -25.0f}, {8.5f, -15.5f}};
      for (const auto &fc : flagCoords) {
        const float fdx = wx - fc[0];
        const float fdz = wz - fc[1];
        if ((fdx * fdx + fdz * fdz) < (1.85f * 1.85f) &&
            material == ToMaterialId(TerrainMaterial::Rough)) {
          material = ToMaterialId(TerrainMaterial::Green);
        }
      }

      if (sanctuaryWeight < 0.35f &&
          material == ToMaterialId(TerrainMaterial::Rough)) {
        const float gx = (wx + 5.8f) / 4.8f;
        const float gz = (wz - 21.6f) / 3.3f;
        const float gAng = std::atan2(gz, gx);
        const float gMod = 1.0f + 0.14f * std::sin(gAng * 2.0f - 0.6f);
        const float gNorm = std::sqrt(gx * gx + gz * gz) / gMod;
        if (gNorm < 1.0f) {
          material = ToMaterialId(TerrainMaterial::Green);
        } else if (gNorm < 1.32f) {
          material = ToMaterialId(TerrainMaterial::Fairway);
        } else if (wz >= 9.0f && wz <= 31.0f) {
          const float bgPathX =
              Lerp(0.5f, -5.8f, SmoothStep(9.0f, 22.0f, wz)) +
              1.4f * std::sin(wz * 0.18f);
          if (std::abs(wx - bgPathX) < 3.6f) {
            material = ToMaterialId(TerrainMaterial::Fairway);
          }
        }
      }

      // メニュー背景用の丘。右奥を持ち上げて層を作り、左奥は紙の右端付近を締める。
      // グリーン・バンカー・旗・球の周りには届かない距離に置いている。
      {
        const float rdx = wx - 13.0f;
        const float rdz = wz - 36.0f;
        const float rDist = std::sqrt(rdx * rdx + rdz * rdz);
        worldY += 2.2f * (1.0f - SmoothStep(3.0f, 11.5f, rDist));
        const float ldx = wx + 14.0f;
        const float ldz = wz - 42.0f;
        const float lDist = std::sqrt(ldx * ldx + ldz * ldz);
        worldY += 1.0f * (1.0f - SmoothStep(2.0f, 9.5f, lDist));
      }

      data.heightMap[idx] =
          Lerp(worldY, originalWorldY, sanctuaryWeight) - layout.terrainOffsetY;
      data.materialMap[idx] = material;
    }
  }

  std::vector<float> smoothed = data.heightMap;
  for (int z = 1; z < resZ - 1; ++z) {
    const float v = static_cast<float>(z) / static_cast<float>(resZ - 1);
    const float wz = (0.5f - v) * data.config.worldDepth;
    for (int x = 1; x < resX - 1; ++x) {
      const float u = static_cast<float>(x) / static_cast<float>(resX - 1);
      const float wx = (u - 0.5f) * data.config.worldWidth;
      if (SanctuaryWeight(wx, wz) > 0.6f) {
        continue;
      }
      const size_t idx = static_cast<size_t>(z) * resX + x;
      const float sum =
          data.heightMap[idx - resX - 1] + data.heightMap[idx - resX] +
          data.heightMap[idx - resX + 1] + data.heightMap[idx - 1] +
          data.heightMap[idx] + data.heightMap[idx + 1] +
          data.heightMap[idx + resX - 1] + data.heightMap[idx + resX] +
          data.heightMap[idx + resX + 1];
      smoothed[idx] = sum / 9.0f;
    }
  }
  data.heightMap.swap(smoothed);

  game::systems::TerrainGenerator::RebuildMeshFromMaps(data);

  std::vector<uint32_t> boundary;
  boundary.reserve(static_cast<size_t>(2 * resX + 2 * resZ - 4));
  for (int x = 0; x < resX; ++x) boundary.push_back(static_cast<uint32_t>(x));
  for (int z = 1; z < resZ; ++z)
    boundary.push_back(static_cast<uint32_t>(z * resX + resX - 1));
  for (int x = resX - 2; x >= 0; --x)
    boundary.push_back(static_cast<uint32_t>((resZ - 1) * resX + x));
  for (int z = resZ - 2; z > 0; --z)
    boundary.push_back(static_cast<uint32_t>(z * resX));

  const std::vector<uint32_t> originalBoundary = boundary;
  constexpr float distances[] = {15.0f, 40.0f, 80.0f, 140.0f, 220.0f};
  for (const float distance : distances) {
    std::vector<uint32_t> outer;
    outer.reserve(boundary.size());
    const float landscape = SmoothStep(0.0f, 140.0f, distance);
    for (const auto index : originalBoundary) {
      auto vert = data.vertices[index];
      vert.position.x *= 1.0f + distance / halfW;
      vert.position.z *= 1.0f + distance / halfD;
      const float x = vert.position.x;
      const float z = vert.position.z;
      const float hills = 5.0f + 2.8f * std::sin(x * 0.027f + z * 0.018f) +
                          1.8f * std::cos(z * 0.036f - x * 0.011f);
      vert.position.y += hills * landscape;
      vert.texCoord = {x / data.config.worldWidth + 0.5f,
                       0.5f - z / data.config.worldDepth};
      const float haze = 0.24f * SmoothStep(20.0f, 220.0f, distance);
      vert.color.x += (0.50f - vert.color.x) * haze;
      vert.color.y += (0.58f - vert.color.y) * haze;
      vert.color.z += (0.46f - vert.color.z) * haze;
      using namespace DirectX;
      const XMVECTOR normal = XMVector3Normalize(XMVectorLerp(
          XMLoadFloat3(&vert.normal), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), landscape));
      XMStoreFloat3(&vert.normal, normal);
      outer.push_back(static_cast<uint32_t>(data.vertices.size()));
      data.vertices.push_back(vert);
    }
    for (size_t i = 0; i < boundary.size(); ++i) {
      const size_t next = (i + 1) % boundary.size();
      data.indices.insert(data.indices.end(),
                          {boundary[i], outer[i], boundary[next],
                           boundary[next], outer[i], outer[next]});
    }
    boundary = std::move(outer);
  }
  return data;
}

} // namespace game::scenes::title_cinematic
