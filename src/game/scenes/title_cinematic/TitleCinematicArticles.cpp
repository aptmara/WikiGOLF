/**
 * @file TitleCinematicArticles.cpp
 * @brief 記事と検索欄を生成し、紙面の頂点とリンクの開口半径を更新する。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

namespace {
float WrapPi(float a) {
  while (a > kPi) {
    a -= 2.0f * kPi;
  }
  while (a < -kPi) {
    a += 2.0f * kPi;
  }
  return a;
}

resources::MeshHandle GetOrCreateArticleSphereTileMesh(core::GameContext &ctx) {
  constexpr const char *kMeshName = "TitleArticleSphereTile";
  if (const auto cached = ctx.resource.FindMesh(kMeshName); cached.IsValid()) {
    return cached;
  }
  constexpr int kCols = 4;
  constexpr int kRows = 4;
  constexpr float kTileRadius = 1.735f;
  constexpr float kHalfSpanX = 0.215f;
  constexpr float kHalfSpanY = 0.245f;
  constexpr int stride = kCols + 1;

  std::vector<graphics::Vertex> verts(static_cast<size_t>(stride) *
                                      (kRows + 1));
  for (int r = 0; r <= kRows; ++r) {
    const float v = static_cast<float>(r) / static_cast<float>(kRows);
    const float ay = (0.5f - v) * 2.0f * kHalfSpanY;
    const float cosAy = std::cos(ay);
    const float sinAy = std::sin(ay);
    for (int c = 0; c <= kCols; ++c) {
      const float u = static_cast<float>(c) / static_cast<float>(kCols);
      const float ax = (u - 0.5f) * 2.0f * kHalfSpanX;
      const float cosAx = std::cos(ax);
      const float sinAx = std::sin(ax);
      auto &vert = verts[static_cast<size_t>(r) * stride + c];
      vert.position = {kTileRadius * cosAy * sinAx, kTileRadius * sinAy,
                       kTileRadius * (1.0f - cosAy * cosAx)};
      vert.normal = {cosAy * sinAx, sinAy, -cosAy * cosAx};
      vert.texCoord = {u, v};
      vert.color = {1.0f, 1.0f, 1.0f, 1.0f};
      vert.tangent = {cosAx, 0.0f, sinAx};
      vert.bitangent = {0.0f, -1.0f, 0.0f};
    }
  }

  std::vector<uint32_t> indices;
  indices.reserve(static_cast<size_t>(kCols) * kRows * 6);
  for (int r = 0; r < kRows; ++r) {
    for (int c = 0; c < kCols; ++c) {
      const uint32_t i00 = static_cast<uint32_t>(r * stride + c);
      const uint32_t i10 = i00 + 1u;
      const uint32_t i01 = i00 + static_cast<uint32_t>(stride);
      const uint32_t i11 = i01 + 1u;
      indices.insert(indices.end(), {i00, i10, i01, i10, i11, i01});
    }
  }
  return ctx.resource.CreateDynamicMesh(kMeshName, verts, indices);
}

resources::MeshHandle GetOrCreateSearchBarQuadMesh(core::GameContext &ctx) {
  constexpr const char *kMeshName = "TitleSearchBarQuad";
  if (const auto cached = ctx.resource.FindMesh(kMeshName); cached.IsValid()) {
    return cached;
  }
  std::vector<graphics::Vertex> verts(4);
  verts[0].position = {-0.5f, 0.5f, 0.0f};
  verts[0].texCoord = {0.0f, 0.0f};
  verts[1].position = {0.5f, 0.5f, 0.0f};
  verts[1].texCoord = {1.0f, 0.0f};
  verts[2].position = {-0.5f, -0.5f, 0.0f};
  verts[2].texCoord = {0.0f, 1.0f};
  verts[3].position = {0.5f, -0.5f, 0.0f};
  verts[3].texCoord = {1.0f, 1.0f};
  for (auto &v : verts) {
    v.normal = {0.0f, 0.0f, -1.0f};
    v.color = {1.0f, 1.0f, 1.0f, 1.0f};
    v.tangent = {1.0f, 0.0f, 0.0f};
    v.bitangent = {0.0f, -1.0f, 0.0f};
  }
  const std::vector<uint32_t> indices = {0, 1, 2, 1, 3, 2};
  return ctx.resource.CreateDynamicMesh(kMeshName, verts, indices);
}

} // namespace
void TitleCinematicDirector::ConfigureArticles() {
  m_pages[0].hitWorldPos = kFirstLink;
  m_pages[0].hitTime = 5.80f;
  m_pages[0].width = 4.4f;
  m_pages[0].height = 5.5f;
  m_pages[0].yaw = -0.32f;
  m_pages[0].flipDirection = 1.0f;
  m_pages[0].searchStart = kShotImpactTime;
  m_pages[0].typeStart = 4.22f;
  m_pages[0].typeEnd = 4.82f;
  m_pages[0].appearStart = 4.86f;
  m_pages[0].appearDuration = 0.68f;
  m_pages[0].impactTriggered = false;

  m_pages[1].hitWorldPos = kSecondLink;
  m_pages[1].hitTime = 8.65f;
  m_pages[1].width = 3.45f;
  m_pages[1].height = 4.3125f;
  m_pages[1].yaw = 0.28f;
  m_pages[1].flipDirection = -1.0f;
  m_pages[1].searchStart = 6.92f;
  m_pages[1].typeStart = 7.00f;
  m_pages[1].typeEnd = 7.51f;
  m_pages[1].appearStart = 7.55f;
  m_pages[1].appearDuration = 0.48f;
  m_pages[1].impactTriggered = false;

  m_pages[2].hitWorldPos = kLastLink;
  m_pages[2].hitTime = 10.60f;
  m_pages[2].width = 4.1f;
  m_pages[2].height = 5.125f;
  m_pages[2].yaw = -0.18f;
  m_pages[2].flipDirection = 1.0f;
  m_pages[2].searchStart = 8.74f;
  m_pages[2].typeStart = 8.82f;
  m_pages[2].typeEnd = 9.60f;
  m_pages[2].appearStart = 9.64f;
  m_pages[2].appearDuration = 0.45f;
  m_pages[2].impactTriggered = false;
}

void TitleCinematicDirector::CreateArticlePages(core::GameContext &ctx) {
  auto textures = BuildTitleArticleTextures(ctx);
  auto searchBarTextures = BuildTitleSearchBarTextures(ctx);
  auto pageShader = ctx.resource.LoadShader(
      "TitleArticlePage", L"Assets/shaders/TitleArticlePageVS.hlsl",
      L"Assets/shaders/TitleArticlePagePS.hlsl");
  const auto searchQuadMesh = GetOrCreateSearchBarQuadMesh(ctx);

  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    if (i < textures.size()) {
      page.texture = std::move(textures[i]);
    }
    if (i < searchBarTextures.size()) {
      page.searchBarTex = std::move(searchBarTextures[i]);
    }
    page.restCenter = TitleArticlePageMesh::ComputeCenterForLinkPoint(
        page.hitWorldPos, page.yaw, page.texture.linkCenterUv, page.width,
        page.height);

    page.mesh.Initialize(ctx, page.width, page.height, 1.755f,
                         page.flipDirection);
    m_dynamicMeshes.push_back(page.mesh.GetMeshHandle());
    page.mesh.ResetCloth();
    page.impactTriggered = false;
    page.entity = m_owner.Create(ctx.world);
    auto &transform = ctx.world.Add<components::Transform>(page.entity);
    transform.position = page.restCenter;
    XMStoreFloat4(&transform.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));

    auto &renderer = ctx.world.Add<components::MeshRenderer>(page.entity);
    renderer.mesh = page.mesh.GetMeshHandle();
    renderer.shader = pageShader;
    renderer.textureSRV = page.texture.srv;
    renderer.hasTexture = static_cast<bool>(page.texture.srv);
    renderer.customFlags = {0.0f, 0.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.isTransparent = false;
    renderer.boundsScale = 24.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = page.appearStart < 0.0f;

    page.searchBarEntity = m_owner.Create(ctx.world);
    auto &searchBarTransform =
        ctx.world.Add<components::Transform>(page.searchBarEntity);
    searchBarTransform.position = page.restCenter;
    XMStoreFloat4(&searchBarTransform.rotation,
                  XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));
    auto &searchBarRenderer =
        ctx.world.Add<components::MeshRenderer>(page.searchBarEntity);
    searchBarRenderer.mesh = searchQuadMesh;
    searchBarRenderer.shader = pageShader;
    searchBarRenderer.textureSRV = page.searchBarTex.srv;
    searchBarRenderer.hasTexture = static_cast<bool>(page.searchBarTex.srv);
    searchBarRenderer.customFlags = {3.0f, page.searchBarTex.charCount, 0.0f,
                                     0.0f};
    searchBarRenderer.twoSided = true;
    searchBarRenderer.castShadow = false;
    searchBarRenderer.isTransparent = true;
    searchBarRenderer.blendMode = components::BlendMode::Alpha;
    searchBarRenderer.boundsScale = 12.0f;
    searchBarRenderer.keepsVisibleAtDistance = true;
    searchBarRenderer.isVisible = false;

    page.previewEntity = m_owner.Create(ctx.world);
    ctx.world.Add<components::Transform>(page.previewEntity);
    auto &previewRenderer =
        ctx.world.Add<components::MeshRenderer>(page.previewEntity);
    previewRenderer.mesh = searchQuadMesh;
    previewRenderer.shader = pageShader;
    previewRenderer.twoSided = true;
    previewRenderer.castShadow = false;
    previewRenderer.isTransparent = true;
    previewRenderer.blendMode = components::BlendMode::Alpha;
    previewRenderer.boundsScale = 12.0f;
    previewRenderer.keepsVisibleAtDistance = true;
    previewRenderer.isVisible = false;
  }
  const auto tileMesh = GetOrCreateArticleSphereTileMesh(ctx);
  for (size_t i = 0; i < m_articleBurst.size(); ++i) {
    const auto entity = m_owner.Create(ctx.world);
    m_articleBurst[i] = entity;
    ctx.world.Add<components::Transform>(entity);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(entity);
    renderer.mesh = tileMesh;
    renderer.shader = pageShader;
    const size_t textureIndex = m_pages.size() + i % 36;
    if (textureIndex < textures.size()) {
      renderer.textureSRV = textures[textureIndex].srv;
      renderer.hasTexture = static_cast<bool>(renderer.textureSRV);
    }
    renderer.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    renderer.articleOverlayUv = {0.0f, 1.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.boundsScale = 8.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
  }
  struct HeroWindow {
    float theta;
    float phi;
    float halfW;
    float halfH;
  };
  constexpr std::array<HeroWindow, 3> kHeroWindows = {{
      {-0.76f, -0.16f, 0.25f, 0.29f},
      {0.76f, -0.16f, 0.25f, 0.29f},
      {0.0f, 0.26f, 0.26f, 0.29f},
  }};
  constexpr int kCandidates = 232;
  std::vector<ExtraArticleSlot> candidates;
  candidates.reserve(kCandidates);
  for (int k = 0; k < kCandidates; ++k) {
    const float y =
        -0.96f + 1.92f * (static_cast<float>(k) + 0.5f) / kCandidates;
    const float phi = std::asin(std::clamp(y, -0.98f, 0.98f));
    const float theta = WrapPi(static_cast<float>(k) * 2.39996323f);
    bool inHeroWindow = false;
    for (const auto &hw : kHeroWindows) {
      if (std::abs(WrapPi(theta - hw.theta)) < hw.halfW &&
          std::abs(phi - hw.phi) < hw.halfH) {
        inHeroWindow = true;
        break;
      }
    }
    if (inHeroWindow) {
      continue;
    }
    const auto randHash = [k](float salt) {
      const float v =
          std::sin(static_cast<float>(k) * 17.13f + salt * 39.27f) * 13758.545f;
      return v - std::floor(v);
    };
    const float randA = randHash(1.0f);
    const float randB = randHash(2.0f);
    ExtraArticleSlot slot;
    slot.theta = theta;
    slot.phi = phi;
    slot.snapOrder =
        std::clamp((y + 1.0f) * 0.5f + (randA - 0.5f) * 0.10f, 0.0f, 1.0f);
    slot.randA = randA;
    slot.randB = randB;
    candidates.push_back(slot);
  }

  for (size_t i = 0; i < m_extraArticles.size(); ++i) {
    if (candidates.empty()) {
      m_extraSlots[i] = {};
    } else {
      const size_t slotIndex = i * candidates.size() / m_extraArticles.size();
      m_extraSlots[i] = candidates[slotIndex];
    }

    const auto e = m_owner.Create(ctx.world);
    m_extraArticles[i] = e;
    ctx.world.Add<components::Transform>(e);
    auto &renderer = ctx.world.Add<components::MeshRenderer>(e);
    renderer.mesh = tileMesh;
    renderer.shader = pageShader;
    const size_t textureIndex = m_pages.size() + i % 36;
    if (textureIndex < textures.size()) {
      renderer.textureSRV = textures[textureIndex].srv;
      renderer.hasTexture = static_cast<bool>(renderer.textureSRV);
    }
    renderer.customFlags = {2.0f, 0.0f, 0.0f, 0.0f};
    renderer.twoSided = true;
    renderer.castShadow = false;
    renderer.boundsScale = 8.0f;
    renderer.keepsVisibleAtDistance = true;
    renderer.isVisible = false;
  }
}

void TitleCinematicDirector::UpdateArticlePages(core::GameContext &ctx,
                                                float previousTime, float t,
                                                float dt) {
  constexpr float kSectorCenters[3] = {-0.76f, 0.76f, 0.0f};
  constexpr float kSectorSpans[3] = {0.84f, 0.84f, 0.86f};
  constexpr float kCenterPhis[3] = {-0.16f, -0.16f, 0.26f};
  constexpr float kLatScales[3] = {0.34f, 0.34f, 0.34f};
  constexpr float kLateralSwirl[3] = {-3.20f, 3.20f, 0.0f};
  constexpr float kLiftSwirl[3] = {0.25f, 0.25f, 1.15f};
  constexpr float kForwardSwirl[3] = {-0.35f, -0.35f, -0.55f};

  const float morph = Smooth(11.28f, 13.15f, t);
  const float handoffFade = 1.0f - Smooth(13.38f, 13.98f, t);
  const float assemblySpin = 0.25f * (t - 13.00f);
  const XMFLOAT3 targetCenter{0.0f, 2.70f, 0.0f};

  for (size_t i = 0; i < m_pages.size(); ++i) {
    auto &page = m_pages[i];
    auto *transform = ctx.world.Get<components::Transform>(page.entity);
    auto *renderer = ctx.world.Get<components::MeshRenderer>(page.entity);
    if (!transform || !renderer) {
      continue;
    }

    XMFLOAT3 hitDir{0.0f, 0.0f, 1.0f};
    const auto hitSample = m_motion.BaseShot(page.hitTime);
    XMVECTOR hitVec = XMLoadFloat3(&hitSample.tangent);
    if (XMVectorGetX(XMVector3LengthSq(hitVec)) > 1.0e-6f) {
      hitVec = XMVector3Normalize(hitVec);
      XMStoreFloat3(&hitDir, hitVec);
    } else {
      hitVec = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    }
    XMFLOAT3 localHitDir{0.0f, 0.0f, 1.0f};
    XMStoreFloat3(&localHitDir, XMVector3TransformNormal(
                                    hitVec, XMMatrixRotationY(-page.yaw)));

    if (!page.impactTriggered && previousTime < page.hitTime &&
        t >= page.hitTime) {
      page.impactTriggered = true;
      page.mesh.TriggerImpact(page.texture.linkCenterUv, 8.0f, 0.22f,
                              localHitDir);
    }

    const float barWidth = page.width * 1.04f;
    const float barHeight = barWidth * 0.25f;
    float yTyping = page.restCenter.y + page.height * 0.18f;
    if (i == 1) {
      yTyping = page.hitWorldPos.y - 0.20f;
    } else if (i == 2) {
      yTyping += 0.72f;
    }

    const float yDocked =
        page.restCenter.y + page.height * 0.50f + barHeight * 0.56f;
    const float barAppear =
        Smooth(page.searchStart, page.searchStart + 0.18f, t);
    const float barFadeOut =
        1.0f - Smooth(page.hitTime, page.hitTime + 0.36f, t);
    const float barAlpha = barAppear * barFadeOut;
    const float barRise =
        Smooth(page.appearStart - 0.04f,
               page.appearStart + page.appearDuration * 0.68f, t);
    const float barY =
        yTyping + (yDocked - yTyping) * barRise + 0.45f * (1.0f - barFadeOut);

    if (auto *searchBarRenderer =
            ctx.world.Get<components::MeshRenderer>(page.searchBarEntity)) {
      searchBarRenderer->isVisible = barAlpha > 0.005f;
      if (searchBarRenderer->isVisible) {
        const float typingProgress =
            std::clamp((t - page.typeStart) /
                           std::max(page.typeEnd - page.typeStart, 1.0e-4f),
                       0.0f, 1.0f);
        const float hitFlash =
            Smooth(page.typeEnd - 0.02f, page.typeEnd + 0.07f, t) *
            (1.0f - Smooth(page.typeEnd + 0.12f, page.typeEnd + 0.42f, t));
        searchBarRenderer->customFlags = {3.0f, page.searchBarTex.charCount,
                                          0.0f, 0.0f};
        searchBarRenderer->articleOverlayUv = {
            typingProgress, page.searchBarTex.queryStartU,
            page.searchBarTex.queryEndU, hitFlash};
        searchBarRenderer->color = {1.0f, 1.0f, 1.0f, barAlpha};
        if (auto *searchBarTransform =
                ctx.world.Get<components::Transform>(page.searchBarEntity)) {
          const float popScale =
              0.86f + 0.14f * barAppear + 0.035f * std::sin(barAppear * kPi);
          searchBarTransform->position = {page.restCenter.x, barY,
                                          page.restCenter.z};
          searchBarTransform->scale = {barWidth * popScale,
                                       barHeight * popScale, 1.0f};
          XMStoreFloat4(&searchBarTransform->rotation,
                        XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));
        }
      }
    }

    if (auto *previewRenderer =
            ctx.world.Get<components::MeshRenderer>(page.previewEntity)) {
      const float preview =
          Smooth(page.hitTime - 0.41f, page.hitTime - 0.04f, t) *
          (1.0f - Smooth(page.hitTime, page.hitTime + 0.21f, t));
      previewRenderer->isVisible = preview > 0.01f;
      if (previewRenderer->isVisible) {
        previewRenderer->customFlags = {5.0f, 0.0f, 0.0f, 0.0f};
        previewRenderer->articleOverlayUv = {
            1.0f / std::max(1u, ctx.graphics.GetRenderWidth()),
            1.0f / std::max(1u, ctx.graphics.GetRenderHeight()), 0.0f, 0.0f};
        previewRenderer->color = {1.0f, 1.0f, 1.0f, preview};
        if (auto *previewTransform =
                ctx.world.Get<components::Transform>(page.previewEntity)) {
          previewTransform->position = {page.hitWorldPos.x + hitDir.x * 0.35f,
                                        page.hitWorldPos.y + hitDir.y * 0.35f,
                                        page.hitWorldPos.z + hitDir.z * 0.35f};
          previewTransform->scale = {2.0f, 2.0f, 1.0f};
          XMStoreFloat4(&previewTransform->rotation,
                        XMQuaternionRotationRollPitchYaw(0.0f, page.yaw, 0.0f));
        }
      }
    }

    float unfold;
    if (page.appearStart < 0.0f) {
      unfold = 1.0f;
    } else {
      unfold =
          Smooth(page.appearStart, page.appearStart + page.appearDuration, t);
    }

    if (unfold <= 0.005f) {
      renderer->isVisible = false;
      continue;
    }

    float emergeGlow;
    if (page.appearStart >= 0.0f && unfold < 1.0f) {
      emergeGlow = std::sin(unfold * kPi);
    } else {
      emergeGlow = 0.0f;
    }

    const float portal = Smooth(page.hitTime - 0.48f, page.hitTime - 0.03f, t) *
                         (1.0f - Smooth(kPortalCameraPass[i] + 0.12f,
                                        kPortalCameraPass[i] + 0.35f, t));
    const float nearLinkGlow =
        1.05f * std::exp(-std::pow((t - page.hitTime) / 0.36f, 2.0f));
    const float passage =
        Smooth(kPortalCameraPass[i] - 0.46f, kPortalCameraPass[i], t);
    const float opening = portal * (1.0f + passage);
    float pageEffect = emergeGlow;
    if (opening > 0.001f) {
      pageEffect = 1.0f + opening;
    }
    renderer->customFlags = {0.0f, pageEffect, 0.0f, 0.0f};

    const float reappear = Smooth(12.18f, 12.68f, t);
    const float midFade = 1.0f - Smooth(kPortalCameraPass[i] - 0.07f,
                                        kPortalCameraPass[i] + 0.16f, t) *
                                     (1.0f - reappear);
    const float pageAlpha = handoffFade * midFade;
    renderer->isVisible = pageAlpha > 0.01f;
    renderer->color = {1.0f, 1.0f, 1.0f, pageAlpha};
    renderer->articleOverlayUv = {nearLinkGlow, page.texture.linkCenterUv.x,
                                  page.texture.linkCenterUv.y, morph};

    const float swirl = std::sin(morph * kPi);
    const float zMorph = Smooth(11.32f, 12.43f, t);
    transform->position = {
        page.restCenter.x + (targetCenter.x - page.restCenter.x) * morph +
            swirl * kLateralSwirl[i],
        page.restCenter.y + (targetCenter.y - page.restCenter.y) * morph +
            swirl * kLiftSwirl[i],
        page.restCenter.z + (targetCenter.z - page.restCenter.z) * zMorph +
            swirl * kForwardSwirl[i]};
    if (unfold < 1.0f && morph < 0.01f) {
      transform->position.y += (barY - yDocked);
    }
    const float curYaw = page.yaw * (1.0f - morph) + assemblySpin * morph;
    const float impactAge = t - page.hitTime;
    float recoilPitch = 0.0f;
    float recoilYaw = 0.0f;
    float scalePunch = 1.0f;
    if (impactAge >= 0.0f && impactAge < 1.55f) {
      const float punchIn = std::min(impactAge / 0.055f, 1.0f);
      const float damp = std::exp(-impactAge * 3.1f);
      const float spring = std::sin(impactAge * 13.5f) * damp;
      const float planeMask = 1.0f - morph;
      const float recoilDist =
          (0.85f * punchIn * damp + 0.16f * spring) * planeMask;
      transform->position.x += hitDir.x * recoilDist;
      transform->position.y += hitDir.y * recoilDist;
      transform->position.z += hitDir.z * recoilDist;
      recoilPitch = (-0.09f * punchIn * damp + 0.03f * spring) * planeMask;
      recoilYaw = (-localHitDir.x * 0.22f * punchIn * damp) * planeMask;
      scalePunch = 1.0f + 0.065f * spring * planeMask;
    }
    transform->scale = {scalePunch, 2.0f - scalePunch, 1.0f};
    XMStoreFloat4(&transform->rotation,
                  XMQuaternionRotationRollPitchYaw(recoilPitch,
                                                   curYaw + recoilYaw, 0.0f));

    float preCurl;
    if (i < 2) {
      preCurl = Smooth(page.hitTime + 0.18f, page.hitTime + 1.45f, t) * 0.55f *
                (1.0f - Smooth(10.45f, 11.20f, t));
    } else {
      preCurl = 0.0f;
    }

    if (renderer->isVisible) {
      page.mesh.Update(ctx, dt, m_sceneClock, 0.85f, morph, preCurl, unfold,
                       kSectorSpans[i], kSectorCenters[i], kLatScales[i],
                       kCenterPhis[i]);
    }
  }
}

} // namespace game::scenes::title_cinematic
