/**
 * @file ScreenFade.cpp
 * @brief ScreenFade の実装
*/

#include "ScreenFade.h"
#include "../../core/Logger.h"
#include "../../ecs/World.h"
#include "../../graphics/GraphicsDevice.h"
#include "../components/MeshRenderer.h"
#include "../components/Transform.h"
#include <algorithm>

using namespace DirectX;
using namespace game::components;

namespace game::utils {

// 念のための終了処理
ScreenFade::~ScreenFade() {
}

/**
 * @brief フェード用の初期化処理を行います。
*/
void ScreenFade::Initialize(resources::ResourceManager &resource,
                            const graphics::GraphicsDevice &graphics) {
  static_assert((sizeof(FadeCB) % 16) == 0,
                "FadeCB must be 16-byte aligned for constant buffers");

  // ECSエンティティにすると、シーン側の残存エンティティ掃除などで破棄されて
  // 描画されなくなるため、メッシュ/シェーダーのハンドルを直接保持して手動描画する。
  m_mesh = resource.LoadMesh("builtin/quad");
  m_shader = resource.LoadShader("TransitionFade",
                                     L"Assets/shaders/FullscreenVS.hlsl",
                                     L"Assets/shaders/TransitionPS.hlsl");

  // 定数バッファを生成します。
  D3D11_BUFFER_DESC desc = {};
  desc.ByteWidth = sizeof(FadeCB);
  desc.Usage = D3D11_USAGE_DYNAMIC;
  desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

  HRESULT hr = graphics.GetDevice()->CreateBuffer(&desc, nullptr,
                                                      m_cbFade.GetAddressOf());
  if (FAILED(hr)) {
    LOG_ERROR("ScreenFade", "Failed to create constant buffer");
  }

  // アルファブレンド用のステートを生成します。
  D3D11_BLEND_DESC blendDesc = {};
  blendDesc.RenderTarget[0].BlendEnable = TRUE;
  blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
  blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
  blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
  blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
  blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
  blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
  blendDesc.RenderTarget[0].RenderTargetWriteMask =
      D3D11_COLOR_WRITE_ENABLE_ALL;

  hr = graphics.GetDevice()->CreateBlendState(&blendDesc,
                                                  m_blendState.GetAddressOf());
  if (FAILED(hr)) {
    LOG_ERROR("ScreenFade", "Failed to create blend state");
  }

  // 深度テストおよび深度書き込み無効用のステートを生成します。
  D3D11_DEPTH_STENCIL_DESC dsDesc = {};
  dsDesc.DepthEnable = FALSE;
  dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
  dsDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;

  hr = graphics.GetDevice()->CreateDepthStencilState(
      &dsDesc, m_depthState.GetAddressOf());
  if (FAILED(hr)) {
    LOG_ERROR("ScreenFade", "Failed to create depth stencil state");
  }

  // フェードの初期状態を設定します。
  m_isFading = false;
  m_progress = 0.0f;
}

/**
 * @brief フェード用の終了処理を行います。
*/
void ScreenFade::Shutdown() {
  m_mesh = {};
  m_shader = {};
  m_cbFade.Reset();
  m_blendState.Reset();
  m_depthState.Reset();
}

/**
 * @brief フェードイン（画面が開く、見えるようになる）処理を開始します。
*/
void ScreenFade::FadeIn(float duration, FadeType type,
                        DirectX::XMFLOAT3 color) {
  m_isFading = true;
  m_fadeIn = true;
  m_duration = duration;
  m_timer = 0.0f;
  m_currentType = type;
  m_color = color;
  m_progress = 1.0f;
}

/**
 * @brief フェードアウト（画面が閉じる、見えなくなる）処理を開始します。
*/
void ScreenFade::FadeOut(float duration, FadeType type,
                         DirectX::XMFLOAT3 color) {
  m_isFading = true;
  m_fadeIn = false;
  m_duration = duration;
  m_timer = 0.0f;
  m_currentType = type;
  m_color = color;
  m_progress = 0.0f;
}

/**
 * @brief ワイプの中心を設定します。
*/
void ScreenFade::SetCenter(float u, float v) { m_center = {u, v}; }

/**
 * @brief 毎フレームのフェード更新処理を行います。
*/
void ScreenFade::Update(float dt) {
  if (m_isFading) {
    m_timer += dt;
    float rate = 1.0f;
    if (m_duration > 0.0f) {
      rate = std::clamp(m_timer / m_duration, 0.0f, 1.0f);
    }

    if (m_fadeIn) {
      m_progress = 1.0f - rate;
    } else {
      m_progress = rate;
    }

    if (rate >= 1.0f) {
      m_isFading = false;
    }
  }
}

/**
 * @brief 描画処理を行います。
*/
void ScreenFade::Render(resources::ResourceManager &resource,
                        const graphics::GraphicsDevice &graphics) {
  // 描画の必要性を判定します。
  if (m_progress <= 0.001f && !m_isFading) {
    return;
  }

  auto device = graphics.GetDevice();
  auto context = graphics.GetContext();

  // 定数バッファを更新します。
  if (m_cbFade) {
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_cbFade.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0,
                               &mapped))) {
      FadeCB *cb = static_cast<FadeCB *>(mapped.pData);
      cb->Color = {m_color.x, m_color.y, m_color.z, 1.0f};

      // アスペクト比を取得します。
      D3D11_VIEWPORT vp;
      UINT num = 1;
      context->RSGetViewports(&num, &vp);
      float aspect = 1.777f;
      if (vp.Height > 0) {
        aspect = vp.Width / vp.Height;
      }

      cb->Params1 = {m_progress, static_cast<float>(m_currentType), aspect,
                     0.1f};
      cb->Params2 = {m_center.x, m_center.y, m_irisHoldRadius, 0.0f};
      cb->Params3 = {vp.Width, vp.Height, 0.0f, 0.0f};

      context->Unmap(m_cbFade.Get(), 0);
    }

    // ピクセルシェーザに定数バッファを適用します。
    context->PSSetConstantBuffers(0, 1, m_cbFade.GetAddressOf());
  }

  // 全画面描画のための頂点・ピクセルシェーダーおよびメッシュを取得します。
  const auto *shader = resource.GetShader(m_shader);
  const auto *mesh = resource.GetMesh(m_mesh);

  if (!shader || !shader->IsValid())
    return;
  if (!mesh || !mesh->IsValid())
    return;

  // シェーダーをバインドします。
  shader->Bind(context);

  // FullscreenVSは頂点位置を直接クリップ空間へ変換するため、頂点シェーダー用の
  // 定数バッファは不要です。

  // メッシュ描画 (Bind inside)
  mesh->Bind(context);

  // ブレンドステート（AlphaBlend）
  float blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  context->OMSetBlendState(m_blendState.Get(), blendFactor, 0xFFFFFFFF);

  // 深度ステート（ZTest OFF, ZWrite OFF）
  context->OMSetDepthStencilState(m_depthState.Get(), 0);
  mesh->Draw(context);

  // 復帰（深度有効、Z書き込み有効）
  context->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFF);
  context->OMSetDepthStencilState(nullptr, 0);
}

} // namespace game::utils
