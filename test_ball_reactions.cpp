#include "src/game/systems/BallReactionRules.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

#define CHECK_TRUE(condition, message)                                         \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "[FAIL] " << message << "\n";                             \
      std::exit(1);                                                            \
    }                                                                          \
    std::cout << "[PASS] " << message << "\n";                               \
  } while (0)

#define CHECK_CLOSE(actual, expected, message)                                 \
  CHECK_TRUE(std::fabs((actual) - (expected)) <= 1e-5f, message)

namespace {

using game::components::TerrainMaterial;
using namespace game::systems;

BallLanded Landed(TerrainMaterial material, float strength, float impactSpeed,
                  float radius = 0.1f) {
  BallLanded landed;
  landed.material = material;
  landed.strength = strength;
  landed.impactSpeed = impactSpeed;
  landed.ballRadius = radius;
  return landed;
}

BallRolled Rolled(TerrainMaterial material, bool grounded, float speed) {
  BallRolled rolled;
  rolled.material = material;
  rolled.isGrounded = grounded;
  rolled.speed = speed;
  return rolled;
}

} // namespace

int main() {
  struct LandingRow {
    TerrainMaterial material;
    const char *name;
    float volumeScale;
    float pitch;
  };
  const LandingRow landingRows[] = {
      {TerrainMaterial::Fairway, "se_Fairway", 1.0f, 1.0f},
      {TerrainMaterial::Rough, "se_Rough", kRoughImpactVolumeScale, 1.0f},
      {TerrainMaterial::Bunker, "se_Bunker", 1.0f, 1.0f},
      {TerrainMaterial::Green, "se_Fairway", 1.0f, kGreenImpactPitch},
      {TerrainMaterial::Ice, "se_Fairway", 1.0f, 1.0f},
      {TerrainMaterial::Water, "se_Fairway", 1.0f, 1.0f},
      {TerrainMaterial::Stone, "se_Fairway", 1.0f, 1.0f},
  };
  for (const LandingRow &row : landingRows) {
    const LandingSound sound = DecideLandingSound(Landed(row.material, 0.5f, 5.0f));
    CHECK_TRUE(sound.name == row.name, "Landing sound name per terrain");
    CHECK_CLOSE(sound.volume, 0.5f * row.volumeScale,
                "Landing sound volume per terrain");
    CHECK_CLOSE(sound.pitch, row.pitch, "Landing sound pitch per terrain");
  }

  struct RollingRow {
    TerrainMaterial material;
    const char *name;
    float pitchBase;
  };
  const RollingRow rollingRows[] = {
      {TerrainMaterial::Fairway, "se_Fairway", 0.0f},
      {TerrainMaterial::Bunker, "se_Bunker", -0.2f},
      {TerrainMaterial::Rough, "se_Rough", -0.1f},
      {TerrainMaterial::Green, "se_Fairway", 0.1f},
      {TerrainMaterial::Ice, "se_Fairway", 0.0f},
  };
  for (const RollingRow &row : rollingRows) {
    const RollingSound sound = DecideRollingSound(Rolled(row.material, true, 10.0f));
    CHECK_TRUE(!sound.stop && sound.name == row.name,
               "Rolling sound name per terrain");
    CHECK_CLOSE(sound.volume, 0.5f * 0.4f, "Rolling sound volume at 10 m/s");
    CHECK_CLOSE(sound.pitch, row.pitchBase + 10.0f / 40.0f,
                "Rolling sound pitch per terrain");
  }
  CHECK_TRUE(DecideRollingSound(Rolled(TerrainMaterial::Fairway, false, 10.0f)).stop,
             "Rolling sound stops when the ball is not grounded");
  CHECK_TRUE(DecideRollingSound(Rolled(TerrainMaterial::Fairway, true, 0.5f)).stop,
             "Rolling sound stops at 0.5 m/s or slower");
  CHECK_TRUE(!DecideRollingSound(Rolled(TerrainMaterial::Fairway, true, 0.51f)).stop,
             "Rolling sound plays just above 0.5 m/s");
  CHECK_CLOSE(DecideRollingSound(Rolled(TerrainMaterial::Fairway, true, 50.0f)).volume,
              0.4f, "Rolling sound volume is capped");

  CHECK_TRUE(ShouldShowRipple(Landed(TerrainMaterial::Fairway, 0.5f, 3.5f)),
             "Ripple appears above the speed threshold");
  CHECK_TRUE(!ShouldShowRipple(Landed(TerrainMaterial::Fairway, 0.5f, kRippleMinImpactSpeed)),
             "Ripple does not appear at the threshold speed");
  CHECK_TRUE(!ShouldShowRipple(Landed(TerrainMaterial::Bunker, 0.5f, 9.0f)),
             "Ripple never appears on bunkers");
  CHECK_CLOSE(RippleRadius(Landed(TerrainMaterial::Green, 0.5f, 5.0f, 0.2f)),
              0.2f * kRippleRadiusScale, "Ripple radius scales with the ball");

  for (const float n : {0.0f, 0.4f, 1.0f}) {
    BallNearedCup neared;
    neared.normalized = n;
    const SlowMotion slow = DecideCupSlowMotion(neared);
    CHECK_CLOSE(slow.scale, kHoleSlowScaleBase + n * kHoleSlowScaleRange,
                "Slow motion scale by distance to the cup");
    CHECK_CLOSE(slow.duration,
                kHoleSlowDurationBase + (1.0f - n) * kHoleSlowDurationRange,
                "Slow motion duration by distance to the cup");
  }

  std::cout << "All ball reaction tests passed!\n";
  return 0;
}
