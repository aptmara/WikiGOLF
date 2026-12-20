#pragma once
/**
 * @file GrassFieldRenderer.h
 * @brief 手続き的に生やす芝の GPU 描画（タイルの判定・風・踏み跡を計算シェーダーで行う）
 */

#include "GrassFieldRules.h"
#include "../components/GrassField.h"
#include "../../ecs/World.h"
#include "../../graphics/GraphicsDevice.h"
#include <DirectXMath.h>
#include <array>
#include <cstdint>
#include <d3d11.h>
#include <memory>
#include <wrl/client.h>

namespace core {
class DisplaySettings;
}
namespace game::components {
struct GolfGameState;
}

namespace game::systems {

constexpr uint32_t kRegionCount = kGrassLayerCount * kGrassMaxLodCount;
constexpr uint32_t kLodClassCount = 3;
constexpr uint32_t kStatsQueryCount = 4;

struct GrassTexture {
  Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
  Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
};

/** @brief 芝の GPU 資源と、フレームをまたぐ状態（ECS グローバル） */
struct GrassFieldRendererState {
  bool initialized = false;
  bool failed = false;
  Microsoft::WRL::ComPtr<ID3D11ComputeShader> cullShader;
  Microsoft::WRL::ComPtr<ID3D11ComputeShader> windShader;
  Microsoft::WRL::ComPtr<ID3D11ComputeShader> trampleShader;
  Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
  Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
  Microsoft::WRL::ComPtr<ID3D11Buffer> frameBuffer;
  std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>, kRegionCount> drawBuffers;
  std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>, kGrassLayerCount> cullBuffers;
  Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
  std::array<uint32_t, kLodClassCount> indexSectionStart{};
  Microsoft::WRL::ComPtr<ID3D11Buffer> argsBuffer;
  Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> argsUav;
  Microsoft::WRL::ComPtr<ID3D11Buffer> visibleBuffer;
  Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> visibleUav;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> visibleSrv;
  uint32_t regionCapacity = 0;
  std::array<GrassTexture, 2> wind;
  std::array<GrassTexture, 2> trample;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> linearClamp;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> linearWrap;
  Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;

  uint64_t fieldVersion = 0;
  std::shared_ptr<const components::GrassFieldData> field;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> heightSrv;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> fieldSrv;
  std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, kGrassLayerCount> tileSrv;

  uint32_t current = 0;
  bool hasPrevious = false;
  DirectX::XMFLOAT2 windOrigin = {0.0f, 0.0f};
  DirectX::XMFLOAT2 trampleOrigin = {0.0f, 0.0f};
  DirectX::XMFLOAT3 previousBall = {0.0f, 0.0f, 0.0f};
  float previousTime = 0.0f;
  GrassGpuLoadController load;

  /** 芝の描画だけのパイプライン統計（数フレーム遅れで読む） */
  std::array<Microsoft::WRL::ComPtr<ID3D11Query>, kStatsQueryCount> statsQueries;
  std::array<bool, kStatsQueryCount> statsIssued{};
  uint32_t statsNext = 0;
  D3D11_QUERY_DATA_PIPELINE_STATISTICS lastStats{};
};


/** @brief 芝の描画に渡す1フレーム分のカメラ・影などの情報 */
struct GrassFieldFrameInput {
  /** 描画用の View*Projection（ジッター込み、転置前） */
  DirectX::XMMATRIX viewProjection;
  /** 判定用の View*Projection（ジッター無し、転置前） */
  DirectX::XMMATRIX cullViewProjection;
  /** xyz: カメラ位置、w: フォグ有効(1/0) */
  DirectX::XMFLOAT4 cameraPosition;
  /** 転置前 */
  DirectX::XMMATRIX shadowViewProjection;
  bool shadowEnabled = false;
  ID3D11ShaderResourceView *shadowMap = nullptr;
  ID3D11SamplerState *shadowSampler = nullptr;
  /** GolfCupClip.hlsli の GolfCupBuffer */
  ID3D11Buffer *golfCupBuffer = nullptr;
};

/** @brief 芝の描画が world から読むだけの共有データ（どれも無くてよい） */
struct GrassFieldInputs {
  const components::GrassFieldSource *source = nullptr;
  const components::TitleGrassGust *titleGust = nullptr;
  const components::GrassTrampleInput *trample = nullptr;
  const components::GolfGameState *golf = nullptr;
  const components::GrassImpulseEvents *impulses = nullptr;
};

/**
 * @brief GrassFieldSource があれば芝を描きます。
 * @details シーンの描画先（カラー・速度・深度）を設定した後に呼ぶ。
 *          画質プリセットは毎フレーム読み、変わればすぐ反映する。
 */
void RenderGrassField(graphics::GraphicsDevice &graphics,
                      const core::DisplaySettings *displaySettings, float time,
                      GrassFieldRendererState &rendererState,
                      const GrassFieldInputs &inputs,
                      const GrassFieldFrameInput &input);

/**
 * @brief 芝の元データと踏み跡の入力を消し、GPU 上のフィールドも解放します。
 * @details World はシーンをまたいで共有されるので、芝を生やしたシーンの終了時に呼ぶ。
 */
void ClearGrassField(ecs::World &world);

/**
 * @brief 芝を揺らす出来事を足します。
 * @details kind・position・direction・strength を設定して渡す。起きた時刻は time（ゲーム内時刻）を使う。
 */
void AddGrassImpulse(components::GrassImpulseEvents &events, float time,
                     components::GrassImpulse impulse);

/**
 * @brief 芝を揺らす出来事の置き場を返します。World に無ければ作ります。
 */
components::GrassImpulseEvents &GetOrCreateGrassImpulseEvents(ecs::World &world);

} // namespace game::systems
