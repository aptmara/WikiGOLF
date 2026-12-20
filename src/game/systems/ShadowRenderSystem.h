#pragma once
/**
 * @file ShadowRenderSystem.h
 * @brief 平行光源用リアルタイムシャドウマップ描画
 */

#include "../../ecs/EntitiesWith.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/Transform.h"
#include "../../graphics/Shader.h"
#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

namespace graphics {
class GraphicsDevice;
}
namespace resources {
class ResourceManager;
}
namespace game::components {
struct GolfGameState;
}

namespace game::systems {

struct ShadowRenderState {
  graphics::Shader depthShader;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTexture;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaderResourceView;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> comparisonSampler;
  Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizerState;
  Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer;
  DirectX::XMMATRIX lightViewProjection = DirectX::XMMatrixIdentity();
  bool initialized = false;
  bool validThisFrame = false;
};

/**
 * @brief 平行光源のシャドウマップを描きます。
 * @param shadowState 影の GPU 資源（空の状態は PrepareRendering が置き、中身は最初の描画で作る）
 * @param golfState ボールを追う影の中心を決めるために読む（なければ描かない）
*/
void ShadowRenderSystem(
    graphics::GraphicsDevice &graphics, resources::ResourceManager &resource,
    ShadowRenderState &shadowState, const components::GolfGameState *golfState,
    ecs::EntitiesWith<const components::Transform> transforms,
    ecs::EntitiesWith<const components::Transform, const components::Camera>
        cameras,
    ecs::EntitiesWith<const components::Transform,
                      const components::MeshRenderer>
        meshes);

} // namespace game::systems
