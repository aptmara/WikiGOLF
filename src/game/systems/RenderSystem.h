#pragma once
/**
 * @file RenderSystem.h
 * @brief 描画システム（関数定義）
*/

#include "GrassFieldRenderer.h"
#include "ShadowRenderSystem.h"
#include "SkyboxRenderSystem.h"
#include "../../ecs/EntitiesWith.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include <DirectXMath.h>
#include <cstddef>
#include <d3d11.h>
#include <unordered_map>
#include <wrl/client.h>

namespace core {
class DisplaySettings;
}

namespace game::systems {

/** @brief メッシュ描画の GPU 資源と、フレームをまたぐ状態（ECS グローバル）*/
struct RenderState {
  Microsoft::WRL::ComPtr<ID3D11Buffer> cBuffer;
  Microsoft::WRL::ComPtr<ID3D11Buffer> golfCupBuffer;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> htmlTerrainSampler;
  Microsoft::WRL::ComPtr<ID3D11BlendState> alphaBlendState;
  Microsoft::WRL::ComPtr<ID3D11BlendState> multiplyBlendState;
  Microsoft::WRL::ComPtr<ID3D11BlendState> addBlendState;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilState> transparentDepthState;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthEqualState;
  Microsoft::WRL::ComPtr<ID3D11RasterizerState> twoSidedRasterizerState;
  Microsoft::WRL::ComPtr<ID3D11Buffer> instancedBuffer;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> instancedSRV;
  size_t instancedBufferSize = 0;
  // TAA/DLSS用: 速度バッファの定数、前フレームのワールド行列・時刻、テクスチャLODバイアス
  Microsoft::WRL::ComPtr<ID3D11Buffer> temporalBuffer;
  std::unordered_map<ecs::Entity, DirectX::XMFLOAT4X4> previousWorlds;
  float previousTime = -1.0f;
  float samplerMipBias = 0.0f;
  bool initialized = false; // GPU 資源を作り終えたか（空の状態は PrepareRendering が置く）
};

/**
 * @brief 描画が world に置く状態（RenderState・ShadowRenderState・SkyboxRenderState・
 *        GrassFieldRendererState）が無ければ、空の状態で置きます。
 * @details GPU 資源は最初の描画呼び出しの中で作る。影・空・メッシュの描画を呼ぶ直前に毎回呼ぶこと。
*/
void PrepareRendering(ecs::World &world);

/**
 * @brief 描画システム関数
 * @details 呼ぶ側の引数（graphics 〜 time）の後ろは ecs::RunSystem が world から渡す。
 * @param displaySettings 芝の画質プリセットの取得元（なければ既定）
 * @param time ゲーム開始からの経過時間（秒）
 * @param shadow 影の描画結果（なければ影なし）
*/
void RenderSystem(
    graphics::GraphicsDevice &graphics, resources::ResourceManager &resource,
    const core::DisplaySettings *displaySettings, float time,
    RenderState &state, const ShadowRenderState *shadow,
    SkyboxRenderState &skybox, GrassFieldRendererState &grass,
    const components::GolfGameState *golf,
    const components::GrassFieldSource *grassSource,
    const components::TitleGrassGust *titleGust,
    const components::GrassTrampleInput *trample,
    const components::GrassImpulseEvents *impulses,
    ecs::EntitiesWith<const components::Transform, const components::Camera>
        cameras,
    ecs::EntitiesWith<const components::Skybox> skyboxes,
    ecs::EntitiesWith<const components::Transform, const components::MeshRenderer>
        meshes,
    ecs::EntitiesWith<const components::Wall> walls,
    ecs::EntitiesWith<const components::TerrainObject> terrainObjects,
    ecs::EntitiesWith<const components::HoleFlag> holeFlags,
    ecs::EntitiesWith<const components::Transform, const components::GolfHole>
        holes);

/** @brief タイトルのポータル用に、オフスクリーンへ同じシーンを描く*/
void RenderPortalScene(
    graphics::GraphicsDevice &graphics, resources::ResourceManager &resource,
    const core::DisplaySettings *displaySettings, float time,
    RenderState &state, const ShadowRenderState *shadow,
    SkyboxRenderState &skybox, GrassFieldRendererState &grass,
    const components::GolfGameState *golf,
    const components::GrassFieldSource *grassSource,
    const components::TitleGrassGust *titleGust,
    const components::GrassTrampleInput *trample,
    const components::GrassImpulseEvents *impulses,
    ecs::EntitiesWith<const components::Transform, const components::Camera>
        cameras,
    ecs::EntitiesWith<const components::Skybox> skyboxes,
    ecs::EntitiesWith<const components::Transform, const components::MeshRenderer>
        meshes,
    ecs::EntitiesWith<const components::Wall> walls,
    ecs::EntitiesWith<const components::TerrainObject> terrainObjects,
    ecs::EntitiesWith<const components::HoleFlag> holeFlags,
    ecs::EntitiesWith<const components::Transform, const components::GolfHole>
        holes);

} // namespace game::systems
