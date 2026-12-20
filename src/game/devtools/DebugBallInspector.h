#pragma once

#include "DebugBallPhysicsTuning.h"
#include <DirectXMath.h>
#include <string>

namespace ecs {
class World;
}

namespace game::debug {

class DebugBallInspector {
public:
  void Draw(ecs::World &world);

private:
  DirectX::XMFLOAT3 m_target{};
  bool m_hasTarget = false;
  bool m_resetMotion = true;
  std::string m_result;
  DebugBallPhysicsValues m_physics;
  bool m_hasPhysics = false;
  DirectX::XMFLOAT3 m_impulse{};
};

} // namespace game::debug
