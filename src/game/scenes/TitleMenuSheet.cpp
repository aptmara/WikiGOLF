/**
 * @file TitleMenuSheet.cpp
 * @brief 入力に応じてリンクの選択、スイッチの位置、メニューの表示状態を更新する。
 */
#include "TitleMenuSheet.h"
#include "TitleMenuLayout.h"
#include "TitleMenuEasing.h"
#include "title_cinematic/TitleFrameCapture.h"
#include "../../core/GameContext.h"
#include "../../ecs/World.h"
#include "../../graphics/TextRenderer.h"
#include "../../core/Input.h"
#include "../components/UIButton.h"
#include "../components/UICustomDraw.h"
#include "../components/UIText.h"
#include <algorithm>
#include <cmath>

namespace game::scenes {
using namespace title_menu;
using DirectX::XMFLOAT4;

namespace {
bool IsHoveredOrPressed(const components::UIButton &button) {
  return button.state == components::ButtonState::Hovered ||
         button.state == components::ButtonState::Pressed;
}

float EaseOut(float t) {
  return CubicBezier(0.0f, 0.0f, 0.58f, 1.0f, t);
}
float Smooth(float a, float b, float v) {
  const float t = std::clamp((v - a) / std::max(b - a, 1.0e-4f), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
float EaseIn(float t) {
  return CubicBezier(0.42f, 0.0f, 1.0f, 1.0f, t);
}
} // namespace

void TitleMenuSheet::Select(core::GameContext &ctx, int index, bool atMouse) {
  if (index < 0 || index >= static_cast<int>(m_links.size())) {
    m_selected = -1;
    m_ringAge = -1.0f;
    return;
  }
  m_selected = index;
  const Link &l = m_links[static_cast<size_t>(index)];
  m_ringCx = l.x + l.w * 0.72f;
  m_ringCy = l.y + l.h * 0.5f;
  if (atMouse) {
    const auto mouse = ctx.input.GetMousePosition();
    float mx = static_cast<float>(mouse.x), my = static_cast<float>(mouse.y);
    if (ctx.textRenderer) {
      if (const auto *g = ctx.textRenderer->FindPerspectiveGroup(kSheetPerspectiveGroup)) {
        g->Unproject(mx, my, mx, my);
      }
    }
    m_ringCx = mx;
    m_ringCy = my;
  }
  m_ringAge = 0.0f;
}

int TitleMenuSheet::HoveredLink(core::GameContext &ctx) const {
  for (int i = static_cast<int>(m_links.size()) - 1; i >= 0; --i) {
    const auto *button = ctx.world.Get<components::UIButton>(m_links[i].button);
    if (button && button->visible && IsHoveredOrPressed(*button)) {
      return i;
    }
  }
  return -1;
}

std::string TitleMenuSheet::HandleNavigation(core::GameContext &ctx, int hovered) {
  const int count = static_cast<int>(m_links.size());
  if (count == 0) {
    return {};
  }
  if (hovered >= 0) {
    const auto *button = ctx.world.Get<components::UIButton>(m_links[hovered].button);
    const bool clicked =
        button->state == components::ButtonState::Pressed && ctx.input.GetMouseButtonDown(0);
    if (hovered != m_lastHovered || clicked) {
      Select(ctx, hovered, true);
    }
  }
  m_lastHovered = hovered;
  if (ctx.input.GetKeyDown(VK_DOWN)) {
    int next = m_selected + 1;
    if (next >= count) {
      next = 0;
    }
    Select(ctx, next);
    ShowPreview(m_selected);
  } else if (ctx.input.GetKeyDown(VK_UP)) {
    int previous = m_selected - 1;
    if (previous < 0) {
      previous = count - 1;
    }
    Select(ctx, previous);
    ShowPreview(m_selected);
  } else if (m_selected >= 0 &&
             (ctx.input.GetKeyDown(VK_RETURN) || ctx.input.GetKeyDown(VK_SPACE))) {
    Select(ctx, m_selected);
    return m_links[m_selected].action;
  }
  return {};
}

void TitleMenuSheet::UpdateButtonColors(core::GameContext &ctx, bool interactive) {
  for (int i = 0; i < static_cast<int>(m_links.size()); ++i) {
    auto *face = ctx.world.Get<components::UIText>(m_links[i].face);
    if (!face) {
      continue;
    }
    if (i == m_selected) {
      face->style.bgColor = kLinkFaceOn;
    } else {
      face->style.bgColor = kLinkFace;
    }
  }
  for (const auto &tag : m_tags) {
    const auto *button = ctx.world.Get<components::UIButton>(tag.button);
    auto *face = ctx.world.Get<components::UIText>(tag.face);
    if (!button || !face) {
      continue;
    }
    float opacity = 0.001f;
    if (interactive && IsHoveredOrPressed(*button)) {
      opacity = 0.92f;
    }
    face->style.bgColor = {1.0f, 1.0f, 1.0f, opacity};
  }
}

void TitleMenuSheet::UpdateNoHintSwitch(core::GameContext &ctx, float dt, bool interactive) {
  const auto *button = ctx.world.Get<components::UIButton>(m_noHintButton);
  if (!button) {
    return;
  }
  m_noHintHovered = interactive && IsHoveredOrPressed(*button);
  float target = 0.0f;
  if (m_noHintOn) {
    target = 1.0f;
  }
  m_noHintKnobT += (target - m_noHintKnobT) * std::min(1.0f, dt * 18.0f);
  PlaceNoHintKnob(ctx);

  auto *track = ctx.world.Get<components::UIText>(m_noHintTrack);
  if (!track) {
    return;
  }
  float brightness = 1.0f;
  if (m_noHintHovered) {
    brightness = 0.85f;
  }
  const float t = m_noHintKnobT;
  const XMFLOAT4 &off = kNoHintOffTrack;
  const XMFLOAT4 &on = kNoHintOnColor;
  track->style.bgColor = {(off.x + (on.x - off.x) * t) * brightness,
                          (off.y + (on.y - off.y) * t) * brightness,
                          (off.z + (on.z - off.z) * t) * brightness, 1.0f};
}

std::string TitleMenuSheet::Update(core::GameContext &ctx, float dt, bool interactive) {
  interactive = interactive && m_ready && m_menuVisible;
  std::string activated;
  int mouseTarget = -1;
  if (interactive) {
    mouseTarget = HoveredLink(ctx);
    activated = HandleNavigation(ctx, mouseTarget);
    if (mouseTarget < 0) {
      const auto *button = ctx.world.Get<components::UIButton>(m_noHintButton);
      if (button && button->visible && IsHoveredOrPressed(*button)) {
        mouseTarget = NoHintTarget();
      }
    }
  }
  UpdateButtonColors(ctx, interactive);
  UpdateNoHintSwitch(ctx, dt, interactive);
  UpdatePreview(ctx, dt, interactive, mouseTarget, activated);
  UpdateRings(ctx, dt);
  return activated;
}

void TitleMenuSheet::UpdateRings(core::GameContext &ctx, float dt) {
  if (m_ringAge >= 0.0f) {
    m_ringAge += dt;
  }
  for (size_t i = 0; i < m_rings.size(); ++i) {
    auto *line = ctx.world.Get<components::UIText>(m_rings[i].line);
    auto *glow = ctx.world.Get<components::UIText>(m_rings[i].glow);
    if (!line || !glow) {
      continue;
    }
    const float local = m_ringAge - kRingStagger * static_cast<float>(i);
    if (m_ringAge < 0.0f || local < 0.0f || local > kRingDuration) {
      line->visible = glow->visible = false;
      continue;
    }

    const float e = EaseOut(local / kRingDuration);
    const float scale = 0.15f + 1.0f * e;
    const float alpha = 0.95f * (1.0f - e);

    const float lineW = kRingLine * scale;

    const float d = (kRingSize - kRingLine) * scale;
    line->x = m_ringCx - d * 0.5f;
    line->y = m_ringCy - d * 0.5f;
    line->width = line->height = d;
    line->style.cornerRadius = d * 0.5f;
    line->style.borderWidth = lineW;
    line->style.borderColor = {1.0f, 1.0f, 1.0f, 0.95f * alpha};
    line->visible = true;

    const float glowW = (kRingLine + 1.0f * kScreenWidthPercent) * scale;
    const float gd = kRingSize * scale;
    glow->x = m_ringCx - gd * 0.5f;
    glow->y = m_ringCy - gd * 0.5f;
    glow->width = glow->height = gd;
    glow->style.cornerRadius = gd * 0.5f;
    glow->style.borderWidth = glowW;
    glow->style.borderColor = {1.0f, 1.0f, 1.0f, 0.50f * alpha};
    glow->visible = true;
  }
}

void TitleMenuSheet::ResetHighlight(core::GameContext &ctx) {
  m_selected = -1;
  m_lastHovered = -1;
  m_ringAge = -1.0f;
  HidePreview();
  m_previewLastMouseTarget = -1;
  for (const auto &link : m_links) {
    if (auto *face = ctx.world.Get<components::UIText>(link.face)) {
      face->style.bgColor = kLinkFace;
    }
  }
  for (const auto &tag : m_tags) {
    if (auto *face = ctx.world.Get<components::UIText>(tag.face)) {
      face->style.bgColor = {1.0f, 1.0f, 1.0f, 0.001f};
    }
  }
  UpdateRings(ctx, 0.0f);
}

bool TitleMenuSheet::ContainsPointer(core::GameContext &ctx) const {
  if (m_reveals.empty()) {
    return false;
  }
  const auto mouse = ctx.input.GetMousePosition();
  float mx = static_cast<float>(mouse.x), my = static_cast<float>(mouse.y);
  if (ctx.textRenderer) {
    if (const auto *g = ctx.textRenderer->FindPerspectiveGroup(kSheetPerspectiveGroup)) {
      g->Unproject(mx, my, mx, my);
    }
  }
  constexpr float kPad = 8.0f;
  if (mx >= kSheetLeft - kPad && mx <= kSheetLeft + kSheetWidth + kPad && my >= kSheetTop - kPad &&
      my <= kSheetTop + kSheetHeight + kPad) {
    return true;
  }

  if (m_previewTarget >= 0 && ctx.textRenderer) {
    float x, y, w, h, arrowY;
    if (PreviewRect(*ctx.textRenderer, x, y, w, h, arrowY)) {
      return mouse.x >= x && mouse.x <= x + w && mouse.y >= y && mouse.y <= y + h;
    }
  }
  return false;
}

void TitleMenuSheet::SetVisible(core::GameContext &ctx, bool visible) {
  m_menuVisible = visible;
  if (!visible) {
    ResetHighlight(ctx);
  }
  ApplyIntro(ctx);
}

void TitleMenuSheet::SetNoHint(core::GameContext &ctx, bool on) {
  (void)ctx;
  m_noHintOn = on;
}

void TitleMenuSheet::BeginLaunch(core::GameContext &ctx) {
  HidePreview();
  m_previewPinTarget = -1;
  UpdateLaunch(ctx, 0.0f);
}

void TitleMenuSheet::UpdateLaunch(core::GameContext &ctx, float elapsed) {
  const float local = elapsed - kFlashDelay;
  float opacity = 0.0f, scale = 0.0f;
  if (local >= 0.0f) {
    const float u = EaseIn(local / kFlashDuration);
    if (u < 0.3f) {
      opacity = u / 0.3f;
      scale = 0.4f + 1.6f * (u / 0.3f);
    } else {
      opacity = 1.0f;
      scale = 2.0f + 24.0f * (u - 0.3f) / 0.7f;
    }
  }
  const float radius = kFlashBase * 0.5f * scale;

  const float drawRadius = radius;

  const auto gradient = [](float rho) {
    if (rho >= 1.02f) {
      return 0.0f;
    }
    if (rho >= 0.78f) {
      return 0.85f * (1.02f - rho) / 0.24f;
    }
    if (rho >= 0.49f) {
      return 0.85f + 0.15f * (0.78f - rho) / 0.29f;
    }
    return 1.0f;
  };
  const size_t n = m_flashDiscs.size();
  float prevCoverage = 0.0f;
  for (size_t i = 0; i < n; ++i) {
    auto *t = ctx.world.Get<components::UIText>(m_flashDiscs[i]);
    if (!t) {
      continue;
    }
    const float ratio = 1.02f - (1.02f - 0.49f) * static_cast<float>(i + 1) / static_cast<float>(n);
    const float coverage = gradient(ratio + 1.0e-4f);
    float layerAlpha = 0.0f;
    if (prevCoverage < 1.0f) {
      layerAlpha = std::clamp((coverage - prevCoverage) / (1.0f - prevCoverage), 0.0f, 1.0f);
    }
    prevCoverage = coverage;

    const float d = 2.0f * drawRadius * (ratio + (1.02f - 0.49f) / static_cast<float>(n));
    if (opacity <= 0.0f || d < 1.0f || layerAlpha <= 0.0f) {
      t->visible = false;
      continue;
    }
    t->x = kFlashCx - d * 0.5f;
    t->y = kFlashCy - d * 0.5f;
    t->width = t->height = d;
    t->style.cornerRadius = d * 0.5f;
    t->style.bgColor = {1.0f, 1.0f, 1.0f, layerAlpha * opacity};
    t->visible = true;
  }

  if (auto *cover = ctx.world.Get<components::UIText>(m_flashCover)) {
    const float core = radius * 0.49f;
    const float k =
        std::clamp((core - 640.0f) / (kFlashBase * 0.5f * 26.0f * 0.49f - 640.0f), 0.0f, 1.0f);
    cover->opacity = k * k * (3.0f - 2.0f * k);
    cover->visible = cover->opacity > 0.0f;
  }
}

void TitleMenuSheet::SyncIntro(core::GameContext &ctx, float clock, bool skipped) {
  if (skipped) {
    SkipIntro(ctx);
    return;
  }
  SetIntroClock(ctx, clock);
}

bool TitleMenuSheet::AdvanceIntro(core::GameContext &ctx, float dt) {
  if (m_introDone) {
    return false;
  }

  bool canSkip = !m_ready && m_introClock >= 0.0f;
#ifdef WIKIGOLF_DEBUG_TOOLS
  canSkip = canSkip && !title_cinematic::TitleFrameCapture::Instance().IsActive();
#endif
  if (canSkip) {
    bool pressed = ctx.input.GetMouseButtonDown(0);
    for (int key = 8; key < 255 && !pressed; ++key) {
      pressed = ctx.input.GetKeyDown(key);
    }
    if (pressed) {
      SkipIntro(ctx);
      return true;
    }
  }
  SetIntroClock(ctx, m_introClock + dt);
  return false;
}

void TitleMenuSheet::SkipIntro(core::GameContext &ctx) {
  m_introDone = true;
  m_ready = true;
  m_introClock = std::max(m_introClock, kIntroEnd);
  ApplyIntro(ctx);
}

void TitleMenuSheet::SetIntroClock(core::GameContext &ctx, float clock) {
  m_introClock = clock;
  if (clock >= kIntroEnd) {
    m_introDone = true;
  }
  if (clock >= kInputEnabled) {
    m_ready = true;
  }
  ApplyIntro(ctx);
}

void TitleMenuSheet::PlaceNoHintKnob(core::GameContext &ctx) {
  auto *track = ctx.world.Get<components::UIText>(m_noHintTrack);
  if (auto *knob = ctx.world.Get<components::UIText>(m_noHintKnob); knob && track) {
    knob->x = track->x + 2.0f + (m_noHintKnobOnX - m_noHintKnobOffX) * m_noHintKnobT;
  }
}

void TitleMenuSheet::ApplyIntro(core::GameContext &ctx) {
  const float c = m_introClock;
  const bool show = m_menuVisible;

  for (const Reveal &r : m_reveals) {
    auto *t = ctx.world.Get<components::UIText>(r.entity);
    if (!t) {
      continue;
    }
    float opacity = 1.0f, ease = 1.0f;
    if (!m_introDone) {
      const float p = std::clamp((c - r.start) / std::max(r.duration, 1.0e-4f), 0.0f, 1.0f);
      if (r.fadeOnly) {
        opacity = EaseInOut(p);
      } else {
        opacity = Smooth(r.start, r.start + r.duration, c);
        const float inv = 1.0f - p;
        ease = 1.0f - inv * inv * inv;
      }
    }
    t->opacity = opacity;
    t->x = r.baseX + r.offsetX * (1.0f - ease);
    t->y = r.baseY + r.offsetY * (1.0f - ease);
    t->visible = show && opacity > 0.001f;
  }

  auto setButton = [&](ecs::Entity e) {
    if (auto *b = ctx.world.Get<components::UIButton>(e)) {
      b->visible = show && m_ready;
      b->opacity = 1.0f;
    }
  };
  for (const auto &link : m_links) {
    setButton(link.button);
  }
  for (const auto &tag : m_tags) {
    setButton(tag.button);
  }
  setButton(m_noHintButton);

  auto setDraw = [&](ecs::Entity e, bool visible) {
    if (auto *d = ctx.world.Get<components::UICustomDraw>(e)) {
      d->visible = visible;
    }
  };
  setDraw(m_searchDraw, show && !m_introDone && c >= kSearchStart && c < kSheetOpen + 0.9f);
  setDraw(m_shadowDraw, show && c >= kSheetOpen);
  setDraw(m_headingDraw, show && (m_introDone || c >= kSheetOpen));
  setDraw(m_previewDraw, show && m_previewTarget >= 0);

  PlaceNoHintKnob(ctx);
}

} // namespace game::scenes
