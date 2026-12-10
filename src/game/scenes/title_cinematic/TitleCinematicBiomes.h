#pragma once

#include "../../../ecs/Entity.h"
#include <DirectXMath.h>
#include <array>
#include <utility>
#include <vector>

namespace core { struct GameContext; }
namespace ecs { class EntityOwner; }

namespace game::scenes::title_cinematic {

class TitleCinematicBiomes {
public:
  void Initialize(core::GameContext &ctx, ecs::EntityOwner &owner,
                  ecs::Entity skybox, const std::vector<ecs::Entity> &foliage);
  void Update(core::GameContext &ctx, float t, const DirectX::XMFLOAT3 &camera,
              const DirectX::XMFLOAT4 &rotation);
  void Reset(core::GameContext &ctx);

private:
  std::array<ecs::Entity, 160> m_particles{};
  std::vector<std::pair<ecs::Entity, DirectX::XMFLOAT4>> m_foliage;
  ecs::Entity m_skybox = 0;
  float m_skyBrightness = 1.0f;
  float m_skySaturation = 1.0f;
  DirectX::XMFLOAT4 m_skyTint{1.0f, 1.0f, 1.0f, 1.0f};
};

} // namespace game::scenes::title_cinematic
