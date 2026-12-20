/**
 * @file RenderSystem.cpp
 * @brief RenderSystem の実装
*/

#include "RenderSystem.h"
#include "GrassFieldRenderer.h"
#include "ShadowRenderSystem.h"
#include "SkyboxRenderSystem.h"
#include "../../core/Logger.h"
#include "../../core/Profiler.h"
#include "../../ecs/World.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../resources/ResourceManager.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include <DirectXCollision.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <DirectXMath.h>
#include <chrono>
#include <d3d11.h>
#include <wrl/client.h>
#include <unordered_map>

using Microsoft::WRL::ComPtr;
using namespace DirectX;

namespace game::systems {

struct VSConstants {
  XMMATRIX world;
  XMMATRIX view;
  XMMATRIX projection;
  XMFLOAT4 materialColor;
  XMFLOAT4
      materialFlags; // マテリアルフラグ。x:テクスチャ有無、y:法線マップ有無、z:カスタムフラグx、w:カスタムフラグy
  XMFLOAT4 lightDir;
  XMFLOAT4 cameraPos;
  XMMATRIX shadowViewProjection;
  XMFLOAT4 shadowParams;
  XMFLOAT4 articleOverlayUv; // TerrainPS 用: 記事テクスチャの UV 変換（W未使用。X が 0 なら記事なし）
};

// 地形に乗算で重ねる記事テクスチャのスロット（TerrainPS の t2 / s2）
constexpr UINT kArticleOverlaySlot = 2;

// GolfCupClip.hlsli の GolfCupBuffer と同じレイアウト
constexpr size_t kGolfCupClipMaxCount = 32;
struct GolfCupClipConstants {
  XMFLOAT4 cups[kGolfCupClipMaxCount]; // xyz: 縁の中心、w: 開口半径
  XMFLOAT4 info;                       // x: 有効数
};
constexpr UINT kGolfCupClipSlot = 3;
constexpr float kGolfCupClipMaxDistance = 150.0f;

// TemporalVelocity.hlsli の TemporalConstants と同じレイアウト
struct TemporalConstants {
  XMMATRIX prevViewProjection; // 前フレームのView*Projection（ジッター無し・転置済み）
  XMFLOAT4 jitterUv;           // xy: ジッター(UV)、zw: 1/描画解像度
  XMFLOAT4 params;             // x: 前フレームの経過時間、y: 速度出力有効(1/0)
};
constexpr UINT kTemporalSlot = 6;

namespace {

/**
 * @brief メッシュ用テクスチャサンプラーを作成します。
 * @param mipBias 描画解像度を下げて出力解像度へ復元する場合の負のLODバイアス
 */
void CreateTextureSamplers(ID3D11Device *device, RenderState &state,
                           float mipBias) {
  D3D11_SAMPLER_DESC sampDesc = {};
  sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
  sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
  sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
  sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
  sampDesc.MipLODBias = mipBias;
  sampDesc.MinLOD = 0;
  sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
  state.sampler.Reset();
  device->CreateSamplerState(&sampDesc, &state.sampler);

  D3D11_SAMPLER_DESC htmlTerrainSamplerDesc = sampDesc;
  htmlTerrainSamplerDesc.Filter = D3D11_FILTER_ANISOTROPIC;
  htmlTerrainSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
  htmlTerrainSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
  htmlTerrainSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  htmlTerrainSamplerDesc.MaxAnisotropy = 8;
  state.htmlTerrainSampler.Reset();
  device->CreateSamplerState(&htmlTerrainSamplerDesc, &state.htmlTerrainSampler);
  state.samplerMipBias = mipBias;
}

} // namespace

/**
 * @brief 1フレーム分の描画負荷を集計します。
*/
struct RenderFrameStats {
  size_t candidates = 0;
  size_t visibleCandidates = 0;
  size_t drawn = 0;
  size_t opaqueDrawn = 0;
  size_t transparentDrawn = 0;
  size_t texturedDrawn = 0;
  size_t normalMappedDrawn = 0;
  size_t terrainDrawn = 0;
  size_t holeFlagDrawn = 0;
  size_t invisibleSkipped = 0;
  size_t alphaSkipped = 0;
  size_t transparentDistanceSkipped = 0;
  size_t lodDistanceSkipped = 0;
  size_t frustumSkipped = 0;
  size_t missingResourceSkipped = 0;
  size_t drawCalls = 0;
  size_t instancedDrawCalls = 0;
  size_t nonInstancedDrawCalls = 0;
};

/** @brief 描画が読む部品（どれも読むだけ）*/
struct SceneEntities {
  ecs::EntitiesWith<const components::Transform, const components::Camera>
      cameras;
  ecs::EntitiesWith<const components::Skybox> skyboxes;
  ecs::EntitiesWith<const components::Transform, const components::MeshRenderer>
      meshes;
  ecs::EntitiesWith<const components::Wall> walls;
  ecs::EntitiesWith<const components::TerrainObject> terrainObjects;
  ecs::EntitiesWith<const components::HoleFlag> holeFlags;
  ecs::EntitiesWith<const components::Transform, const components::GolfHole>
      holes;
};

/** @brief 描画が使う共有データ（状態は書き込み、それ以外は読むだけ）*/
struct SceneGlobals {
  RenderState &state;
  const ShadowRenderState *shadow;
  SkyboxRenderState &skybox;
  GrassFieldRendererState &grass;
  const components::GolfGameState *golf;
  GrassFieldInputs grassInputs;
};

static void RenderScene(graphics::GraphicsDevice &graphics,
                        resources::ResourceManager &resource,
                        const core::DisplaySettings *displaySettings,
                        float time, bool offscreen, const SceneGlobals &globals,
                        const SceneEntities &entities) {
  PROFILE_SCOPE("RenderSystem.Total");
  static auto s_lastStatsLogAt = std::chrono::steady_clock::time_point::min();
  static auto s_lastSlowStatsLogAt =
      std::chrono::steady_clock::time_point::min();
  static uint64_t s_frameIndex = 0;
  const auto frameStartedAt = std::chrono::steady_clock::now();
  ++s_frameIndex;

  auto *device = graphics.GetDevice();
  auto *context = graphics.GetContext();
  RenderFrameStats stats;

  // 定数バッファ等の取得または作成（Global Dataを使用）
  auto *state = &globals.state;
  if (!state->initialized) {
    RenderState &newState = *state;
    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = sizeof(VSConstants);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&desc, nullptr, &newState.cBuffer);

    D3D11_BUFFER_DESC cupDesc = desc;
    cupDesc.ByteWidth = sizeof(GolfCupClipConstants);
    device->CreateBuffer(&cupDesc, nullptr, &newState.golfCupBuffer);

    D3D11_BUFFER_DESC temporalDesc = desc;
    temporalDesc.ByteWidth = sizeof(TemporalConstants);
    device->CreateBuffer(&temporalDesc, nullptr, &newState.temporalBuffer);

    // サンプラーステート作成
    CreateTextureSamplers(device, newState, graphics.GetTextureMipBias());

    // ブレンドステート作成（半透明対応）。
    // 半透明物は背後の物体の速度を上書きしないよう、速度バッファ(RT1)へは書き込まない。
    D3D11_BLEND_DESC blendDesc = {};
    blendDesc.AlphaToCoverageEnable = FALSE;
    blendDesc.IndependentBlendEnable = TRUE;
    for (UINT i = 1; i < 8; ++i) {
      auto &target = blendDesc.RenderTarget[i];
      target.BlendEnable = FALSE;
      target.SrcBlend = D3D11_BLEND_ONE;
      target.DestBlend = D3D11_BLEND_ZERO;
      target.BlendOp = D3D11_BLEND_OP_ADD;
      target.SrcBlendAlpha = D3D11_BLEND_ONE;
      target.DestBlendAlpha = D3D11_BLEND_ZERO;
      target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
      target.RenderTargetWriteMask = 0;
    }
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask =
        D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&blendDesc, &newState.alphaBlendState);

    // 乗算ブレンド
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
    device->CreateBlendState(&blendDesc, &newState.multiplyBlendState);

    // 加算ブレンド
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    device->CreateBlendState(&blendDesc, &newState.addBlendState);

    D3D11_DEPTH_STENCIL_DESC transparentDepthDesc = {};
    transparentDepthDesc.DepthEnable = TRUE;
    transparentDepthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    transparentDepthDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    device->CreateDepthStencilState(&transparentDepthDesc,
                                   &newState.transparentDepthState);

    // 地形の本描画: 先に深度だけ書いたので、深度が一致する画素だけを塗る
    D3D11_DEPTH_STENCIL_DESC depthEqualDesc = {};
    depthEqualDesc.DepthEnable = TRUE;
    depthEqualDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depthEqualDesc.DepthFunc = D3D11_COMPARISON_EQUAL;
    device->CreateDepthStencilState(&depthEqualDesc,
                                   &newState.depthEqualState);

    D3D11_RASTERIZER_DESC rasterizerDesc = {};
    rasterizerDesc.FillMode = D3D11_FILL_SOLID;
    rasterizerDesc.CullMode = D3D11_CULL_NONE;
    rasterizerDesc.FrontCounterClockwise = FALSE;
    rasterizerDesc.DepthClipEnable = TRUE;
    device->CreateRasterizerState(&rasterizerDesc,
                                  &newState.twoSidedRasterizerState);

    newState.initialized = true;
  }

  // カメラ情報の取得
  XMMATRIX view = XMMatrixIdentity();
  XMMATRIX proj = XMMatrixIdentity();
  XMFLOAT4 camPos = {0, 0, 0, 1};

  float speedFactor = 0.0f;
  float windYaw = 0.0f;
  const auto *golfState = globals.golf;
  if (golfState) {
    speedFactor = std::clamp(golfState->windSpeed / 12.0f, 0.0f, 1.0f);
    windYaw = std::atan2(golfState->windDirection.y, golfState->windDirection.x);
  }

  bool cameraFound = false;
  entities.cameras.Each(
      [&](ecs::Entity, const components::Transform &t, const components::Camera &c) {
        if (c.isMainCamera || !cameraFound) {
          view = c.GetViewMatrix(t);
          // アスペクト比はウィンドウリサイズ・解像度変更に追従させるため、
          // カメラコンポーネントの保存値ではなく現在の実描画サイズから都度計算する。
          proj = XMMatrixPerspectiveFovLH(c.fov, graphics.GetAspectRatio(),
                                          c.nearZ, c.farZ);
          // w成分はどのシェーダーでも位置として使われないため、
          // マップビュー中に距離フォグを無効化するフラグとして流用する
          // (1.0=通常のフォグ有効, 0.0=マップビュー中でフォグ無効)。
          const float fogEnabledFlag =
              (golfState && golfState->isMapView) ? 0.0f : 1.0f;
          camPos = {t.position.x, t.position.y, t.position.z, fogEnabledFlag};
          cameraFound = true;
        }
      });

  if (!cameraFound) {
    // フォールバックカメラ
    view = XMMatrixLookAtLH(XMVectorSet(0, 0, -5, 1), XMVectorSet(0, 0, 0, 1),
                            XMVectorSet(0, 1, 0, 0));
    proj = XMMatrixPerspectiveFovLH(XM_PIDIV4, graphics.GetAspectRatio(),
                                    0.01f, 100.0f);
  }

  DirectX::BoundingFrustum viewFrustum;
  DirectX::BoundingFrustum worldFrustum;
  DirectX::BoundingFrustum::CreateFromMatrix(viewFrustum, proj);
  XMVECTOR inverseViewDeterminant;
  const XMMATRIX inverseView = XMMatrixInverse(&inverseViewDeterminant, view);
  viewFrustum.Transform(worldFrustum, inverseView);

  // TAA/DLSS: 再投影用にジッター無しの行列を登録してから、描画用の投影行列だけを
  // サブピクセルずらす（カリングは上で未ジッター行列を使用済み）。
  const XMMATRIX cullViewProjection = view * proj;
  if (!offscreen) {
    graphics.SetTemporalCameraViewProjection(cullViewProjection);
    graphics.ApplyProjectionJitter(proj);
  }
  const XMMATRIX jitteredViewProjection = view * proj;

  // 描画解像度を下げて復元する場合は、テクスチャを出力解像度相当の細かさで読む
  const float mipBias = graphics.GetTextureMipBias();
  if (std::abs(mipBias - state->samplerMipBias) > 0.001f) {
    CreateTextureSamplers(device, *state, mipBias);
  }

  // 速度バッファ用の定数（前フレームの行列・時刻、ジッター）
  const auto temporal = graphics.GetTemporalShaderConstants();
  if (state->previousTime < 0.0f) {
    state->previousTime = time;
  }
  if (state->temporalBuffer) {
    D3D11_MAPPED_SUBRESOURCE mappedTemporal;
    if (SUCCEEDED(context->Map(state->temporalBuffer.Get(), 0,
                               D3D11_MAP_WRITE_DISCARD, 0, &mappedTemporal))) {
      auto *constants = static_cast<TemporalConstants *>(mappedTemporal.pData);
      constants->prevViewProjection = XMMatrixTranspose(temporal.prevViewProjection);
      constants->jitterUv = temporal.jitterUv;
      constants->params = XMFLOAT4(state->previousTime,
                                   temporal.velocityEnabled ? 1.0f : 0.0f, 0, 0);
      context->Unmap(state->temporalBuffer.Get(), 0);
    }
    context->VSSetConstantBuffers(kTemporalSlot, 1,
                                  state->temporalBuffer.GetAddressOf());
    context->PSSetConstantBuffers(kTemporalSlot, 1,
                                  state->temporalBuffer.GetAddressOf());
  }
  if (!offscreen) state->previousTime = time;

  // 前フレームのワールド行列（エンティティ単位）。今フレームに描いたものだけを次へ残す
  std::unordered_map<ecs::Entity, XMFLOAT4X4> currentWorlds;
  const bool tracksPreviousWorlds = !offscreen && temporal.velocityEnabled;
  if (tracksPreviousWorlds) {
    currentWorlds.reserve(state->previousWorlds.size());
  }
  auto previousWorldOf = [&](ecs::Entity entity, const XMMATRIX &worldMatrix) {
    if (!tracksPreviousWorlds) {
      return worldMatrix;
    }
    XMFLOAT4X4 stored;
    XMStoreFloat4x4(&stored, worldMatrix);
    currentWorlds[entity] = stored;
    const auto it = state->previousWorlds.find(entity);
    if (it == state->previousWorlds.end()) {
      return worldMatrix; // 初登場の物体は動いていないものとして扱う
    }
    return XMLoadFloat4x4(&it->second);
  };

  // 今フレームでくり抜くカップ（地形タイルごとに、掛かるかどうかを判定するのに使う）
  std::vector<XMFLOAT4> activeCups;

  // カップの開口部（地形・オーバーレイ・芝をくり抜く円）をカメラに近い順に設定する
  if (state->golfCupBuffer) {
    PROFILE_SCOPE("RenderSystem.GolfCupClip");
    struct CupCandidate {
      float distanceSq;
      XMFLOAT4 cup;
    };
    std::vector<CupCandidate> candidates;
    if (golfState) {
      candidates.reserve(golfState->holes.size());
      for (uint32_t id : golfState->holes) {
        const ecs::Entity holeEntity = static_cast<ecs::Entity>(id);
        const auto *holeTransform = entities.holes.Get<const components::Transform>(holeEntity);
        const auto *hole = entities.holes.Get<const components::GolfHole>(holeEntity);
        if (!holeTransform || !hole) {
          continue;
        }
        const float dx = holeTransform->position.x - camPos.x;
        const float dz = holeTransform->position.z - camPos.z;
        const float distanceSq = dx * dx + dz * dz;
        if (distanceSq > kGolfCupClipMaxDistance * kGolfCupClipMaxDistance) {
          continue;
        }
        candidates.push_back(
            {distanceSq,
             XMFLOAT4(holeTransform->position.x, holeTransform->position.y,
                      holeTransform->position.z, hole->radius)});
      }
    }
    const size_t cupCount = std::min(candidates.size(), kGolfCupClipMaxCount);
    std::partial_sort(candidates.begin(), candidates.begin() + cupCount,
                      candidates.end(),
                      [](const CupCandidate &a, const CupCandidate &b) {
                        return a.distanceSq < b.distanceSq;
                      });
    activeCups.reserve(cupCount);
    for (size_t i = 0; i < cupCount; ++i) {
      activeCups.push_back(candidates[i].cup);
    }

    D3D11_MAPPED_SUBRESOURCE mappedCups;
    if (SUCCEEDED(context->Map(state->golfCupBuffer.Get(), 0,
                               D3D11_MAP_WRITE_DISCARD, 0, &mappedCups))) {
      auto *constants = static_cast<GolfCupClipConstants *>(mappedCups.pData);
      for (size_t i = 0; i < kGolfCupClipMaxCount; ++i) {
        constants->cups[i] =
            i < cupCount ? candidates[i].cup : XMFLOAT4(0, 0, 0, 0);
      }
      constants->info = XMFLOAT4(static_cast<float>(cupCount), 0, 0, 0);
      context->Unmap(state->golfCupBuffer.Get(), 0);
    }
    context->VSSetConstantBuffers(kGolfCupClipSlot, 1,
                                  state->golfCupBuffer.GetAddressOf());
    context->PSSetConstantBuffers(kGolfCupClipSlot, 1,
                                  state->golfCupBuffer.GetAddressOf());
  }

  // 転置（HLSLは列優先）
  view = XMMatrixTranspose(view);
  proj = XMMatrixTranspose(proj);

  // インスタンス化対応シェーダーのハンドル取得
  auto basicHandle = resource.FindShader("Basic");
  auto particleHandle = resource.FindShader("Particle");
  auto trailHandle = resource.FindShader("Trail");
  auto shotGuideHandle = resource.FindShader("ShotGuide"); // ショット予測表示
  auto particleQuad = resource.LoadMesh("builtin/quad");
  auto flagClothHandle = resource.FindShader("FlagCloth");
  auto terrainHandle = resource.FindShader("Terrain");
  // 地形の深度だけを書くパス。頂点シェーダーは本描画と同じものを使い、深度を一致させる。
  // TerrainPS はカップのくり抜きをしないので、地形があるときは必ず用意する。
  // カップに掛かるタイルはくり抜き付き（TerrainDepth）、それ以外は何もしない版（TerrainDepthFast）。
  auto terrainDepthHandle = resource.FindShader("TerrainDepth");
  auto terrainDepthFastHandle = resource.FindShader("TerrainDepthFast");
  if (resource.GetShader(terrainHandle)) {
    if (!resource.GetShader(terrainDepthHandle)) {
      terrainDepthHandle = resource.LoadShader(
          "TerrainDepth", L"Assets/shaders/TerrainVS.hlsl",
          L"Assets/shaders/TerrainDepthPS.hlsl");
    }
    if (!resource.GetShader(terrainDepthFastHandle)) {
      terrainDepthFastHandle = resource.LoadShader(
          "TerrainDepthFast", L"Assets/shaders/TerrainVS.hlsl",
          L"Assets/shaders/TerrainDepthFastPS.hlsl");
    }
  }
  const bool terrainDepthPrepassEnabled =
      resource.GetShader(terrainHandle) &&
      resource.GetShader(terrainDepthHandle) &&
      resource.GetShader(terrainDepthFastHandle) && state->depthEqualState;
  // GolfBall と Unlit は BasicVS.hlsl をそのまま使うピクセルシェーダーのみの派生なので、
  // Basic と同じくインスタンス化対応として扱う必要がある（含めないと
  // g_instances がバインドされない非インスタンス経路に落ち、実質描画されない）。
  auto golfBallHandle = resource.FindShader("GolfBall");
  const auto unlitHandle = resource.FindShader("Unlit"); // リザルトの花火
  const auto wallHandle = resource.FindShader("Wall");     // GPU 計測の分類用
  const auto paperHandle = resource.FindShader("ArticlePaper");
  const auto *shadowState = globals.shadow;
  const bool shadowEnabled =
      shadowState && shadowState->validThisFrame &&
      shadowState->shaderResourceView && shadowState->comparisonSampler;
  const XMMATRIX shadowViewProjection =
      shadowEnabled ? XMMatrixTranspose(shadowState->lightViewProjection)
                    : XMMatrixIdentity();
  ID3D11ShaderResourceView *skyboxCubemapSRV = nullptr;
  entities.skyboxes.Each(
      [&](ecs::Entity, const components::Skybox &sb) {
        if (!skyboxCubemapSRV && sb.isVisible && sb.cubemapSRV) {
          skyboxCubemapSRV = sb.cubemapSRV.Get();
        }
      });

  // インスタンス構造体の定義
  // BasicVS/FlagVS/ParticleVS/TrailVS の InstanceData と同じレイアウト
  struct InstanceData {
    XMFLOAT4X4 world;
    XMFLOAT4 color;
    XMFLOAT4 flags;
    XMFLOAT4X4 prevWorld; // 前フレームのワールド行列（速度バッファ用）
  };

  // バケットキーの定義
  struct RenderKey {
    resources::MeshHandle mesh;
    resources::ShaderHandle shader;
    ID3D11ShaderResourceView *textureSRV = nullptr;
    ID3D11ShaderResourceView *normalMapSRV = nullptr;
    ID3D11ShaderResourceView *articleOverlaySRV = nullptr;
    components::BlendMode blendMode;
    bool isTransparent;
    bool twoSided = false;
    bool usesHtmlTerrainSampler = false;
    bool terrainCupClip = false; // 地形の深度パスでカップのくり抜きが要るか
    bool drawsInFront = false;

    bool operator==(const RenderKey &o) const {
      return mesh == o.mesh && shader == o.shader &&
             textureSRV == o.textureSRV && normalMapSRV == o.normalMapSRV &&
             articleOverlaySRV == o.articleOverlaySRV &&
             terrainCupClip == o.terrainCupClip &&
             blendMode == o.blendMode && isTransparent == o.isTransparent &&
             twoSided == o.twoSided &&
             usesHtmlTerrainSampler == o.usesHtmlTerrainSampler &&
             drawsInFront == o.drawsInFront;
    }
  };

  // ハッシュ関数の定義
  struct RenderKeyHash {
    size_t operator()(const RenderKey &k) const {
      size_t h = 17;
      h = h * 31 + k.mesh.index;
      h = h * 31 + k.mesh.generation;
      h = h * 31 + k.shader.index;
      h = h * 31 + k.shader.generation;
      h = h * 31 + reinterpret_cast<size_t>(k.textureSRV);
      h = h * 31 + reinterpret_cast<size_t>(k.normalMapSRV);
      h = h * 31 + reinterpret_cast<size_t>(k.articleOverlaySRV);
      h = h * 31 + static_cast<size_t>(k.blendMode);
      h = h * 31 + (k.isTransparent ? 1 : 0);
      h = h * 31 + (k.twoSided ? 1 : 0);
      h = h * 31 + (k.usesHtmlTerrainSampler ? 1 : 0);
      h = h * 31 + (k.terrainCupClip ? 1 : 0);
      h = h * 31 + (k.drawsInFront ? 1 : 0);
      return h;
    }
  };

  struct RenderInstance {
    ecs::Entity entity;
    XMMATRIX worldMatrix;
    XMMATRIX prevWorldMatrix;
    XMFLOAT4 color;
    XMFLOAT4 flags;
    XMFLOAT4 articleOverlayUv = {0, 0, 0, 0};
    float viewDepth = 0.0f;
  };

  std::unordered_map<RenderKey, std::vector<RenderInstance>, RenderKeyHash> opaqueBuckets;
  std::unordered_map<RenderKey, std::vector<RenderInstance>, RenderKeyHash> transparentBuckets;
  // 他の物より手前に描く物。不透明・半透明の後に、深度を手前へ詰めて描く
  std::unordered_map<RenderKey, std::vector<RenderInstance>, RenderKeyHash> inFrontBuckets;

  auto reserveAdditionalInstances = [](auto &instances,
                                       size_t additionalCount) {
    const size_t requiredCapacity = instances.size() + additionalCount;
    if (requiredCapacity <= instances.capacity()) {
      return;
    }
    const size_t grownCapacity = instances.capacity() == 0
                                     ? requiredCapacity
                                     : instances.capacity() * 2;
    instances.reserve(std::max(requiredCapacity, grownCapacity));
  };

  // 構造化バッファの生成・リサイズ関数
  auto checkInstancedBuffer = [&](size_t requiredCount) {
    if (requiredCount <= state->instancedBufferSize && state->instancedBuffer) {
      return;
    }
    size_t newSize = state->instancedBufferSize == 0 ? 8192 : state->instancedBufferSize * 2;
    while (newSize < requiredCount) {
      newSize *= 2;
    }

    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = static_cast<UINT>(sizeof(InstanceData) * newSize);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(InstanceData);

    ComPtr<ID3D11Buffer> newBuffer;
    HRESULT hr = device->CreateBuffer(&desc, nullptr, &newBuffer);
    if (FAILED(hr)) {
      LOG_ERROR("RenderSystem", "Failed to create structured buffer (size={})", newSize);
      return;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Buffer.NumElements = static_cast<UINT>(newSize);

    ComPtr<ID3D11ShaderResourceView> newSRV;
    hr = device->CreateShaderResourceView(newBuffer.Get(), &srvDesc, &newSRV);
    if (FAILED(hr)) {
      LOG_ERROR("RenderSystem", "Failed to create SRV for structured buffer");
      return;
    }

    state->instancedBuffer = newBuffer;
    state->instancedSRV = newSRV;
    state->instancedBufferSize = newSize;
  };

  // 全オブジェクトをクエリしてバケットに分類
  {
    PROFILE_SCOPE("RenderSystem.CollectAndBucket");
    entities.meshes.Each(
      [&](ecs::Entity e, const components::Transform &t, const components::MeshRenderer &r) {
        ++stats.candidates;
        if (!r.isVisible || !r.drawInMainPass) {
          ++stats.invisibleSkipped;
          return;
        }
        ++stats.visibleCandidates;

        // ステージ外周壁はカメラのすぐ側まで迫るため、視錐台/距離カリングで
        // 誤って消えないよう常時候補に残す（裏面カリングのみ通常通り効かせる）
        const bool isBoundaryWall = entities.walls.Contains(e);

        const float dx = t.position.x - camPos.x;
        const float dy = t.position.y - camPos.y;
        const float dz = t.position.z - camPos.z;
        const float distSq = dx * dx + dy * dy + dz * dz;

        if (!isBoundaryWall && r.maxDrawDistance > 0.0f &&
            distSq > r.maxDrawDistance * r.maxDrawDistance) {
          ++stats.lodDistanceSkipped;
          return;
        }

        auto *candidateMesh = resource.GetMesh(r.mesh);
        if (!candidateMesh || !candidateMesh->IsValid()) {
          ++stats.missingResourceSkipped;
          return;
        }

        DirectX::BoundingSphere worldBounds;
        candidateMesh->GetBounds().Transform(worldBounds, t.GetWorldMatrix());
        worldBounds.Radius *= std::max(1.0f, r.boundsScale);
        if (!isBoundaryWall &&
            worldFrustum.Contains(worldBounds) == DirectX::DISJOINT) {
          ++stats.frustumSkipped;
          return;
        }

        if (r.isTransparent) {
          if (r.color.w <= 0.01f) {
            ++stats.alphaSkipped;
            return;
          }
          const bool keepsReadableOverlay =
              entities.terrainObjects.Contains(e) &&
              r.blendMode == components::BlendMode::Multiply;
          if (!isBoundaryWall && distSq > 220.0f * 220.0f &&
              !r.keepsVisibleAtDistance &&
              !entities.holeFlags.Contains(e) && !keepsReadableOverlay) {
            ++stats.transparentDistanceSkipped;
            return;
          }
        }

        RenderKey key;
        key.mesh = r.mesh;
        key.shader = r.shader;
        key.textureSRV = r.textureSRV.Get();
        key.normalMapSRV = r.normalMapSRV.Get();
        key.articleOverlaySRV =
            r.shader == terrainHandle ? r.articleOverlaySRV.Get() : nullptr;
        if (r.shader == terrainHandle) {
          const auto &b = r.terrainBoundsXZ;
          if (b.z <= b.x || b.w <= b.y) {
            key.terrainCupClip = !activeCups.empty(); // 範囲が分からないときは安全側
          } else {
            for (const auto &cup : activeCups) {
              const float margin = cup.w + 0.5f;
              if (cup.x + margin >= b.x && cup.x - margin <= b.z &&
                  cup.z + margin >= b.y && cup.z - margin <= b.w) {
                key.terrainCupClip = true;
                break;
              }
            }
          }
        }
        key.blendMode = r.blendMode;
        key.isTransparent = r.isTransparent;
        key.twoSided = r.twoSided;
        key.usesHtmlTerrainSampler =
            entities.terrainObjects.Contains(e) &&
            r.blendMode == components::BlendMode::Multiply && r.hasTexture &&
            r.textureSRV;

        RenderInstance inst;
        inst.entity = e;
        inst.worldMatrix = t.GetWorldMatrix();
        inst.prevWorldMatrix = previousWorldOf(e, inst.worldMatrix);
        inst.color = r.color;
        inst.articleOverlayUv = r.articleOverlayUv;
        inst.viewDepth = XMVectorGetZ(XMVector3TransformCoord(
            XMLoadFloat3(&t.position), XMMatrixTranspose(view)));

        const bool hasDiffuse = r.hasTexture && r.textureSRV;
        const bool hasNormal = r.hasNormalMap && r.normalMapSRV;
        float diffFlag = hasDiffuse ? 1.0f : 0.0f;
        float normFlag = hasNormal ? 1.0f : 0.0f;

        if (entities.holeFlags.Contains(e)) {
          const auto *flag = entities.holeFlags.Get<const components::HoleFlag>(e);
          inst.flags = XMFLOAT4(
              flag->phase,
              flag->amplitude,
              speedFactor,
              windYaw + flag->yawOffset
          );
        } else {
          inst.flags = XMFLOAT4(
              diffFlag,
              normFlag,
              r.customFlags.x,
              r.customFlags.y
          );
        }
        if (r.shader == basicHandle) {
          // BasicVS の Flags.w はビット相当の値として使う。立っているフラグの値の合計を渡す。
          // 値は Assets/shaders/BasicInstanceFlags.hlsli の kBasicFlag* と揃える。
          constexpr float kBasicFlagCupClip = 1.0f;    // カップ開口部のくり抜き
          constexpr float kBasicFlagDitherFade = 2.0f; // ドット状ディザーフェード
          inst.flags.w = (r.clipsGolfCupOpening ? kBasicFlagCupClip : 0.0f) +
                         (r.usesDitherFade ? kBasicFlagDitherFade : 0.0f);
        }
        if (r.shader == particleHandle && r.mesh == particleQuad) {
          inst.flags.x = 1.0f; // テクスチャを使わない粒子ではビルボード指定。
          key.twoSided = true;
        }
        if (r.shader == trailHandle || r.shader == shotGuideHandle) {
          key.twoSided = true;
        }

        key.drawsInFront = r.drawsInFront;
        if (r.drawsInFront) {
          inFrontBuckets[key].push_back(inst);
        } else if (r.isTransparent) {
          transparentBuckets[key].push_back(inst);
        } else {
          opaqueBuckets[key].push_back(inst);
        }
      });
  }

  // バケットごとの描画関数
  // depthPrepass=true: 地形の深度だけを書く（TerrainDepth シェーダー、色は書かない）
  auto DrawBucket = [&](const RenderKey &key, const std::vector<RenderInstance> &instances,
                        bool depthPrepass = false) {
    if (instances.empty()) return;

    auto *mesh = resource.GetMesh(key.mesh);
    auto *shader = resource.GetShader(
        !depthPrepass ? key.shader
        : key.terrainCupClip ? terrainDepthHandle
                             : terrainDepthFastHandle);

    if (!mesh || !shader) {
      stats.missingResourceSkipped += instances.size();
      return;
    }

    ID3D11DepthStencilState *depthState = nullptr;
    if (key.isTransparent) {
      depthState = state->transparentDepthState.Get();
    } else if (!depthPrepass && terrainDepthPrepassEnabled &&
               key.shader == terrainHandle) {
      depthState = state->depthEqualState.Get();
    }
    context->OMSetDepthStencilState(depthState, 0);

    // ブレンドステート設定
    if (key.blendMode == components::BlendMode::Alpha) {
      context->OMSetBlendState(state->alphaBlendState.Get(), nullptr, 0xFFFFFFFF);
    } else if (key.blendMode == components::BlendMode::Multiply) {
      context->OMSetBlendState(state->multiplyBlendState.Get(), nullptr, 0xFFFFFFFF);
    } else if (key.blendMode == components::BlendMode::Add) {
      context->OMSetBlendState(state->addBlendState.Get(), nullptr, 0xFFFFFFFF);
    } else if (key.isTransparent) {
      context->OMSetBlendState(state->alphaBlendState.Get(), nullptr, 0xFFFFFFFF);
    } else {
      context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    }
    context->RSSetState(key.twoSided ? state->twoSidedRasterizerState.Get()
                                     : nullptr);

    shader->Bind(context);

    // テクスチャバインド
    ID3D11ShaderResourceView *nullSRV = nullptr;
    if (key.textureSRV) {
      context->PSSetShaderResources(0, 1, &key.textureSRV);
    } else {
      context->PSSetShaderResources(0, 1, &nullSRV);
    }

    // 法線マップのバインド
    if (key.normalMapSRV) {
      context->PSSetShaderResources(1, 1, &key.normalMapSRV);
    } else {
      context->PSSetShaderResources(1, 1, &nullSRV);
    }

    ID3D11SamplerState *textureSampler =
        key.usesHtmlTerrainSampler ? state->htmlTerrainSampler.Get()
                                   : state->sampler.Get();
    context->PSSetSamplers(0, 1, &textureSampler);

    // 地形に焼き込む記事テクスチャ。以前の重ね描きと同じサンプラーで読む
    if (key.articleOverlaySRV) {
      context->PSSetShaderResources(kArticleOverlaySlot, 1, &key.articleOverlaySRV);
      context->PSSetSamplers(kArticleOverlaySlot, 1,
                             state->htmlTerrainSampler.GetAddressOf());
    } else {
      context->PSSetShaderResources(kArticleOverlaySlot, 1, &nullSRV);
    }
    if (skyboxCubemapSRV) {
      context->PSSetShaderResources(13, 1, &skyboxCubemapSRV);
    } else {
      context->PSSetShaderResources(13, 1, &nullSRV);
    }
    if (shadowEnabled) {
      ID3D11ShaderResourceView *shadowResource =
          shadowState->shaderResourceView.Get();
      context->PSSetShaderResources(14, 1, &shadowResource);
      context->PSSetSamplers(1, 1,
                             shadowState->comparisonSampler.GetAddressOf());
    } else {
      ID3D11ShaderResourceView *nullShadowResource = nullptr;
      context->PSSetShaderResources(14, 1, &nullShadowResource);
    }
    mesh->Bind(context);

    const bool supportsInstancing =
        (key.shader == basicHandle || key.shader == particleHandle ||
         key.shader == trailHandle ||
         key.shader == shotGuideHandle ||
         key.shader == flagClothHandle ||
         key.shader == golfBallHandle ||
         key.shader == unlitHandle);

    if (supportsInstancing) {
      checkInstancedBuffer(instances.size());

      D3D11_MAPPED_SUBRESOURCE mappedInst;
      if (SUCCEEDED(context->Map(state->instancedBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedInst))) {
        InstanceData *dest = static_cast<InstanceData *>(mappedInst.pData);
        for (size_t i = 0; i < instances.size(); ++i) {
          XMStoreFloat4x4(&dest[i].world, XMMatrixTranspose(instances[i].worldMatrix));
          dest[i].color = instances[i].color;
          dest[i].flags = instances[i].flags;
          XMStoreFloat4x4(&dest[i].prevWorld,
                          XMMatrixTranspose(instances[i].prevWorldMatrix));
        }
        context->Unmap(state->instancedBuffer.Get(), 0);
      }

      // 定数バッファのバインド（カメラView/Proj情報のみ）
      D3D11_MAPPED_SUBRESOURCE mappedCB;
      if (SUCCEEDED(context->Map(state->cBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedCB))) {
        VSConstants *constants = static_cast<VSConstants *>(mappedCB.pData);
        constants->view = view;
        constants->projection = proj;
        constants->lightDir = XMFLOAT4(0.5f, -1.0f, 0.5f, time);
        constants->cameraPos = camPos;
        constants->shadowViewProjection = shadowViewProjection;
        constants->shadowParams =
            XMFLOAT4(shadowEnabled ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
        constants->world = XMMatrixIdentity();
        constants->materialColor = XMFLOAT4(1, 1, 1, 1);
        constants->materialFlags = XMFLOAT4(0, 0, 0, 0);
        constants->articleOverlayUv = XMFLOAT4(0, 0, 0, 0);
        context->Unmap(state->cBuffer.Get(), 0);
      }
      context->VSSetConstantBuffers(0, 1, state->cBuffer.GetAddressOf());
      context->PSSetConstantBuffers(0, 1, state->cBuffer.GetAddressOf());

      // 構造化バッファをVSのt15スロットにバインド
      context->VSSetShaderResources(15, 1, state->instancedSRV.GetAddressOf());

      // インスタンス化描画！
      context->DrawIndexedInstanced(mesh->GetIndexCount(), static_cast<UINT>(instances.size()), 0, 0, 0);
      ++stats.drawCalls;
      ++stats.instancedDrawCalls;

      // 解除
      ID3D11ShaderResourceView *nullVSs[1] = {nullptr};
      context->VSSetShaderResources(15, 1, nullVSs);

      // 統計情報更新
      stats.drawn += instances.size();
      for (const auto &inst : instances) {
        if (key.isTransparent) ++stats.transparentDrawn;
        else ++stats.opaqueDrawn;
        if (key.textureSRV) ++stats.texturedDrawn;
        if (key.normalMapSRV) ++stats.normalMappedDrawn;
        if (entities.terrainObjects.Contains(inst.entity)) ++stats.terrainDrawn;
        if (entities.holeFlags.Contains(inst.entity)) ++stats.holeFlagDrawn;
      }
    } else {
      // インスタンス非対応：従来の通常描画
      context->VSSetConstantBuffers(0, 1, state->cBuffer.GetAddressOf());
      context->PSSetConstantBuffers(0, 1, state->cBuffer.GetAddressOf());

      for (const auto &inst : instances) {
        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(context->Map(state->cBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
          VSConstants *constants = static_cast<VSConstants *>(mapped.pData);
          constants->world = XMMatrixTranspose(inst.worldMatrix);
          constants->view = view;
          constants->projection = proj;
          constants->materialColor = inst.color;
          constants->materialFlags = inst.flags;
          constants->lightDir = XMFLOAT4(0.5f, -1.0f, 0.5f, time);
          constants->cameraPos = camPos;
          constants->shadowViewProjection = shadowViewProjection;
          constants->shadowParams =
              XMFLOAT4(shadowEnabled ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
          constants->articleOverlayUv = inst.articleOverlayUv;
          context->Unmap(state->cBuffer.Get(), 0);
        }

        mesh->Draw(context);
        ++stats.drawCalls;
        ++stats.nonInstancedDrawCalls;

        ++stats.drawn;
        if (key.isTransparent) ++stats.transparentDrawn;
        else ++stats.opaqueDrawn;
        if (key.textureSRV) ++stats.texturedDrawn;
        if (key.normalMapSRV) ++stats.normalMappedDrawn;
        if (entities.terrainObjects.Contains(inst.entity)) ++stats.terrainDrawn;
        if (entities.holeFlags.Contains(inst.entity)) ++stats.holeFlagDrawn;
      }
    }
  };

  {
    PROFILE_SCOPE("RenderSystem.SubmitDraws");
    // TAA/DLSS有効時は、メッシュ描画の間だけ速度バッファへも書き込む
    if (!offscreen) graphics.BindSceneVelocityTarget();

    // 芝は手前に密に立つので先に描き、背後の地形などを深度で早く捨てる
    GrassFieldFrameInput grassInput;
    grassInput.viewProjection = jitteredViewProjection;
    grassInput.cullViewProjection = cullViewProjection;
    grassInput.cameraPosition = camPos;
    grassInput.shadowViewProjection =
        shadowEnabled ? shadowState->lightViewProjection : XMMatrixIdentity();
    grassInput.shadowEnabled = shadowEnabled;
    if (shadowEnabled) {
      grassInput.shadowMap = shadowState->shaderResourceView.Get();
      grassInput.shadowSampler = shadowState->comparisonSampler.Get();
    }
    grassInput.golfCupBuffer = state->golfCupBuffer.Get();
    RenderGrassField(graphics, displaySettings, time, globals.grass,
                     globals.grassInputs, grassInput);

    // GPU.Meshesの内訳。同名スコープはフレーム内で合算される
    // 地形はコースのタイル（記事を重ねる）と遠景に、半透明は描くシェーダーごとに分ける
    const auto gpuCategoryOf = [&](const RenderKey &key) -> const char * {
      if (key.usesHtmlTerrainSampler) return "GPU.Meshes.HtmlOverlay";
      if (key.shader == terrainHandle) {
        return key.articleOverlaySRV ? "GPU.Meshes.Terrain.Field"
                                     : "GPU.Meshes.Terrain.Backdrop";
      }
      if (key.shader == flagClothHandle) return "GPU.Meshes.Flag";
      if (key.isTransparent) {
        if (key.shader == particleHandle) return "GPU.Meshes.Transparent.Particle";
        if (key.shader == trailHandle) return "GPU.Meshes.Transparent.Trail";
        if (key.shader == shotGuideHandle) return "GPU.Meshes.Transparent.ShotGuide";
        if (key.shader == basicHandle) return "GPU.Meshes.Transparent.Basic";
        if (key.shader == golfBallHandle) return "GPU.Meshes.Transparent.GolfBall";
        if (key.shader == wallHandle) return "GPU.Meshes.Transparent.Wall";
        if (key.shader == paperHandle) return "GPU.Meshes.Transparent.Paper";
        return "GPU.Meshes.Transparent.Other";
      }
      if (key.shader == basicHandle) return "GPU.Meshes.Basic";
      if (key.shader == golfBallHandle) return "GPU.Meshes.GolfBall";
      return "GPU.Meshes.Other";
    };

    // 地形は先に深度だけを書き、カップの開口部もここでくり抜く。
    // 本描画は深度が一致する画素だけを塗るので、隠れた画素の重い計算が走らない。
    if (terrainDepthPrepassEnabled) {
      graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.Meshes.TerrainDepth");
      for (const auto &pair : opaqueBuckets) {
        if (pair.first.shader == terrainHandle) {
          graphics::ScopedGpuTimer partTimer(
              graphics, pair.first.terrainCupClip
                                ? "GPU.Meshes.TerrainDepth.CupClip"
                                : "GPU.Meshes.TerrainDepth.Fast");
          DrawBucket(pair.first, pair.second, true);
        }
      }
    }

    // 不透明描画実行
    for (const auto &pair : opaqueBuckets) {
      graphics::ScopedGpuTimer gpuTimer(graphics, gpuCategoryOf(pair.first));
      DrawBucket(pair.first, pair.second);
    }

    // 空は不透明物のあと・半透明物の前に描く。深度テストで、何も描かれて
    // いない画素だけを塗る（先に全画面を塗ると、地形に隠れる分まで計算する）
    {
      PROFILE_SCOPE("Render.Skybox");
      graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.Skybox");
      SkyboxRenderSystem(graphics, resource, globals.skybox, entities.cameras,
                         entities.skyboxes);
    }

    // 異なるメッシュ間も奥から手前へ合成。同じ描画状態が連続する部分だけまとめる。
    struct TransparentDraw {
      const RenderKey *key;
      const RenderInstance *instance;
    };
    std::vector<TransparentDraw> transparentDraws;
    for (const auto &pair : transparentBuckets) {
      for (const auto &instance : pair.second) {
        transparentDraws.push_back({&pair.first, &instance});
      }
    }
    std::stable_sort(transparentDraws.begin(), transparentDraws.end(),
                     [](const TransparentDraw &a, const TransparentDraw &b) {
      return a.instance->viewDepth > b.instance->viewDepth;
    });
    std::vector<RenderInstance> transparentBatch;
    for (size_t start = 0; start < transparentDraws.size();) {
      const auto &key = *transparentDraws[start].key;
      transparentBatch.clear();
      size_t end = start;
      while (end < transparentDraws.size() && *transparentDraws[end].key == key) {
        transparentBatch.push_back(*transparentDraws[end].instance);
        ++end;
      }
      graphics::ScopedGpuTimer gpuTimer(graphics, gpuCategoryOf(key));
      DrawBucket(key, transparentBatch);
      start = end;
    }

    // 手前に描く物は、深度を [0, kInFrontMaxDepth] へ詰めて最後に描く。
    // 互いの前後関係は深度で保ちつつ、すでに描いた紙や地形より必ず手前になる
    if (!inFrontBuckets.empty()) {
      constexpr float kInFrontMaxDepth = 0.001f;
      UINT viewportCount = 1;
      D3D11_VIEWPORT sceneViewport = {};
      context->RSGetViewports(&viewportCount, &sceneViewport);
      const bool hasViewport = viewportCount == 1;
      if (hasViewport) {
        D3D11_VIEWPORT inFrontViewport = sceneViewport;
        inFrontViewport.MinDepth = 0.0f;
        inFrontViewport.MaxDepth = kInFrontMaxDepth;
        context->RSSetViewports(1, &inFrontViewport);
      }
      for (const auto &pair : inFrontBuckets) {
        graphics::ScopedGpuTimer gpuTimer(graphics,
                                          gpuCategoryOf(pair.first));
        DrawBucket(pair.first, pair.second);
      }
      if (hasViewport) {
        context->RSSetViewports(1, &sceneViewport);
      }
    }
    context->OMSetDepthStencilState(nullptr, 0);

    if (!offscreen) graphics.UnbindSceneVelocityTarget();
  }
  if (!offscreen) {
    if (tracksPreviousWorlds) state->previousWorlds.swap(currentWorlds);
    else state->previousWorlds.clear();
  }

  context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
  context->RSSetState(nullptr);
  ID3D11ShaderResourceView *nullShadowResource = nullptr;
  context->PSSetShaderResources(13, 1, &nullShadowResource);
  context->PSSetShaderResources(14, 1, &nullShadowResource);

  auto &profiler = core::Profiler::Instance();
  profiler.SetCounter("Render.Candidates", static_cast<double>(stats.candidates));
  profiler.SetCounter("Render.VisibleCandidates",
                      static_cast<double>(stats.visibleCandidates));
  profiler.SetCounter("Render.DrawnInstances", static_cast<double>(stats.drawn));
  profiler.SetCounter("Render.DrawCalls", static_cast<double>(stats.drawCalls));
  profiler.SetCounter("Render.InstancedDrawCalls",
                      static_cast<double>(stats.instancedDrawCalls));
  profiler.SetCounter("Render.NonInstancedDrawCalls",
                      static_cast<double>(stats.nonInstancedDrawCalls));
  profiler.SetCounter("Render.OpaqueBuckets",
                      static_cast<double>(opaqueBuckets.size()));
  profiler.SetCounter("Render.TransparentBuckets",
                      static_cast<double>(transparentBuckets.size()));
  profiler.SetCounter("Render.HoleFlags", static_cast<double>(stats.holeFlagDrawn));
  profiler.SetCounter("Render.SkippedInvisible",
                      static_cast<double>(stats.invisibleSkipped));
  profiler.SetCounter("Render.SkippedTransparentDistance",
                      static_cast<double>(stats.transparentDistanceSkipped));
  profiler.SetCounter("Render.SkippedLodDistance",
                      static_cast<double>(stats.lodDistanceSkipped));
  profiler.SetCounter("Render.SkippedFrustum",
                      static_cast<double>(stats.frustumSkipped));

  const auto now = std::chrono::steady_clock::now();
  const auto elapsedUs = std::chrono::duration_cast<std::chrono::microseconds>(
                             now - frameStartedAt)
                             .count();
  const bool isSlowFrame =
      elapsedUs >= 4000 &&
      (s_lastSlowStatsLogAt == std::chrono::steady_clock::time_point::min() ||
       now - s_lastSlowStatsLogAt >= std::chrono::seconds(5));
  const bool isPeriodicLog =
      s_lastStatsLogAt == std::chrono::steady_clock::time_point::min() ||
      now - s_lastStatsLogAt >= std::chrono::seconds(5);
  if (isSlowFrame || isPeriodicLog) {
    LOG_INFO("RenderSystem",
             "Render stats frame={} elapsed={:.3f}ms candidates={} visible={} "
             "drawn={} opaque={} transparent={} textured={} normalMapped={} "
             "terrain={} holeFlags={} skippedInvisible={} skippedAlpha={} "
             "skippedTransparentDistance={} skippedLodDistance={} "
             "skippedFrustum={} skippedMissingResource={}",
             s_frameIndex, static_cast<double>(elapsedUs) / 1000.0,
             stats.candidates, stats.visibleCandidates,
             stats.drawn,
             stats.opaqueDrawn, stats.transparentDrawn, stats.texturedDrawn,
             stats.normalMappedDrawn, stats.terrainDrawn, stats.holeFlagDrawn,
             stats.invisibleSkipped, stats.alphaSkipped,
             stats.transparentDistanceSkipped, stats.lodDistanceSkipped,
             stats.frustumSkipped, stats.missingResourceSkipped);
    s_lastStatsLogAt = now;
    if (isSlowFrame) {
      s_lastSlowStatsLogAt = now;
    }
  }
}

void PrepareRendering(ecs::World &world) {
  if (!world.GetGlobal<RenderState>()) {
    world.SetGlobal(RenderState{});
  }
  if (!world.GetGlobal<ShadowRenderState>()) {
    world.SetGlobal(ShadowRenderState{});
  }
  if (!world.GetGlobal<SkyboxRenderState>()) {
    world.SetGlobal(SkyboxRenderState{});
  }
  if (!world.GetGlobal<GrassFieldRendererState>()) {
    world.SetGlobal(GrassFieldRendererState{});
  }
}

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
        holes) {
  const GrassFieldInputs grassInputs{grassSource, titleGust, trample, golf,
                                     impulses};
  const SceneGlobals globals{state, shadow, skybox, grass, golf, grassInputs};
  RenderScene(graphics, resource, displaySettings, time, false, globals,
              SceneEntities{cameras, skyboxes, meshes, walls, terrainObjects,
                            holeFlags, holes});
}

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
        holes) {
  const GrassFieldInputs grassInputs{grassSource, titleGust, trample, golf,
                                     impulses};
  const SceneGlobals globals{state, shadow, skybox, grass, golf, grassInputs};
  RenderScene(graphics, resource, displaySettings, time, true, globals,
              SceneEntities{cameras, skyboxes, meshes, walls, terrainObjects,
                            holeFlags, holes});
}

} // namespace game::systems
