#pragma once
/**
 * @file SkyboxRenderSystem.h
 * @brief スカイボックス描画システム
*/

#include "../../ecs/EntitiesWith.h"
#include "../components/Camera.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

namespace graphics {
class GraphicsDevice;
}
namespace resources {
class ResourceManager;
}

namespace game::systems {

/**
 * @brief スカイボックスレンダリング用グローバルステート
 * @details 空の状態は PrepareRendering が置き、GPU 資源は最初の描画で作る。
*/
struct SkyboxRenderState {
  Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer;
  Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
  Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> samplerState;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthStencilState;
  Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizerState;
  uint32_t indexCount = 0;
  bool initialized = false;
};

/**
 * @brief スカイボックスレンダリングシステム
 *
 * @details
 * - RenderSystemの前に呼び出す必要がある
 * - 深度テストはLESS_EQUALで深度書き込みは無効
 * - カリングは反転（内側からキューブを見る）
*/
void SkyboxRenderSystem(
    graphics::GraphicsDevice &graphics, resources::ResourceManager &resource,
    SkyboxRenderState &renderState,
    ecs::EntitiesWith<const components::Transform, const components::Camera>
        cameras,
    ecs::EntitiesWith<const components::Skybox> skyboxes);

} // namespace game::systems
