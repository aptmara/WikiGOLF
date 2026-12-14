/**
 * @file TitleCinematicMenu.cpp
 * @brief タイトル文字とメニューの表示、待機と決定時の打ち出し。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../components/UIButton.h"
#include "../../components/UIImage.h"
#include "../../components/UIText.h"
#include "../../../core/ScreenConstants.h"
#include "../../../graphics/TextRenderer.h"
#include "../../components/Camera.h"
#include "../../components/Skybox.h"
#include <unordered_set>

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::PrepareMenu(core::GameContext &ctx) {
  m_ornamentBaseX = 0.0f;
  m_ornamentBaseY = 0.0f;
  if (const auto *orn =
          ctx.world.Get<components::UIText>(m_refs.titleOrnamentEntity)) {
    m_ornamentBaseX = orn->x;
    m_ornamentBaseY = orn->y;
  }
  m_animTexts.reserve(m_refs.uiTextItems.size());
  for (const auto &item : m_refs.uiTextItems) {
    if (const auto *ui = ctx.world.Get<components::UIText>(item.entity)) {
      m_animTexts.push_back({item.entity, ui->x, ui->y, item.startTime,
                             item.duration, item.offsetX, item.offsetY});
    }
  }
  m_animImages.reserve(m_refs.uiImageItems.size());
  for (const auto &item : m_refs.uiImageItems) {
    if (const auto *ui = ctx.world.Get<components::UIImage>(item.entity)) {
      m_animImages.push_back({item.entity, ui->x, ui->y, item.startTime,
                              item.duration, item.offsetX, item.offsetY});
    }
  }
  m_animButtons.reserve(m_refs.uiButtonItems.size());
  for (const auto &item : m_refs.uiButtonItems) {
    if (auto *btn = ctx.world.Get<components::UIButton>(item.entity)) {
      btn->opacity = 0.0f;
      btn->state = components::ButtonState::Normal;
      m_animButtons.push_back({item.entity, btn->x, btn->y, item.startTime,
                               item.duration, item.offsetX, item.offsetY});
    }
  }
  for (const auto e : m_refs.menuButtons) {
    if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
      btn->opacity = 0.0f;
      btn->state = components::ButtonState::Normal;
    }
  }
  CreateTitleLetterReveal(ctx);
  UpdateMenuLayoutAndOpacity(ctx, -kLeadIn, false);
}

void TitleCinematicDirector::CreateTitleLetterReveal(core::GameContext &ctx) {
  m_titleLetters.clear();
  const auto *logoPtr =
      ctx.world.Get<components::UIText>(m_refs.titleLogoEntity);
  if (!logoPtr || logoPtr->text.empty()) {
    return;
  }
  const components::UIText logo = *logoPtr;
  m_logoBaseX = logo.x;
  m_logoBaseY = logo.y;
  if (logo.width > 0.0f) {
    m_logoBaseW = logo.width;
  } else {
    m_logoBaseW = core::kVirtualScreenWidth;
  }
  m_logoBaseFont = logo.style.fontSize;
  m_logoBaseShadow = logo.style.shadowOffsetX;
  m_logoBaseOutline = logo.style.outlineWidth;
  MeasureMenuLogo(ctx);

  const float logoWidth = m_logoBaseW;

  std::vector<graphics::TextCharacterSlot> slots;
  if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
    slots = ctx.textRenderer->MeasureCharacterSlots(logo.text, logo.style,
                                                    logoWidth);
  }
  if (slots.size() != logo.text.size()) {
    slots.clear();
    const float approxCharW = logo.style.fontSize * 0.62f;
    const float totalW = approxCharW * static_cast<float>(logo.text.size());
    const float startLeft = (logoWidth - totalW) * 0.5f;
    slots.reserve(logo.text.size());
    for (size_t i = 0; i < logo.text.size(); ++i) {
      slots.push_back(
          {startLeft + static_cast<float>(i) * approxCharW, approxCharW});
    }
  }

  constexpr float kLetterBoxWidth = 220.0f;
  size_t nonSpaceIdx = 0;
  for (size_t i = 0; i < logo.text.size(); ++i) {
    if (logo.text[i] == L' ') {
      continue;
    }
    const auto &slot = slots[i];
    const float slotCenterX = logo.x + slot.left + slot.width * 0.5f;
    float wordPause;
    if (nonSpaceIdx >= 4) {
      wordPause = 0.10f;
    } else {
      wordPause = 0.0f;
    }
    const float startTime =
        13.90f + static_cast<float>(nonSpaceIdx) * 0.16f + wordPause;

    const ecs::Entity letterEntity = m_owner.Create(ctx.world);
    auto &lt = ctx.world.Add<components::UIText>(letterEntity);
    lt.text = std::wstring(1, logo.text[i]);
    lt.x = slotCenterX - kLetterBoxWidth * 0.5f;
    lt.y = logo.y;
    lt.width = kLetterBoxWidth;
    lt.height = 180.0f;
    lt.style = logo.style;
    lt.style.align = graphics::TextAlign::Center;
    lt.layer = logo.layer;
    lt.opacity = 0.0f;
    lt.visible = false;

    m_titleLetters.push_back({letterEntity, lt.x, lt.y, slotCenterX, startTime,
                              0.88f, logo.style.color});
    ++nonSpaceIdx;
  }
}

void TitleCinematicDirector::MeasureMenuLogo(core::GameContext &ctx) {
  const auto *logo = ctx.world.Get<components::UIText>(m_refs.titleLogoEntity);
  if (!logo) {
    return;
  }
  m_logoMenuTextW = 0.0f;
  if (m_refs.logoMenuFontSize > 0.0f) {
    auto menuStyle = logo->style;
    menuStyle.fontSize = m_refs.logoMenuFontSize;
    menuStyle.align = graphics::TextAlign::Left;
    if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
      const auto menuSlots = ctx.textRenderer->MeasureCharacterSlots(
          logo->text, menuStyle, 4000.0f);
      for (const auto &slot : menuSlots) {
        m_logoMenuTextW = std::max(m_logoMenuTextW, slot.left + slot.width);
      }
    }
    if (m_logoMenuTextW <= 0.0f) {
      m_logoMenuTextW = m_refs.logoMenuFontSize * 0.62f *
                        static_cast<float>(logo->text.size());
    }
  }
}

void TitleCinematicDirector::UpdateMenuLayoutAndOpacity(core::GameContext &ctx,
                                                        float t,
                                                        bool forceComplete) {
  const auto easeCubicOut = [](float start, float dur, float curT) {
    const float p =
        std::clamp((curT - start) / std::max(dur, 1.0e-4f), 0.0f, 1.0f);
    const float inv = 1.0f - p;
    return 1.0f - inv * inv * inv;
  };

  std::unordered_set<ecs::Entity> handled;
  handled.reserve(m_animTexts.size() + m_animImages.size() +
                  m_animButtons.size() + 4);

  constexpr float kLogoRetreatStart = 16.02f;
  constexpr float kLogoRetreatEnd = 16.72f;
  const bool logoRetreats =
      m_refs.logoMenuFontSize > 0.0f && m_logoBaseFont > 0.0f;
  float logoRetreat = 0.0f;
  if (logoRetreats) {
    logoRetreat = Smooth(kLogoRetreatStart, kLogoRetreatEnd, t);
    if (forceComplete) {
      logoRetreat = 1.0f;
    }
  }

  if (auto *orn =
          ctx.world.Get<components::UIText>(m_refs.titleOrnamentEntity)) {
    handled.insert(m_refs.titleOrnamentEntity);
    if (forceComplete) {
      orn->x = m_ornamentBaseX;
      orn->y = m_ornamentBaseY;
      orn->opacity = 1.0f - logoRetreat;
    } else {
      constexpr float kOrnStart = 14.55f;
      constexpr float kOrnDur = 1.15f;
      const float easeOut = easeCubicOut(kOrnStart, kOrnDur, t);
      orn->opacity =
          Smooth(kOrnStart, kOrnStart + kOrnDur, t) * (1.0f - logoRetreat);
      orn->x = m_ornamentBaseX;
      orn->y = m_ornamentBaseY - 10.0f * (1.0f - easeOut);
    }
  }

  const bool logoSettled =
      forceComplete || m_titleLetters.empty() || t >= 16.02f;
  if (auto *logo = ctx.world.Get<components::UIText>(m_refs.titleLogoEntity)) {
    handled.insert(m_refs.titleLogoEntity);
    if (logoSettled) {
      logo->opacity = 1.0f;
    } else {
      logo->opacity = 0.0f;
    }
    if (logoRetreats) {
      const float k = logoRetreat;

      const float fontSize = std::round(
          m_logoBaseFont + (m_refs.logoMenuFontSize - m_logoBaseFont) * k);
      const float sizeRatio = fontSize / m_logoBaseFont;
      const float baseCx = m_logoBaseX + m_logoBaseW * 0.5f;
      const float menuCx = m_refs.logoMenuRight - m_logoMenuTextW * 0.5f;
      const float cx = baseCx + (menuCx - baseCx) * k;
      logo->x = cx - m_logoBaseW * 0.5f;
      logo->width = m_logoBaseW;
      logo->y = m_logoBaseY + (m_refs.logoMenuTop - m_logoBaseY) * k;
      logo->style.fontSize = fontSize;
      logo->style.shadowOffsetX = m_logoBaseShadow * sizeRatio;
      logo->style.shadowOffsetY = m_logoBaseShadow * sizeRatio;
      logo->style.outlineWidth = std::max(1.2f, m_logoBaseOutline * sizeRatio);
    }
  }
  for (const auto &lr : m_titleLetters) {
    auto *lt = ctx.world.Get<components::UIText>(lr.entity);
    if (!lt) {
      continue;
    }
    if (logoSettled) {
      lt->visible = false;
      lt->opacity = 0.0f;
      continue;
    }
    const float p = std::clamp(
        (t - lr.startTime) / std::max(lr.duration, 1.0e-4f), 0.0f, 1.0f);
    const float alpha = Smooth(lr.startTime, lr.startTime + lr.duration, t);
    const float inv = 1.0f - p;
    const float easeOut = 1.0f - inv * inv * inv;
    lt->visible = alpha > 0.001f;
    lt->opacity = alpha;
    const float spreadX = (lr.slotCenterX - core::kVirtualScreenWidth * 0.5f) *
                          0.065f * (1.0f - easeOut);
    lt->x = lr.baseX + spreadX;
    lt->y = lr.baseY + 22.0f * (1.0f - easeOut);
    const float glint = std::sin(p * kPi) * 0.55f;
    lt->style.color = {
        lr.baseColor.x + (1.0f - lr.baseColor.x) * glint,
        lr.baseColor.y + (0.99f - lr.baseColor.y) * glint,
        lr.baseColor.z + (0.90f - lr.baseColor.z) * glint,
        lr.baseColor.w,
    };
  }

  for (const auto &rec : m_animTexts) {
    handled.insert(rec.entity);
    auto *ui = ctx.world.Get<components::UIText>(rec.entity);
    if (!ui) {
      continue;
    }
    if (forceComplete) {
      ui->x = rec.baseX;
      ui->y = rec.baseY;
      ui->opacity = 1.0f;
    } else {
      const float easeOut = easeCubicOut(rec.startTime, rec.duration, t);
      ui->opacity = Smooth(rec.startTime, rec.startTime + rec.duration, t);
      ui->x = rec.baseX + rec.offsetX * (1.0f - easeOut);
      ui->y = rec.baseY + rec.offsetY * (1.0f - easeOut);
    }
  }

  for (const auto &rec : m_animImages) {
    handled.insert(rec.entity);
    auto *ui = ctx.world.Get<components::UIImage>(rec.entity);
    if (!ui) {
      continue;
    }
    if (forceComplete) {
      ui->x = rec.baseX;
      ui->y = rec.baseY;
      ui->opacity = 1.0f;
    } else {
      const float easeOut = easeCubicOut(rec.startTime, rec.duration, t);
      ui->opacity = Smooth(rec.startTime, rec.startTime + rec.duration, t);
      ui->x = rec.baseX + rec.offsetX * (1.0f - easeOut);
      ui->y = rec.baseY + rec.offsetY * (1.0f - easeOut);
    }
  }

  for (const auto &rec : m_animButtons) {
    handled.insert(rec.entity);
    auto *btn = ctx.world.Get<components::UIButton>(rec.entity);
    if (!btn) {
      continue;
    }
    btn->visible = true;
    if (forceComplete) {
      btn->x = rec.baseX;
      btn->y = rec.baseY;
      btn->opacity = 1.0f;
    } else {
      const float easeOut = easeCubicOut(rec.startTime, rec.duration, t);
      btn->opacity = Smooth(rec.startTime, rec.startTime + rec.duration, t);
      btn->x = rec.baseX + rec.offsetX * (1.0f - easeOut);
      btn->y = rec.baseY + rec.offsetY * (1.0f - easeOut);
    }
  }

  float fallbackReveal;
  if (forceComplete) {
    fallbackReveal = 1.0f;
  } else {
    fallbackReveal = Smooth(15.20f, 16.20f, t);
  }
  for (const auto e : m_refs.fadeTexts) {
    if (handled.find(e) != handled.end()) {
      continue;
    }
    if (auto *ui = ctx.world.Get<components::UIText>(e)) {
      ui->opacity = fallbackReveal;
    }
  }
  for (const auto e : m_refs.fadeImages) {
    if (handled.find(e) != handled.end()) {
      continue;
    }
    if (auto *ui = ctx.world.Get<components::UIImage>(e)) {
      ui->opacity = fallbackReveal;
    }
  }
  for (const auto e : m_refs.menuButtons) {
    if (handled.find(e) != handled.end()) {
      continue;
    }
    if (auto *btn = ctx.world.Get<components::UIButton>(e)) {
      btn->visible = true;
      btn->opacity = fallbackReveal;
    }
  }
}

void TitleCinematicDirector::UpdateMenuIdle(core::GameContext &ctx, float dt) {
  m_sceneClock += dt;
  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 cameraEye = CameraPosition(cameraTransform);
  const XMFLOAT4 cameraRotation = CameraRotation(cameraTransform);
  UpdateBirds(ctx, m_sceneClock, kTimelineEnd);
  UpdateLilyPads(ctx, m_sceneClock, kTimelineEnd);
  UpdateAzaleaPetals(ctx, m_sceneClock, kTimelineEnd);
  UpdateButterfliesAndLeaves(ctx, m_sceneClock, kTimelineEnd, cameraEye, true);
  UpdateSceneryShockwave(ctx, kTimelineEnd, true);
  UpdateSunShafts(ctx, kTimelineEnd, cameraEye, true);
  UpdateLensFlares(ctx, cameraEye, cameraRotation, kTimelineEnd, true);

  components::TitleGrassGust gust;
  gust.active = true;
  if (const auto *last = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust.previous = last->current;
    gust.previousDirection = last->direction;
    gust.previousBallGust = last->ballGust;
  }
  gust.current = {std::sin(m_sceneClock * 0.35f) * 8.0f,
                  -5.0f + std::cos(m_sceneClock * 0.28f) * 4.0f, 0.24f, 2.4f};
  gust.direction = {0.85f, 0.52f, 0.4f, 1.15f};
  gust.ballGust = {0.0f, 0.0f, 0.0f, 1.0f};
  ctx.world.SetGlobal(gust);

  for (size_t i = 0; i < m_motes.size(); ++i) {
    auto *renderer = ctx.world.Get<components::MeshRenderer>(m_motes[i]);
    auto *transform = ctx.world.Get<components::Transform>(m_motes[i]);
    if (!renderer || !transform) {
      continue;
    }
    if (i >= 36) {
      renderer->isVisible = false;
      continue;
    }
    const float seed = static_cast<float>(i);
    const float phase = std::fmod(
        m_sceneClock * (0.10f + 0.015f * (i % 4)) + seed * 0.37f, 1.0f);
    const float alpha = std::sin(phase * kPi) * 0.26f;
    renderer->isVisible = alpha > 0.01f;
    renderer->color.w = alpha;
    if (renderer->isVisible) {
      const float xPos = (static_cast<float>(i % 9) - 4.0f) * 1.9f +
                         0.45f * std::sin(m_sceneClock * 0.8f + seed);
      const float zPos = -2.0f + static_cast<float>(i % 4) * 2.8f;
      transform->position = {xPos, 0.7f + phase * 3.6f, zPos};
      transform->rotation = cameraRotation;
      const float sz = 0.028f + 0.014f * (i % 3);
      transform->scale = {sz, sz, sz};
    }
  }
}

void TitleCinematicDirector::BeginMenuLaunch(core::GameContext &ctx) {
  if (const auto *globe =
          ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    m_launchStart = globe->position;
    m_launchBaseRot = globe->rotation;
    m_launchBaseScale = globe->scale.y;
  }
  m_launchTime = 0.0f;
  m_launchTrail.clear();
  m_launchTrailClock = 0.0f;
  m_launchActive = true;
}

void TitleCinematicDirector::UpdateMenuLaunch(core::GameContext &ctx,
                                              float dt) {
  if (!m_launchActive) {
    return;
  }
  m_launchTime += dt;
  const float tau = m_launchTime;
  const float kBaseScale = m_launchBaseScale;

  const auto cssBezier = [](float x1, float y1, float x2, float y2, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    float lo = 0.0f, hi = 1.0f, sp = t;
    for (int i = 0; i < 24; ++i) {
      sp = 0.5f * (lo + hi);
      const float inv = 1.0f - sp;
      const float x =
          3.0f * inv * inv * sp * x1 + 3.0f * inv * sp * sp * x2 + sp * sp * sp;
      if (x < t) {
        lo = sp;
      } else {
        hi = sp;
      }
    }
    const float inv = 1.0f - sp;
    return 3.0f * inv * inv * sp * y1 + 3.0f * inv * sp * sp * y2 +
           sp * sp * sp;
  };

  const auto *cameraTransform =
      ctx.world.Get<components::Transform>(m_refs.cameraEntity);
  const XMFLOAT3 cameraEye = CameraPosition(cameraTransform);
  const XMFLOAT4 cameraRotation = CameraRotation(cameraTransform);

  constexpr float kShotDuration = 0.76f;
  constexpr float kSquashAt = 0.18f;
  const float u = cssBezier(0.45f, 0.0f, 0.30f, 1.0f, tau / kShotDuration);
  if (auto *globe = ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
    const XMVECTOR camP = XMLoadFloat3(&cameraEye);
    const XMMATRIX camM =
        XMMatrixRotationQuaternion(XMLoadFloat4(&cameraRotation));
    const XMVECTOR right = camM.r[0];
    const XMVECTOR up = camM.r[1];
    const XMVECTOR fwd = camM.r[2];
    float fovY = XMConvertToRadians(45.0f);
    if (const auto *cam =
            ctx.world.Get<components::Camera>(m_refs.cameraEntity)) {
      fovY = cam->fov;
    }
    const float ty = std::tan(fovY * 0.5f);
    const float tx =
        ty * (core::kVirtualScreenWidth / core::kVirtualScreenHeight);

    const XMVECTOR rel = XMVectorSubtract(XMLoadFloat3(&m_launchStart), camP);
    const float zc = std::max(0.1f, XMVectorGetX(XMVector3Dot(rel, fwd)));
    const float ndcX0 = XMVectorGetX(XMVector3Dot(rel, right)) / (zc * tx);
    const float ndcY0 = XMVectorGetX(XMVector3Dot(rel, up)) / (zc * ty);
    const float ballPx =
        kBaseScale / zc / (2.0f * ty) * core::kVirtualScreenHeight;

    float offX = 0.0f, offY = 0.0f, scaleX = 1.0f, scaleY = 1.0f;
    const float squashDrop = 0.04f * ballPx * 0.90f;
    if (u < kSquashAt) {
      const float k = u / kSquashAt;
      offY = squashDrop * k;
      scaleX = 1.0f + 0.06f * k;
      scaleY = 1.0f - 0.10f * k;
    } else {
      const float k = (u - kSquashAt) / (1.0f - kSquashAt);
      offX = 0.55f * ballPx * k;
      offY = squashDrop + (-1.50f * ballPx - squashDrop) * k;
      scaleX = 1.06f + (0.12f - 1.06f) * k;
      scaleY = 0.90f + (0.12f - 0.90f) * k;
    }
    const float uniform = std::max(0.05f, 0.5f * (scaleX + scaleY));
    const float ndcX = ndcX0 + offX / (core::kVirtualScreenWidth * 0.5f);
    const float ndcY = ndcY0 - offY / (core::kVirtualScreenHeight * 0.5f);
    const float depth = zc / uniform;
    const XMVECTOR ray =
        XMVectorAdd(fwd, XMVectorAdd(XMVectorScale(right, ndcX * tx),
                                     XMVectorScale(up, ndcY * ty)));
    XMStoreFloat3(&globe->position,
                  XMVectorAdd(camP, XMVectorScale(ray, depth)));
    globe->scale = {kBaseScale * scaleX / uniform,
                    kBaseScale * scaleY / uniform,
                    kBaseScale * scaleX / uniform};

    const float spinAngle = 14.0f * std::max(0.0f, u - kSquashAt);
    const XMVECTOR base = XMLoadFloat4(&m_launchBaseRot);
    const XMVECTOR spin =
        XMQuaternionRotationRollPitchYaw(spinAngle, 0.0f, 0.0f);
    XMStoreFloat4(&globe->rotation, XMQuaternionMultiply(base, spin));
  }

  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_ballRibbon.entity)) {
    const float trailT = (tau - 0.12f) / kShotDuration;
    if (u > kSquashAt && trailT <= 1.0f) {
      if (const auto *globe =
              ctx.world.Get<components::Transform>(m_refs.globeEntity)) {
        m_launchTrailClock += dt;
        if (m_launchTrail.empty() || m_launchTrailClock >= 1.0f / 60.0f) {
          m_launchTrailClock = 0.0f;
          m_launchTrail.push_back(globe->position);
          if (m_launchTrail.size() > 48) {
            m_launchTrail.erase(m_launchTrail.begin());
          }
        } else {
          m_launchTrail.back() = globe->position;
        }
      }
    }
    float trailAlpha = 0.0f;
    if (trailT > 0.0f && trailT < 1.0f) {
      trailAlpha = 0.9f * std::min(trailT, 1.0f - trailT) / 0.5f;
    }

    if (m_launchTrail.size() >= 2 && trailAlpha > 0.01f) {
      const size_t n = m_launchTrail.size();
      std::vector<XMFLOAT3> points;
      points.reserve(m_ballRibbon.segmentCount + 1);
      for (size_t i = 0; i <= m_ballRibbon.segmentCount; ++i) {
        const float f = static_cast<float>(i) /
                        static_cast<float>(m_ballRibbon.segmentCount) *
                        static_cast<float>(n - 1);
        const size_t fromHead = std::min(static_cast<size_t>(f), n - 2);
        const float mix = f - static_cast<float>(fromHead);
        const auto &p = m_launchTrail[n - 1 - fromHead];
        const auto &q = m_launchTrail[n - 2 - fromHead];
        points.push_back({p.x + (q.x - p.x) * mix, p.y + (q.y - p.y) * mix,
                          p.z + (q.z - p.z) * mix});
      }
      renderer->isVisible = true;

      UpdateRibbonGeometry(ctx, m_ballRibbon, points, cameraEye, 0.9f, 0.1f,
                           {1.35f, 1.35f, 1.35f, trailAlpha},
                           {1.0f, 1.0f, 1.0f, 0.0f});
    } else {
      renderer->isVisible = false;
    }
  }

  const XMFLOAT3 contact{m_launchStart.x, m_launchStart.y - 0.3f,
                         m_launchStart.z - 1.6f};
  const float flashP = std::clamp((tau - 0.10f) / 0.30f, 0.0f, 1.0f);
  const bool showFlash = tau >= 0.10f && tau <= 0.40f;
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_shotImpactFlash)) {
    renderer->isVisible = showFlash;
    if (showFlash) {
      renderer->color.w = 0.9f * (1.0f - flashP);
    } else {
      renderer->color.w = 0.0f;
    }
  }
  if (auto *transform =
          ctx.world.Get<components::Transform>(m_shotImpactFlash)) {
    const float size = 1.0f + 3.0f * (1.0f - (1.0f - flashP) * (1.0f - flashP));
    transform->position = contact;
    transform->rotation = cameraRotation;
    transform->scale = {size, size, size};
  }
  if (auto *renderer =
          ctx.world.Get<components::MeshRenderer>(m_ballBirthHalo)) {
    renderer->isVisible = false;
  }
}

} // namespace game::scenes::title_cinematic
