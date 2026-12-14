#pragma once
/** @file TitleCourseLayout.h
 * @brief コースの寸法と地形、旗、池の配置。座標はワールド座標の X、Z の順。
 */
#include <DirectXMath.h>
#include <array>

namespace game::scenes::title_cinematic {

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

namespace course {
struct Flag {
  DirectX::XMFLOAT2 position;
  DirectX::XMFLOAT4 color;
  bool circularGreen;
};

inline constexpr Flag kFlags[] = {
    {{-5.2f, -48.5f}, {0.95f, 0.24f, 0.12f, 1.0f}, true},
    {{-5.6f, -25.0f}, {0.95f, 0.75f, 0.16f, 1.0f}, true},
    {{8.5f, -15.5f}, {0.18f, 0.56f, 0.96f, 1.0f}, true},
    {{-7.2f, 21.0f}, {0.96f, 0.24f, 0.14f, 1.0f}, false},
};

struct Bunker {
  float x, z;
  float radiusX, radiusZ;
  float depth;
};
inline constexpr Bunker kBunkers[] = {
    {-6.8f, -27.5f, 3.4f, 2.1f, 0.30f},
    {7.2f, -20.5f, 3.6f, 2.2f, 0.28f},
    {6.2f, 18.2f, 3.6f, 2.2f, 0.44f},
};

struct Hill {
  float x, z;
  float innerRadius, outerRadius;
  float height;
};
inline constexpr Hill kHills[] = {
    {13.0f, 36.0f, 3.0f, 11.5f, 2.2f},
    {-14.0f, 42.0f, 2.0f, 9.5f, 1.0f},
};

inline constexpr DirectX::XMFLOAT2 kMenuGreenCenter{-5.8f, 21.6f};
inline constexpr DirectX::XMFLOAT2 kMenuGreenRadii{4.8f, 3.3f};
inline constexpr float kTerrainExtensions[] = {15.0f, 40.0f, 80.0f, 140.0f, 220.0f};
inline constexpr DirectX::XMFLOAT2 kStakes[] = {{-7.8f, -43.5f}, {6.8f, -35.5f}};

struct PadSpec {
  float x;
  float z;
  float yaw;
  float scale;
  bool hasFlower;
};
inline constexpr std::array<PadSpec, 10> kPadSpecs = {{
    {-1.3f, -24.5f, 0.4f, 1.05f, true},
    {-2.3f, -25.6f, 2.1f, 0.94f, false},
    {-0.9f, -26.3f, 3.7f, 0.88f, false},
    {-3.1f, -26.9f, 5.1f, 1.10f, true},
    {-2.0f, -27.8f, 1.3f, 0.96f, false},
    {4.3f, -27.5f, 2.8f, 1.08f, true},
    {5.1f, -26.0f, 4.4f, 0.96f, false},
    {4.5f, -24.4f, 0.9f, 0.92f, false},
    {6.1f, -26.8f, 5.7f, 1.02f, false},
    {5.6f, -24.8f, 3.3f, 0.88f, false},
}};
} // namespace course
} // namespace game::scenes::title_cinematic
