/**
 * @file WikiTerrainSurfaceResponse.cpp
 * @brief ボールが芝の上を転がるときの踏み跡の入力と、芝の上への着地
 */

#include "WikiTerrainSystem.h"
#include "../../ecs/World.h"
#include "../components/GrassField.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include "GrassFieldRenderer.h"
#include "GrassImpulseRules.h"

namespace game::systems {

using namespace game::components;

SurfaceResponse WikiTerrainSystem::UpdateSurfaceResponse(
    const Transform *ballTransform, const RigidBody *ballBody,
    const GolfGameState *state, const GrassTrampleInput *previousInput) const {
  SurfaceResponse response;
  GrassTrampleInput &input = response.input;
  const GrassTrampleInput previous =
      previousInput ? *previousInput : GrassTrampleInput{};
  if (ballTransform) {
    input.position = ballTransform->position;
    if (ballBody) {
      input.velocity = {ballBody->velocity.x, ballBody->velocity.z};
    }
    const bool onGrass = state && (state->currentMaterial == TerrainMaterial::Fairway ||
                                   state->currentMaterial == TerrainMaterial::Rough ||
                                   state->currentMaterial == TerrainMaterial::Green);
    input.touching = state && state->isBallGrounded && onGrass;
    input.airborne = state && !state->isBallGrounded;
    if (input.airborne && ballBody) {
      input.fallSpeed = std::max(-ballBody->velocity.y, 0.0f);
    }
    if (previous.airborne && !input.airborne && onGrass &&
        previous.fallSpeed >= kGrassLandingMinFallSpeed) {
      response.landed = true;
      response.landing.kind = GrassImpulseKind::Landing;
      response.landing.position = ballTransform->position;
      response.landing.strength = GrassLandingStrength(previous.fallSpeed);
    }
  }
  return response;
}

void WikiTerrainSystem::ApplySurfaceResponse(ecs::World &world, float time,
                                             const SurfaceResponse &response) {
  if (response.landed) {
    AddGrassImpulse(GetOrCreateGrassImpulseEvents(world), time, response.landing);
  }
  world.SetGlobal(response.input);
}

} // namespace game::systems
