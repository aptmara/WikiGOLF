/**
 * @file TitleCinematicPortal.cpp
 * @brief リンク越しに次の天候を描画し、描画先とシーンの状態を復元する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../../core/DisplaySettings.h"
#include "../../../ecs/RunSystem.h"
#include "../../systems/RenderSystem.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::RenderPortal(core::GameContext &ctx) {
  if (m_finished) {
    return;
  }
  const float t = m_time - kLeadIn;
  PageActor *active = nullptr;
  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    if (t >= page.hitTime - 0.41f && t < page.hitTime + 0.21f) {
      active = &page;
      break;
    }
  }
  if (!active) {
    return;
  }
  auto *camera = ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  auto *preview =
      ctx.world.Get<components::MeshRenderer>(active->previewEntity);
  if (!camera || !preview) {
    return;
  }
  const unsigned width = (ctx.graphics.GetRenderWidth() + 1u) / 2u;
  const unsigned height = (ctx.graphics.GetRenderHeight() + 1u) / 2u;
  if (!width || !height) {
    return;
  }
  auto *device = ctx.graphics.GetDevice();
  auto *context = ctx.graphics.GetContext();
  if (!m_portalView || width != m_portalWidth || height != m_portalHeight) {
    D3D11_TEXTURE2D_DESC colorDesc = {};
    colorDesc.Width = width;
    colorDesc.Height = height;
    colorDesc.MipLevels = colorDesc.ArraySize = 1;
    colorDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    colorDesc.SampleDesc.Count = 1;
    colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> color, depth;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
    if (FAILED(device->CreateTexture2D(&colorDesc, nullptr, &color)) ||
        FAILED(device->CreateRenderTargetView(color.Get(), nullptr, &target)) ||
        FAILED(device->CreateShaderResourceView(color.Get(), nullptr, &view))) {
      return;
    }
    D3D11_TEXTURE2D_DESC depthDesc = colorDesc;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device->CreateTexture2D(&depthDesc, nullptr, &depth)) ||
        FAILED(
            device->CreateDepthStencilView(depth.Get(), nullptr, &depthView))) {
      return;
    }
    m_portalColor = color;
    m_portalTarget = target;
    m_portalView = view;
    m_portalDepth = depth;
    m_portalDepthView = depthView;
    m_portalWidth = width;
    m_portalHeight = height;
  }

  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> previousTarget;
  Microsoft::WRL::ComPtr<ID3D11DepthStencilView> previousDepth;
  context->OMGetRenderTargets(1, &previousTarget, &previousDepth);
  UINT viewportCount = 1;
  D3D11_VIEWPORT previousViewport = {};
  context->RSGetViewports(&viewportCount, &previousViewport);
  ID3D11ShaderResourceView *nullView = nullptr;
  context->PSSetShaderResources(0, 1, &nullView);
  auto *target = m_portalTarget.Get();
  context->OMSetRenderTargets(1, &target, m_portalDepthView.Get());
  const float clear[4] = {0.36f, 0.48f, 0.61f, 1.0f};
  context->ClearRenderTargetView(target, clear);
  context->ClearDepthStencilView(m_portalDepthView.Get(),
                                 D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f,
                                 0);
  D3D11_VIEWPORT viewport = {
      0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
      0.0f, 1.0f};
  context->RSSetViewports(1, &viewport);

  std::vector<std::pair<components::MeshRenderer *, bool>> hidden;
  const auto hide = [&](ecs::Entity entity) {
    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(entity)) {
      hidden.emplace_back(renderer, renderer->isVisible);
      renderer->isVisible = false;
    }
  };
  for (const auto &page : m_pages) {
    hide(page.entity);
    hide(page.previewEntity);
    hide(page.searchBarEntity);
  }
  hide(m_shotBallEntity);
  for (const auto entity : m_articleBurst) {
    hide(entity);
  }
  for (const auto &shard : m_shards) {
    hide(shard.entity);
  }

  const auto originalPosition = camera->position;
  const float settle = Smooth(active->hitTime, active->hitTime + 0.21f, t);
  const float previewTime =
      (active->hitTime + 0.90f) * (1.0f - settle) + t * settle;
  m_biomes.Update(ctx, previewTime, originalPosition, camera->rotation);
  game::systems::PrepareRendering(ctx.world);
  ecs::RunSystem(ctx.world, game::systems::RenderPortalScene, ctx.graphics,
                 ctx.resource, &ctx.displaySettings, ctx.frame.time);
  m_biomes.Update(ctx, t, originalPosition, camera->rotation);
  for (const auto &[renderer, visible] : hidden) {
    renderer->isVisible = visible;
  }
  auto *oldTarget = previousTarget.Get();
  context->OMSetRenderTargets(1, &oldTarget, previousDepth.Get());
  if (viewportCount) {
    context->RSSetViewports(1, &previousViewport);
  }
  preview->textureSRV = m_portalView;
  preview->hasTexture = true;
}

} // namespace game::scenes::title_cinematic
