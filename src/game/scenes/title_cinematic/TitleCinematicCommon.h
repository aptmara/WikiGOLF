#pragma once
/** @file TitleCinematicCommon.h
 * @brief 導入演出で共有する時刻（秒）、座標と補間処理。
 */
#include "../../../core/GameContext.h"
#include "../../../ecs/World.h"
#include "../../components/GrassField.h"
#include "../../components/Transform.h"
#include "../../systems/GrassFieldBuilder.h"
#include <algorithm>
#include <array>
#include <cmath>
namespace game::scenes::title_cinematic::detail {
constexpr DirectX::XMFLOAT3 kMenuCamPos{0.0f, 4.20f, -12.0f};
constexpr DirectX::XMFLOAT3 kMenuCamLook{-3.10f, 2.50f, 0.0f};
constexpr float kMenuTurnStart = 17.10f;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kShotImpactTime = 4.15f;
constexpr float kWaterSkip1Time = 6.82f;
constexpr float kWaterSkip2Time = 7.46f;
constexpr float kGlobeAppearTime = 13.30f;
constexpr std::array<float, 3> kPortalCameraPass = {6.53f, 9.36f, 11.15f};

inline float WrapUnit(float fraction) {
  if (fraction < 0.0f) {
    return fraction + 1.0f;
  }
  return fraction;
}

constexpr DirectX::XMFLOAT3 kFirstLink{-0.4f, 2.95f, -30.6f};
constexpr DirectX::XMFLOAT3 kSecondLink{2.6f, 3.45f, -19.8f};
constexpr DirectX::XMFLOAT3 kLastLink{0.2f, 4.55f, -10.2f};
constexpr float kOrbitStart = 11.15f;
constexpr float kOrbitEnd = 13.25f;
inline float Smooth(float a, float b, float value) {
  const float t =
      std::clamp((value - a) / std::max(b - a, 1.0e-4f), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

inline float SampleGroundY(core::GameContext &ctx, float x, float z) {
  if (const auto *source = ctx.world.GetGlobal<components::GrassFieldSource>();
      source && source->data) {
    return game::systems::SampleGrassFieldHeight(*source->data, x, z);
  }
  return 0.0f;
}

inline DirectX::XMFLOAT3 CameraPosition(const components::Transform *camera) {
  if (camera) {
    return camera->position;
  }
  return kMenuCamPos;
}

inline DirectX::XMFLOAT4 CameraRotation(const components::Transform *camera) {
  if (camera) {
    return camera->rotation;
  }
  return {0.0f, 0.0f, 0.0f, 1.0f};
}
} // namespace game::scenes::title_cinematic::detail
