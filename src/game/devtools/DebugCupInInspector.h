#pragma once

namespace ecs {
class World;
}

namespace game::debug {

struct DebugColliderSettings;

void DrawCupInInspector(ecs::World &world,
                        DebugColliderSettings &colliderSettings);

} // namespace game::debug
