#pragma once

#include "DebugGameplayCheckpoint.h"
#include <string>

namespace ecs {
class World;
}

namespace game::debug {

class DebugCheckpointInspector {
public:
  void Draw(ecs::World &world);

private:
  DebugGameplayCheckpoint m_checkpoint;
  std::string m_result;
};

} // namespace game::debug
