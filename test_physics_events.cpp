#include "src/ecs/RunSystem.h"
#include "src/ecs/World.h"
#include "src/game/components/PhysicsComponents.h"
#include "src/game/components/Transform.h"
#include "src/game/components/WikiComponents.h"
#include "src/game/systems/PhysicsEvents.h"
#include "src/game/systems/PhysicsSystem.h"
#include "src/game/systems/TerrainGenerator.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>

#define CHECK_TRUE(condition, message)                                         \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "[FAIL] " << message << "\n";                             \
      std::exit(1);                                                            \
    }                                                                          \
    std::cout << "[PASS] " << message << "\n";                               \
  } while (0)

namespace {

using namespace game::components;
using namespace game::systems;

constexpr float kBallRadius = 0.1f;
constexpr float kFrameDt = 1.0f / 60.0f;

/** @brief 全面が同じ材質の平らな地形を world に置く */
void PlaceFlatTerrain(ecs::World &world, TerrainMaterial material) {
  auto terrain = std::make_shared<TerrainData>();
  terrain->config.resolutionX = 2;
  terrain->config.resolutionZ = 2;
  terrain->config.worldWidth = 2.0f;
  terrain->config.worldDepth = 2.0f;
  terrain->heightMap = {0.0f, 0.0f, 0.0f, 0.0f};
  terrain->materialMap.assign(4, ToMaterialId(material));
  terrain->normals.assign(4, DirectX::XMFLOAT3{0.0f, 1.0f, 0.0f});
  const ecs::Entity entity = world.CreateEntity();
  world.Add<TerrainCollider>(entity).data = terrain;
}

ecs::Entity PlaceBall(ecs::World &world, float height, float fallSpeed) {
  const ecs::Entity ball = world.CreateEntity();
  world.Add<Transform>(ball).position = {0.0f, height, 0.0f};
  world.Add<RigidBody>(ball).velocity = {0.0f, -fallSpeed, 0.0f};
  Collider &collider = world.Add<Collider>(ball);
  collider.type = ColliderType::Sphere;
  collider.radius = kBallRadius;
  return ball;
}

} // namespace

int main() {
  {
    ecs::World world;
    PreparePhysics(world);
    PlaceFlatTerrain(world, TerrainMaterial::Fairway);
    const ecs::Entity ball = PlaceBall(world, 3.0f, 8.0f);
    // 速いボールは細かいサブステップで進むため、ゲーム状態にボールを教える
    GolfGameState state;
    state.ballEntity = ball;
    world.SetGlobal(state);

    bool landed = false;
    BallLanded first;
    
    for (int frame = 0; frame < 120 && !landed; ++frame) {
      if (!ecs::RunSystem(world, MoveBalls, kFrameDt)) {
        CHECK_TRUE(false, "MoveBalls runs with only the prepared shared data");
      }
      const auto *landings = world.GetGlobal<ecs::Events<BallLanded>>();
      if (landings && !landings->Empty()) {
        landed = true;
        first = *landings->begin();
      }
    }
    CHECK_TRUE(landed, "A ball dropped above the ground sends BallLanded");
    CHECK_TRUE(first.material == TerrainMaterial::Fairway &&
                   first.impactSpeed > 2.0f && first.strength > 0.0f &&
                   first.strength <= 1.0f && first.ballRadius == kBallRadius,
               "BallLanded carries the ground type, speed, strength and radius");
    CHECK_TRUE(std::abs(first.position.x) < 1e-3f &&
                   std::abs(first.position.z) < 1e-3f,
               "BallLanded is positioned where the ball touched the ground");
  }

  {
    ecs::World world;
    PreparePhysics(world);
    PlaceFlatTerrain(world, TerrainMaterial::Fairway);
    PlaceBall(world, 50.0f, 0.0f);
    world.SetGlobal(ecs::Events<BallLanded>{});
    world.GetGlobal<ecs::Events<BallLanded>>()->Send(BallLanded{});
    ecs::RunSystem(world, MoveBalls, kFrameDt);
    CHECK_TRUE(world.GetGlobal<ecs::Events<BallLanded>>()->Empty(),
               "MoveBalls clears the events it writes at the start of each call");
  }

  {
    ecs::World world;
    PreparePhysics(world);
    PlaceFlatTerrain(world, TerrainMaterial::Water);
    const ecs::Entity ball = PlaceBall(world, 0.0f, 0.0f);
    GolfGameState state;
    state.ballEntity = ball;
    world.SetGlobal(state);

    ecs::RunSystem(world, MoveBalls, kFrameDt);
    const auto *hazards = world.GetGlobal<ecs::Events<BallStoppedInHazard>>();
    CHECK_TRUE(hazards && !hazards->Empty() &&
                   hazards->begin()->material == TerrainMaterial::Water,
               "A ball resting on water sends BallStoppedInHazard");
    CHECK_TRUE(world.GetGlobal<GolfGameState>()->isOB,
               "Game state is still updated by physics itself");
  }

  {
    ecs::World world;
    PreparePhysics(world);
    PlaceFlatTerrain(world, TerrainMaterial::Fairway);
    const ecs::Entity ball = PlaceBall(world, 0.1345f, 0.0f);
    world.Get<RigidBody>(ball)->velocity = {0.8f, 0.0f, 0.0f};
    GolfGameState state;
    state.ballEntity = ball;
    world.SetGlobal(state);

    int framesWithRoll = 0;
    bool moreThanOnePerFrame = false;
    bool firstChecked = false;
    constexpr int kFrames = 30;
    for (int frame = 0; frame < kFrames; ++frame) {
      ecs::RunSystem(world, MoveBalls, kFrameDt);
      const auto *rolls = world.GetGlobal<ecs::Events<BallRolled>>();
      int count = 0;
      for (const BallRolled &rolled : *rolls) {
        ++count;
        if (!firstChecked) {
          firstChecked = true;
          CHECK_TRUE(rolled.isGrounded &&
                         rolled.material == TerrainMaterial::Fairway,
                     "BallRolled reports a grounded ball and its ground type");
        }
      }
      if (count > 0) ++framesWithRoll;
      if (count > 1) moreThanOnePerFrame = true;
    }
    CHECK_TRUE(framesWithRoll > 0, "A rolling ball sends BallRolled");
    CHECK_TRUE(!moreThanOnePerFrame && framesWithRoll < kFrames,
               "BallRolled is sent at most once per frame and limited to 30Hz");
  }

  {
    ecs::World world;
    PlaceFlatTerrain(world, TerrainMaterial::Fairway);
    CHECK_TRUE(!ecs::RunSystem(world, MoveBalls, kFrameDt),
               "MoveBalls does not run before PreparePhysics");
    PreparePhysics(world);
    CHECK_TRUE(ecs::RunSystem(world, MoveBalls, kFrameDt),
               "MoveBalls runs after PreparePhysics");
  }

  std::cout << "All physics event tests passed!\n";
  return 0;
}
