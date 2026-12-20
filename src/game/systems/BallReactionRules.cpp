/**
 * @file BallReactionRules.cpp
 * @brief 物理の出来事に対する音・演出の決め方
*/

#include "BallReactionRules.h"
#include <algorithm>

namespace game::systems {

using game::components::TerrainMaterial;

LandingSound DecideLandingSound(const BallLanded &landed) {
  LandingSound sound{"se_Fairway", landed.strength, 1.0f};
  switch (landed.material) {
  case TerrainMaterial::Bunker:
    sound.name = "se_Bunker";
    break;
  case TerrainMaterial::Rough:
    sound.name = "se_Rough";
    sound.volume *= kRoughImpactVolumeScale;
    break;
  case TerrainMaterial::Green:
    sound.pitch = kGreenImpactPitch; // グリーンは硬め
    break;
  default: // Fairway ほか
    break;
  }
  return sound;
}

RollingSound DecideRollingSound(const BallRolled &rolled) {
  RollingSound sound;
  if (!rolled.isGrounded || rolled.speed <= kRollingSoundMinSpeed) {
    return sound;
  }

  sound.stop = false;
  sound.name = "se_Fairway";
  float pitchBase = 0.0f;
  switch (rolled.material) {
  case TerrainMaterial::Bunker:
    sound.name = "se_Bunker";
    pitchBase = -0.2f;
    break;
  case TerrainMaterial::Rough:
    sound.name = "se_Rough";
    pitchBase = -0.1f;
    break;
  case TerrainMaterial::Green:
    pitchBase = 0.1f;
    break;
  default:
    break;
  }
  sound.volume = std::clamp(rolled.speed / kRollingSoundFullSpeed, 0.0f, 1.0f) *
                 kRollingSoundMaxVolume;
  sound.pitch = pitchBase + rolled.speed / kRollingSoundPitchSpeedDivisor;
  return sound;
}

bool ShouldShowRipple(const BallLanded &landed) {
  return landed.impactSpeed > kRippleMinImpactSpeed &&
         landed.material != TerrainMaterial::Bunker;
}

float RippleRadius(const BallLanded &landed) {
  return landed.ballRadius * kRippleRadiusScale;
}

SlowMotion DecideCupSlowMotion(const BallNearedCup &neared) {
  return {kHoleSlowDurationBase +
              (1.0f - neared.normalized) * kHoleSlowDurationRange,
          kHoleSlowScaleBase + neared.normalized * kHoleSlowScaleRange};
}

} // namespace game::systems
