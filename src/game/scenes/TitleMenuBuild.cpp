/**
 * @file TitleMenuBuild.cpp
 * @brief メニューの項目とクリック範囲を配置し、描画関数を登録する。
 */
#include "TitleMenuSheet.h"
#include "TitleMenuLayout.h"
#include "TitleMenuArt.h"
#include "../../core/BuildEdition.h"
#include <span>
#include "../../core/GameContext.h"
#include "../../ecs/World.h"
#include "../../graphics/TextRenderer.h"
#include "../components/UIButton.h"
#include "../components/UICustomDraw.h"
#include "../components/UIText.h"
#include <algorithm>
#include <cmath>

namespace game::scenes {
using namespace title_menu;
using DirectX::XMFLOAT4;

namespace {
/** @brief 表示開始時刻と継続時間は秒、開始位置のずれは仮想画面上のピクセル。 */
struct RevealTiming {
  float start;
  float duration;
  float offsetX;
  float offsetY;
  bool fadeOnly = false;
};

struct MenuItem {
  const wchar_t *label;
  const char *action;
};

constexpr MenuItem kLinks[] = {
    {L"はじめから", "new_game"}, {L"チュートリアル", "tutorial"}, {L"デイリーチャレンジ", "daily"},
    {L"コース選択", "course"},   {L"オプション", "option"},
};
constexpr MenuItem kTrialLinks[] = {
    {L"チュートリアルから遊ぶ", "tutorial"},
    {L"オプション", "option"},
};
constexpr MenuItem kTags[] = {
    {L"実績", "achievement"},
    {L"ランキング", "ranking"},
    {L"感想を送る", "feedback"},
    {L"終了", "exit"},
};
constexpr MenuItem kTrialTags[] = {
    {L"感想を送る", "feedback"},
    {L"終了", "exit"},
};

graphics::TextStyle MakeStyle(const char *family, float size, const XMFLOAT4 &color) {
  graphics::TextStyle s;
  s.fontFamily = family;
  s.fontSize = size;
  s.color = color;
  return s;
}

/** @brief 1 行の文字列の幅を測ります（測れなければ概算）。 */
float MeasureWidth(core::GameContext &ctx, const std::wstring &text,
                   const graphics::TextStyle &style) {
  if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
    const auto slots = ctx.textRenderer->MeasureCharacterSlots(text, style, 4000.0f);
    if (!slots.empty() && slots.size() == text.size()) {
      float l = slots.front().left, r = l;
      for (const auto &s : slots) {
        l = std::min(l, s.left);
        r = std::max(r, s.left + s.width);
      }
      return r - l;
    }
  }
  float w = 0.0f;
  for (const wchar_t ch : text) {
    float advance = 1.0f;
    if (ch < 0x80) {
      advance = 0.55f;
    }
    w += advance * style.fontSize;
  }
  return w;
}

} // namespace

void TitleMenuSheet::Build(core::GameContext &ctx, const CreateEntityFn &create,
                           title_cinematic::TitleCinematicRefs &, bool tutorialIsNew) {
  m_ctx = &ctx;
  m_links.clear();
  m_tags.clear();
  m_reveals.clear();
  m_selected = -1;
  m_lastHovered = -1;
  m_ringAge = -1.0f;
  m_introClock = -1.0f;
  m_introDone = false;
  m_ready = false;
  m_menuVisible = true;
  m_previewTarget = -1;
  m_previewLeaveTime = -1.0f;
  m_previewPinned = false;
  m_previewPinTarget = -1;
  m_previewLastMouseTarget = -1;
  m_previewOnCard = false;
  m_previewLayoutValid = false;

  if (ctx.textRenderer) {
    graphics::UiPerspective tilt;
    constexpr float kMargin = 48.0f;
    tilt.bounds = {kSheetLeft - kMargin, kSheetTop - kMargin, kSheetLeft + kSheetWidth + kMargin,
                   kSheetTop + kSheetHeight + kMargin};
    tilt.originX = kSheetLeft + kSheetWidth * 0.5f;
    tilt.originY = kSheetTop + kSheetHeight * 0.5f;
    tilt.rotateYDeg = kSheetTiltDeg;
    tilt.perspective = kSheetPerspective;
    ctx.textRenderer->SetPerspectiveGroup(kSheetPerspectiveGroup, tilt);
  }

  const RevealTiming sheetTiming{kIntroAnchor, 0.3f, 0.0f, 0.0f, true};
  const RevealTiming headingTiming{kIntroAnchor + 0.12f, 0.6f, -14.0f, 0.0f};
  auto addRaw = [&](const std::wstring &text, float x, float y, float w, float h,
                    const graphics::TextStyle &style, int layer, const RevealTiming &timing) {
    const ecs::Entity e = create();
    auto &t = ctx.world.Add<components::UIText>(e);
    t.text = text;
    t.x = x;
    t.y = y;
    t.width = w;
    t.height = h;
    t.style = style;
    t.layer = layer;
    t.perspectiveGroup = kSheetPerspectiveGroup;
    t.visible = false;
    t.opacity = 0.0f;
    m_reveals.push_back({e, x, y, timing.start - kIntroAnchor + kSheetOpen, timing.duration,
                         timing.offsetX, timing.offsetY, timing.fadeOnly});
    return e;
  };

  auto addText = [&](const std::wstring &text, float x, float y, float w, float h,
                     graphics::TextStyle style, int layer, const RevealTiming &timing,
                     ecs::Entity *background = nullptr) {
    if (style.valign != graphics::TextVAlign::Middle || text.empty() || h <= 0.0f) {
      return addRaw(text, x, y, w, h, style, layer, timing);
    }
    style.valign = graphics::TextVAlign::Top;
    if (style.bgColor.w > 0.0f || style.borderWidth > 0.0f) {
      const ecs::Entity panel = addRaw(L"", x, y, w, h, style, layer, timing);
      if (background) {
        *background = panel;
      }
      style.bgColor = {0.0f, 0.0f, 0.0f, 0.0f};
      style.borderWidth = 0.0f;
      ++layer;
    }
    float textHeight = -1.0f;
    if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
      float maxWidth = w;
      if (maxWidth <= 0.0f) {
        maxWidth = core::kVirtualScreenWidth;
      }
      textHeight = ctx.textRenderer->MeasureTextHeight(text, style, maxWidth);
    }
    if (textHeight <= 0.0f) {
      textHeight = style.fontSize * 1.33f;
    }
    return addRaw(text, x, y + (h - textHeight) * 0.5f, w, 0.0f, style, layer, timing);
  };

  auto addBox = [&](float x, float y, float w, float h, const XMFLOAT4 &bg, float radius, int layer,
                    const RevealTiming &timing) {
    graphics::TextStyle s;
    s.bgColor = bg;
    s.cornerRadius = radius;
    return addText(L"", x, y, w, h, s, layer, timing);
  };

  auto addHit = [&](const std::string &action, float x, float y, float w, float h) {
    const ecs::Entity e = create();
    auto &b = ctx.world.Add<components::UIButton>(e);
    b.action = action;
    b.label.clear();
    b.x = x;
    b.y = y;
    b.width = w;
    b.height = h;
    b.normalColor = b.hoverColor = b.pressedColor = {0.0f, 0.0f, 0.0f, 0.0f};
    b.perspectiveGroup = kSheetPerspectiveGroup;
    b.visible = false;
    return e;
  };

  {
    const float dy = 1.2f * kScreenWidthPercent;
    const float spreads[3] = {14.0f, 8.0f, 2.0f};
    const float alphas[3] = {0.06f, 0.09f, 0.13f};
    for (int i = 0; i < 3; ++i) {
      const float spread = spreads[i];
      addBox(kSheetLeft - spread, kSheetTop + dy - spread, kSheetWidth + 2.0f * spread,
             kSheetHeight + 2.0f * spread, {0.118f, 0.196f, 0.078f, alphas[i]},
             0.6f * kScreenWidthPercent + spread, 9, sheetTiming);
    }
  }

  {
    graphics::TextStyle s;
    s.bgColor = {0.965f, 0.945f, 0.890f, 1.0f};
    s.cornerRadius = 0.6f * kScreenWidthPercent;
    s.borderWidth = kSheetBorder;
    s.borderColor = {0.890f, 0.812f, 0.561f, 1.0f};

    const float half = kSheetBorder * 0.5f;
    addText(L"", kSheetLeft + half, kSheetTop + half, kSheetWidth - kSheetBorder,
            kSheetHeight - kSheetBorder, s, 10, sheetTiming);
  }

  float y = kSheetTop + kSheetBorder + kPadTop;

  {
    auto s = MakeStyle(menu_art::SerifHeadingFont(false), 0.95f * kScreenWidthPercent,
                       {0.478f, 0.478f, 0.478f, 1.0f});
    addText(L"W I K I P E D I A", kContentLeft, y, kContentWidth, 17.0f, s, 12, headingTiming);
    y += 17.0f;
  }

  {
    y += 0.2f * kScreenWidthPercent;
    const float headingHeight = kHeadingFontSize * 1.15f;
    m_headingCenterY = y + headingHeight * 0.5f - kSheetTop;
    m_headingX = kContentLeft - kSheetLeft;

    if constexpr (!core::kTrialBuild) {
      const float trackWidth = 2.9f * kScreenWidthPercent, trackHeight = 1.6f * kScreenWidthPercent;
      const float trackX = kContentLeft + kContentWidth - trackWidth;
      const float trackY = y + (headingHeight - trackHeight) * 0.5f;
      auto labelStyle = MakeStyle("Yu Gothic UI Semibold", 1.15f * kScreenWidthPercent, kMute);
      labelStyle.valign = graphics::TextVAlign::Middle;
      const float labelWidth = MeasureWidth(ctx, L"ノーヒント", labelStyle);
      const float labelX = trackX - 0.6f * kScreenWidthPercent - labelWidth;
      addText(L"ノーヒント", labelX, y, labelWidth + 4.0f, headingHeight, labelStyle, 12,
              headingTiming);
      m_noHintTrack = addBox(trackX, trackY, trackWidth, trackHeight, kNoHintOffTrack,
                             trackHeight * 0.5f, 12, headingTiming);
      const float knobDiameter = trackHeight - 4.0f;
      m_noHintKnobOffX = trackX + 2.0f;
      m_noHintKnobOnX = trackX + trackWidth - 2.0f - knobDiameter;
      m_noHintKnob = addBox(m_noHintKnobOffX, trackY + 2.0f, knobDiameter, knobDiameter,
                            {1.0f, 1.0f, 1.0f, 1.0f}, knobDiameter * 0.5f, 13, headingTiming);
      m_noHintButton = addHit("oni_mode", labelX - 6.0f, trackY - 6.0f,
                              trackX + trackWidth - labelX + 12.0f, trackHeight + 12.0f);

      m_noHintRect = {labelX, trackY + trackHeight * 0.5f - 12.5f, trackX + trackWidth - labelX,
                      25.0f};
    }
    y += headingHeight + 0.6f * kScreenWidthPercent;
    addBox(kContentLeft, y, kContentWidth, 0.1f * kScreenWidthPercent,
           {0.635f, 0.663f, 0.694f, 1.0f}, 0.0f, 12, headingTiming);
    y += 0.1f * kScreenWidthPercent;
  }

  y += 1.2f * kScreenWidthPercent;

  {
    std::span<const MenuItem> items = kLinks;
    if constexpr (core::kTrialBuild) {
      items = kTrialLinks;
    }
    auto labelStyle = MakeStyle("Yu Gothic UI Bold", kLinkFontSize, kLinkBlue);
    labelStyle.valign = graphics::TextVAlign::Middle;
    auto arrowStyle = MakeStyle("Yu Gothic UI", 1.5f * kScreenWidthPercent, kLinkBlue);
    arrowStyle.valign = graphics::TextVAlign::Middle;
    arrowStyle.align = graphics::TextAlign::Right;

    for (size_t i = 0; i < items.size(); ++i) {
      const RevealTiming linkTiming{kIntroAnchor + kFirstLinkDelay +
                                        kLinkStagger * static_cast<float>(i),
                                    kLinkDuration, kLinkOffsetX, 0.0f};
      Link link;
      link.action = items[i].action;
      link.x = kContentLeft;
      link.y = y;
      link.w = kContentWidth;
      link.h = kLinkHeight;

      link.edge = addBox(link.x, link.y, link.w, link.h, kLinkBlue, kLinkRadius, 11, linkTiming);
      link.face = addBox(link.x, link.y, link.w, link.h - kLinkEdge, kLinkFace, kLinkRadius, 12,
                         linkTiming);
      const float textX = link.x + kLinkPaddingX;
      link.label = addText(items[i].label, textX, link.y, link.w - 2.0f * kLinkPaddingX,
                           link.h - kLinkEdge, labelStyle, 13, linkTiming);
      link.arrow = addText(L"▶", link.x + link.w - kLinkPaddingX - 40.0f, link.y, 40.0f,
                           link.h - kLinkEdge, arrowStyle, 13, linkTiming);
      if (link.action == "tutorial" && tutorialIsNew) {
        const float labelWidth = MeasureWidth(ctx, items[i].label, labelStyle);
        auto badge = MakeStyle("Yu Gothic UI Bold", 11.0f, {1.0f, 1.0f, 1.0f, 1.0f});
        badge.bgColor = {0.80f, 0.20f, 0.20f, 1.0f};
        badge.cornerRadius = 3.0f;
        badge.align = graphics::TextAlign::Center;
        badge.valign = graphics::TextVAlign::Middle;
        const float badgeHeight = 18.0f;
        link.badge = addText(L"NEW", textX + labelWidth + 10.0f,
                             link.y + (link.h - kLinkEdge - badgeHeight) * 0.5f, 38.0f, badgeHeight,
                             badge, 13, linkTiming);
      }
      link.button = addHit(link.action, link.x, link.y, link.w, link.h);
      m_links.push_back(link);
      y += kLinkHeight + kLinkGap;
    }
    y -= kLinkGap;
  }

  if constexpr (core::kTrialBuild) {
    y += 1.0f * kScreenWidthPercent;
    auto s = MakeStyle("Yu Gothic UI", 1.15f * kScreenWidthPercent, kMute);
    addText(L"体験版です。チュートリアルと、その後の 1 プレイを遊べます。", kContentLeft, y,
            kContentWidth, 40.0f, s, 12, {kIntroAnchor + 0.55f, 0.6f, 0.0f, 8.0f});
    y += 40.0f;
  }

  {
    y += 1.1f * kScreenWidthPercent;
    std::span<const MenuItem> items = kTags;
    if constexpr (core::kTrialBuild) {
      items = kTrialTags;
    }
    auto s = MakeStyle("Yu Gothic UI Semibold", 1.05f * kScreenWidthPercent, kLinkBlue);
    s.align = graphics::TextAlign::Center;
    s.valign = graphics::TextVAlign::Middle;

    s.bgColor = {1.0f, 1.0f, 1.0f, 0.001f};
    s.borderWidth = 0.08f * kScreenWidthPercent;
    s.borderColor = {0.624f, 0.690f, 0.839f, 1.0f};
    s.cornerRadius = 0.4f * kScreenWidthPercent;
    const float h = s.fontSize * 1.45f + 0.4f * kScreenWidthPercent + 2.0f;
    float x = kContentLeft;
    for (size_t i = 0; i < items.size(); ++i) {
      const float w = MeasureWidth(ctx, items[i].label, s) + 1.6f * kScreenWidthPercent + 2.0f;
      const float start = kIntroAnchor + kFirstTagDelay + kTagStagger * static_cast<float>(i);
      Tag tag;
      tag.action = items[i].action;
      addText(items[i].label, x, y, w, h, s, 12, {start, 0.5f, 0.0f, 8.0f}, &tag.face);
      tag.button = addHit(tag.action, x, y, w, h);
      m_tags.push_back(tag);
      x += w + 0.6f * kScreenWidthPercent;
    }
  }

  CreateSelectionRings(ctx, create);
  RegisterDrawCallbacks(ctx, create);
  CreateLaunchOverlay(ctx, create);
}

void TitleMenuSheet::CreateSelectionRings(core::GameContext &ctx, const CreateEntityFn &create) {
  for (auto &ring : m_rings) {
    for (ecs::Entity *slot : {&ring.glow, &ring.line}) {
      *slot = create();
      auto &t = ctx.world.Add<components::UIText>(*slot);
      t.text.clear();
      t.style.bgColor = {1.0f, 1.0f, 1.0f, 0.001f};
      t.style.borderColor = {1.0f, 1.0f, 1.0f, 0.0f};
      t.layer = 15;
      if (slot == &ring.line) {
        t.layer = 16;
      }
      t.perspectiveGroup = kSheetPerspectiveGroup;
      t.visible = false;
    }
  }
}

void TitleMenuSheet::RegisterDrawCallbacks(core::GameContext &ctx, const CreateEntityFn &create) {
  auto makeDraw = [&](int layer, int group,
                      void (TitleMenuSheet::*fn)(graphics::TextRenderer &) const) {
    const ecs::Entity e = create();
    auto &d = ctx.world.Add<components::UICustomDraw>(e);
    d.layer = layer;
    d.perspectiveGroup = group;
    d.visible = false;
    d.draw = [this, fn](graphics::TextRenderer &tr) { (this->*fn)(tr); };
    return e;
  };
  m_shadowDraw = makeDraw(12, kSheetPerspectiveGroup, &TitleMenuSheet::DrawLinkShadows);
  m_searchDraw = makeDraw(20, kSheetPerspectiveGroup, &TitleMenuSheet::DrawSearch);

  m_headingDraw = makeDraw(21, kSheetPerspectiveGroup, &TitleMenuSheet::DrawHeading);
  m_previewDraw = makeDraw(30, 0, &TitleMenuSheet::DrawPreview);
}

void TitleMenuSheet::CreateLaunchOverlay(core::GameContext &ctx, const CreateEntityFn &create) {
  for (size_t i = 0; i < m_flashDiscs.size(); ++i) {
    m_flashDiscs[i] = create();
    auto &t = ctx.world.Add<components::UIText>(m_flashDiscs[i]);
    t.text.clear();
    t.style.bgColor = {1.0f, 1.0f, 1.0f, 0.0f};
    t.layer = 200 + static_cast<int>(i);
    t.visible = false;
  }
  {
    m_flashCover = create();
    auto &t = ctx.world.Add<components::UIText>(m_flashCover);
    t.text.clear();
    t.x = 0.0f;
    t.y = 0.0f;
    t.width = core::kVirtualScreenWidth;
    t.height = core::kVirtualScreenHeight;
    t.style.bgColor = {1.0f, 1.0f, 1.0f, 1.0f};
    t.fullScreenCover = true;
    t.opacity = 0.0f;
    t.layer = 230;
    t.visible = false;
  }
}

} // namespace game::scenes
