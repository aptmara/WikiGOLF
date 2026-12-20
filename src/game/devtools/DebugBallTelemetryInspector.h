#pragma once

#include "DebugBallTelemetryHistory.h"

namespace ecs {
class World;
}

namespace game::debug {

class DebugBallTelemetryInspector {
public:
  void Update(ecs::World &world, bool simulationAdvanced);
  void Draw();

private:
  DebugBallTelemetryHistory m_history;
};

} // namespace game::debug
