#pragma once

#include <cstdint>

namespace ecs {
class World;
}

namespace game::debug {

struct DebugColliderSettings;

class DebugEntityInspector {
public:
  void Draw(ecs::World &world, DebugColliderSettings &colliderSettings);

private:
  uint32_t m_entity = 0;
};

} // namespace game::debug
