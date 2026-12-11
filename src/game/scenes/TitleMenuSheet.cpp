/**
 * @file TitleMenuSheet.cpp
 * @brief タイトルメニューの「記事ページ」と決定時の白い光の実装
 *
 * 寸法は改善案 HTML の値（cqw 単位）を 1280 幅に換算したもの。1cqw = 12.8px。
 */

#include "TitleMenuSheet.h"
#include "TitleMenuArt.h"
#include "title_cinematic/TitleCinematicDirector.h"
#include "title_cinematic/TitleFrameCapture.h"
#include "../../core/BuildEdition.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../ecs/World.h"
#include "../../graphics/TextRenderer.h"
#include "../components/UIButton.h"
#include "../components/UICustomDraw.h"
#include "../components/UIText.h"
#include <algorithm>
#include <cmath>
#include <windows.h>

namespace game::scenes {

using DirectX::XMFLOAT4;

namespace {

constexpr float kCq = 12.8f; // HTML の 1cqw
constexpr int kSheetPerspectiveGroup = 1; // 紙を傾けて描くまとまりの番号
constexpr float kSheetTiltDeg = 14.0f;    // 紙の傾き（見本: rotateY(14deg)）

// --- 検索から紙が開く導入の時刻（見本 play() の秒数。0 はロゴが退く頃 = kIntroAnchor）---
constexpr float kOpenAt = 2.95f;   // 検索欄が見出しへ移り、紙が現れ始める
constexpr float kReadyAt = 3.85f;  // 操作できるようになる
constexpr float kDoneAt = 4.4f;    // 紙の中身がすべて入りきる

// --- プレビュー札（見本 .pv）---
constexpr float kPvWidth = 368.0f;
constexpr float kPvPicH = 0.0f;  // 札は文章だけにする（挿絵は出さない）
constexpr float kPvGap = 26.0f;       // 対象の右端から札までの距離
constexpr float kPvShowSec = 0.2f;    // 浮き上がる時間
constexpr float kPvLeaveSec = 0.3f;   // 外してから消すまで

// --- 紙（.sheet）---
constexpr float kSheetX = 4.0f * 12.8f;       // left:4%
constexpr float kSheetY = 180.0f;             // top:25%
constexpr float kSheetW = 33.0f * 12.8f;      // width:33%
constexpr float kSheetH = 458.0f;             // ミッション行を外した分（約 31.6px）だけ低い
constexpr float kSheetBorder = 0.25f * kCq;
constexpr float kPadTop = 1.6f * kCq;
constexpr float kPadSide = 2.2f * kCq;
constexpr float kInnerX = kSheetX + kSheetBorder + kPadSide;
constexpr float kInnerW = kSheetW - 2.0f * (kSheetBorder + kPadSide);

// --- リンク（.sheet a）---
constexpr float kLinkGap = 0.75f * kCq;
constexpr float kLinkPadV = 0.85f * kCq;
constexpr float kLinkPadH = 1.4f * kCq;
constexpr float kLinkFont = 1.9f * kCq;
constexpr float kLinkEdge = 0.2f * kCq;  // 下の青い線
constexpr float kLinkH = kLinkFont + 2.0f * kLinkPadV + kLinkEdge;
constexpr float kLinkRadius = 0.5f * kCq;

// --- 白い輪（.rings）---
constexpr float kRingSize = 9.0f * kCq;
constexpr float kRingLine = 0.35f * kCq;
constexpr float kRingDuration = 0.70f;
constexpr float kRingStagger = 0.12f;

// --- 決定時の白い光（.flash / .go）---
// 球の静止位置を画面に写した点（メニューのカメラは固定）
constexpr float kFlashCx = 640.0f;
constexpr float kFlashCy = 345.0f;
constexpr float kFlashBase = 10.0f * kCq;
constexpr float kFlashDelay = 0.16f;
constexpr float kFlashDuration = 0.90f;

const XMFLOAT4 kLinkBlue{0.165f, 0.310f, 0.659f, 1.0f};   // #2a4fa8
const XMFLOAT4 kWikiBlue{0.200f, 0.400f, 0.800f, 1.0f};   // #3366cc
const XMFLOAT4 kLinkFace{0.914f, 0.929f, 0.965f, 1.0f};   // #e9edf6
const XMFLOAT4 kLinkFaceOn{1.0f, 1.0f, 1.0f, 1.0f};
const XMFLOAT4 kInk{0.125f, 0.129f, 0.133f, 1.0f};        // #202122
const XMFLOAT4 kMute{0.329f, 0.349f, 0.365f, 1.0f};       // #54595d
const XMFLOAT4 kNoHintOnColor{0.80f, 0.20f, 0.20f, 1.0f};
const XMFLOAT4 kNoHintOffTrack{0.784f, 0.800f, 0.820f, 1.0f}; // #c8ccd1

/** @brief CSS の cubic-bezier(x1,y1,x2,y2) で時間の進み t を変換します。 */
float CubicBezier(float x1, float y1, float x2, float y2, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  // x(s) = t となる s を二分法で求め、y(s) を返す
  float lo = 0.0f, hi = 1.0f, s = t;
  for (int i = 0; i < 24; ++i) {
    s = 0.5f * (lo + hi);
    const float inv = 1.0f - s;
    const float x = 3.0f * inv * inv * s * x1 + 3.0f * inv * s * s * x2 + s * s * s;
    (x < t ? lo : hi) = s;
  }
  const float inv = 1.0f - s;
  return 3.0f * inv * inv * s * y1 + 3.0f * inv * s * s * y2 + s * s * s;
}

float EaseOut(float t) { return CubicBezier(0.0f, 0.0f, 0.58f, 1.0f, t); }
float CssEase(float t) { return CubicBezier(0.25f, 0.1f, 0.25f, 1.0f, t); }  // CSS の ease
float Smooth(float a, float b, float v) {
  const float t = std::clamp((v - a) / std::max(b - a, 1.0e-4f), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
float EaseIn(float t) { return CubicBezier(0.42f, 0.0f, 1.0f, 1.0f, t); }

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
    w += (ch < 0x80 ? 0.55f : 1.0f) * style.fontSize;
  }
  return w;
}

/** @brief 見出し用の明朝体（Noto Serif JP があればそれ、無ければ游明朝の太字） */
const char *SerifHeadingFont(bool black) { return menu_art::SerifHeadingFont(black); }

} // namespace

void TitleMenuSheet::Build(core::GameContext &ctx, const CreateEntityFn &create,
                           title_cinematic::TitleCinematicRefs &refs,
                           bool tutorialIsNew) {
  (void)refs; // 入場は TitleMenuSheet が自分の時計で動かす（ディレクターの入場表には載せない）
  m_ctx = &ctx;
  m_all.clear();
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
  m_pvShown = -1;
  m_pvLeave = -1.0f;
  m_pvPinned = false;
  m_pvPinTarget = -1;
  m_pvLastMouseTarget = -1;
  m_pvOnCard = false;
  m_pvLayoutValid = false;

  // 紙は HTML と同じく perspective(80cqw) rotateY(14deg) で奥へ傾ける（中心は紙の中央）
  if (ctx.textRenderer) {
    graphics::UiPerspective tilt;
    constexpr float kMargin = 48.0f; // 影・入場のずれ・輪のはみ出し
    tilt.bounds = {kSheetX - kMargin, kSheetY - kMargin, kSheetX + kSheetW + kMargin,
                   kSheetY + kSheetH + kMargin};
    tilt.originX = kSheetX + kSheetW * 0.5f;
    tilt.originY = kSheetY + kSheetH * 0.5f;
    tilt.rotateYDeg = kSheetTiltDeg;
    tilt.perspective = 80.0f * kCq;
    ctx.textRenderer->SetPerspectiveGroup(kSheetPerspectiveGroup, tilt);
  }

  // 出現の振り付け。時刻は kIntroAnchor（ロゴが右上へ縮む頃）を 0 としたときの、元の入場の秒数
  // （紙の入場は検索欄が見出しへ移る kOpenAt から。start は後で kOpenAt 基準に直す）
  constexpr float kSheetIn = kIntroAnchor;

  // 文字の縦揃え（valign）は描画側に無いので、ここで高さを測って箱の中央へ置く。
  // 背景や枠のある箱は、背景だけの UIText と文字だけの UIText に分ける（背景側は lastBg）
  ecs::Entity lastBg = 0;
  auto addRaw = [&](const std::wstring &text, float x, float y, float w, float h,
                    const graphics::TextStyle &style, int layer, float start,
                    float dur, float offX, float offY, bool cssEase = false) {
    const ecs::Entity e = create();
    auto &t = ctx.world.Add<components::UIText>(e);
    t.text = text;
    t.x = x; t.y = y; t.width = w; t.height = h;
    t.style = style;
    t.layer = layer;
    t.perspectiveGroup = kSheetPerspectiveGroup;
    t.visible = false;  // 導入の時計で出す（ディレクターの透明度の管理に入れない）
    t.opacity = 0.0f;
    m_reveals.push_back({e, x, y, start - kSheetIn + kOpenAt, dur, offX, offY, cssEase});
    m_all.push_back(e);
    return e;
  };
  auto addText = [&](const std::wstring &text, float x, float y, float w, float h,
                     graphics::TextStyle style, int layer, float start, float dur,
                     float offX, float offY, bool cssEase = false) {
    lastBg = 0;
    if (style.valign != graphics::TextVAlign::Middle || text.empty() || h <= 0.0f) {
      return addRaw(text, x, y, w, h, style, layer, start, dur, offX, offY, cssEase);
    }
    style.valign = graphics::TextVAlign::Top;
    if (style.bgColor.w > 0.0f || style.borderWidth > 0.0f) {
      graphics::TextStyle bg = style;
      lastBg = addRaw(L"", x, y, w, h, bg, layer, start, dur, offX, offY, cssEase);
      style.bgColor = {0.0f, 0.0f, 0.0f, 0.0f};
      style.borderWidth = 0.0f;
      ++layer; // 同じ層だと描く順が定まらず、文字が背景に隠れることがある
    }
    float th = -1.0f;
    if (ctx.textRenderer && ctx.textRenderer->IsValid()) {
      th = ctx.textRenderer->MeasureTextHeight(text, style, w > 0.0f ? w : 1280.0f);
    }
    if (th <= 0.0f) th = style.fontSize * 1.33f;
    return addRaw(text, x, y + (h - th) * 0.5f, w, 0.0f, style, layer, start, dur,
                  offX, offY, cssEase);
  };
  auto addBox = [&](float x, float y, float w, float h, const XMFLOAT4 &bg,
                    float radius, int layer, float start, float dur, float offX,
                    float offY, bool cssEase = false) {
    graphics::TextStyle s;
    s.bgColor = bg;
    s.cornerRadius = radius;
    return addText(L"", x, y, w, h, s, layer, start, dur, offX, offY, cssEase);
  };
  auto addHit = [&](const std::string &action, float x, float y, float w, float h,
                    float start, float dur, float offX, float offY) {
    const ecs::Entity e = create();
    auto &b = ctx.world.Add<components::UIButton>(e);
    b.action = action;
    b.label.clear();
    b.x = x; b.y = y; b.width = w; b.height = h;
    b.normalColor = b.hoverColor = b.pressedColor = {0.0f, 0.0f, 0.0f, 0.0f};
    b.perspectiveGroup = kSheetPerspectiveGroup;
    b.visible = false;  // 操作できるようになるまで当たりを取らない
    (void)start; (void)dur; (void)offX; (void)offY;
    return e;
  };

  // --- 紙の影（box-shadow: 0 1.2cqw 2.4cqw rgba(30,50,20,.28) をぼかしの段で近づける）---
  {
    const float dy = 1.2f * kCq;
    const float spreads[3] = {14.0f, 8.0f, 2.0f};
    const float alphas[3] = {0.06f, 0.09f, 0.13f};
    for (int i = 0; i < 3; ++i) {
      const float sp = spreads[i];
      addBox(kSheetX - sp, kSheetY + dy - sp, kSheetW + 2.0f * sp,
             kSheetH + 2.0f * sp, {0.118f, 0.196f, 0.078f, alphas[i]},
             0.6f * kCq + sp, 9, kSheetIn, 0.3f, 0.0f, 0.0f, true);
    }
  }

  // --- 紙 ---
  {
    graphics::TextStyle s;
    s.bgColor = {0.965f, 0.945f, 0.890f, 1.0f};   // #f6f1e3
    s.cornerRadius = 0.6f * kCq;
    s.borderWidth = kSheetBorder;
    s.borderColor = {0.890f, 0.812f, 0.561f, 1.0f}; // #e3cf8f
    // 枠は輪郭線の中心に描かれるので、HTML の border-box に合わせて半分内側へ寄せる
    const float half = kSheetBorder * 0.5f;
    addText(L"", kSheetX + half, kSheetY + half, kSheetW - kSheetBorder,
            kSheetH - kSheetBorder, s, 10, kSheetIn, 0.3f, 0.0f, 0.0f, true);
  }

  float y = kSheetY + kSheetBorder + kPadTop;
  const float headIn = kSheetIn + 0.12f;

  // --- 小見出し「WIKIPEDIA」（字間 .12em は細いスペースで近づける）---
  {
    auto s = MakeStyle(SerifHeadingFont(false), 0.95f * kCq, {0.478f, 0.478f, 0.478f, 1.0f});
    addText(L"W I K I P E D I A", kInnerX, y,
            kInnerW, 17.0f, s, 12, headIn, 0.6f, -14.0f, 0.0f);
    y += 17.0f;
  }

  // --- 見出し「ゴルフ」と下の罫線 ---
  {
    y += 0.2f * kCq;
    const float lineH = 3.0f * kCq * 1.15f;
    auto s = MakeStyle(SerifHeadingFont(true), 3.0f * kCq, kInk);
    s.valign = graphics::TextVAlign::Middle;
    m_heading = addText(L"ゴルフ", kInnerX, y, kInnerW, lineH, s, 12, headIn, 0.6f, -14.0f, 0.0f);
    m_reveals.pop_back();  // 見出しは導入の時計で別に出す（ApplyIntro）
    m_headingCenterY = y + lineH * 0.5f - kSheetY;
    m_headingX = kInnerX - kSheetX;

    // 見出しの右端に「ノーヒント」の切り替えスイッチ（押すたびに ON / OFF）
    if constexpr (!core::kTrialBuild) {
      const float trackW = 2.9f * kCq, trackH = 1.6f * kCq;
      const float trackX = kInnerX + kInnerW - trackW;
      const float trackY = y + (lineH - trackH) * 0.5f;
      auto ls = MakeStyle("Yu Gothic UI Semibold", 1.15f * kCq, kMute);
      ls.valign = graphics::TextVAlign::Middle;
      const float lw = MeasureWidth(ctx, L"ノーヒント", ls);
      const float labelX = trackX - 0.6f * kCq - lw;
      addText(L"ノーヒント", labelX, y, lw + 4.0f, lineH, ls, 12, headIn, 0.6f, -14.0f, 0.0f);
      m_noHintTrack = addBox(trackX, trackY, trackW, trackH, kNoHintOffTrack, trackH * 0.5f,
                             12, headIn, 0.6f, -14.0f, 0.0f);
      const float knobD = trackH - 4.0f;
      m_noHintKnobOffX = trackX + 2.0f;
      m_noHintKnobOnX = trackX + trackW - 2.0f - knobD;
      m_noHintKnob = addBox(m_noHintKnobOffX, trackY + 2.0f, knobD, knobD,
                            {1.0f, 1.0f, 1.0f, 1.0f}, knobD * 0.5f, 13, headIn, 0.6f, -14.0f,
                            0.0f);
      m_noHintButton = addHit("oni_mode", labelX - 6.0f, trackY - 6.0f,
                              trackX + trackW - labelX + 12.0f, trackH + 12.0f, headIn, 0.6f,
                              -14.0f, 0.0f);
      // 札を出す位置の基準（見本の .tog。文字からスイッチの右端まで）
      m_noHintRect = {labelX, trackY + trackH * 0.5f - 12.5f, trackX + trackW - labelX, 25.0f};
    }
    y += lineH + 0.6f * kCq;
    addBox(kInnerX, y, kInnerW, 0.1f * kCq, {0.635f, 0.663f, 0.694f, 1.0f}, 0.0f, 12,
           headIn, 0.6f, -14.0f, 0.0f);
    y += 0.1f * kCq;
  }

  // 見出しの下の余白（ミッション行は出さない）
  y += 1.2f * kCq;

  // --- リンクの帯 ---
  {
    struct Item { const wchar_t *label; const char *action; };
    std::vector<Item> items;
    if constexpr (core::kTrialBuild) {
      items = {{L"チュートリアルから遊ぶ", "tutorial"}, {L"オプション", "option"}};
    } else {
      items = {{L"はじめから", "new_game"},
               {L"チュートリアル", "tutorial"},
               {L"デイリーチャレンジ", "daily"},
               {L"コース選択", "course"},
               {L"オプション", "option"}};
    }
    auto labelStyle = MakeStyle("Yu Gothic UI Bold", kLinkFont, kLinkBlue);
    labelStyle.valign = graphics::TextVAlign::Middle;
    auto arrowStyle = MakeStyle("Yu Gothic UI", 1.5f * kCq, kLinkBlue);
    arrowStyle.valign = graphics::TextVAlign::Middle;
    arrowStyle.align = graphics::TextAlign::Right;

    for (size_t i = 0; i < items.size(); ++i) {
      const float start = kSheetIn + 0.26f + 0.07f * static_cast<float>(i);
      constexpr float kDur = 0.55f;
      constexpr float kOff = -18.0f;
      Link link;
      link.action = items[i].action;
      link.x = kInnerX; link.y = y; link.w = kInnerW; link.h = kLinkH;

      // 帯の下の青を角丸ごと少し下へ覗かせ、border-bottom の形にする
      link.edge = addBox(link.x, link.y, link.w, link.h, kLinkBlue, kLinkRadius, 11,
                         start, kDur, kOff, 0.0f);
      link.face = addBox(link.x, link.y, link.w, link.h - kLinkEdge, kLinkFace,
                         kLinkRadius, 12, start, kDur, kOff, 0.0f);
      const float textX = link.x + kLinkPadH;
      link.label = addText(items[i].label, textX, link.y, link.w - 2.0f * kLinkPadH,
                           link.h - kLinkEdge, labelStyle, 13, start, kDur, kOff, 0.0f);
      link.arrow = addText(L"▶", link.x + link.w - kLinkPadH - 40.0f, link.y, 40.0f,
                           link.h - kLinkEdge, arrowStyle, 13, start, kDur, kOff, 0.0f);
      if (link.action == "tutorial" && tutorialIsNew) {
        // 初めての人がチュートリアルに気づけるよう、小さな NEW の印を添える
        const float lw = MeasureWidth(ctx, items[i].label, labelStyle);
        auto badge = MakeStyle("Yu Gothic UI Bold", 11.0f, {1.0f, 1.0f, 1.0f, 1.0f});
        badge.bgColor = {0.80f, 0.20f, 0.20f, 1.0f};
        badge.cornerRadius = 3.0f;
        badge.align = graphics::TextAlign::Center;
        badge.valign = graphics::TextVAlign::Middle;
        const float bh = 18.0f;
        link.badge = addText(L"NEW", textX + lw + 10.0f,
                             link.y + (link.h - kLinkEdge - bh) * 0.5f, 38.0f, bh,
                             badge, 13, start, kDur, kOff, 0.0f);
      }
      link.button = addHit(link.action, link.x, link.y, link.w, link.h, start, kDur,
                           kOff, 0.0f);
      m_links.push_back(link);
      y += kLinkH + kLinkGap;
    }
    y -= kLinkGap;
  }

  // 体験版の案内（リンクとタグの間）
  if constexpr (core::kTrialBuild) {
    y += 1.0f * kCq;
    auto s = MakeStyle("Yu Gothic UI", 1.15f * kCq, kMute);
    addText(L"体験版です。チュートリアルと、その後の 1 プレイを遊べます。", kInnerX, y,
            kInnerW, 40.0f, s, 12, kSheetIn + 0.55f, 0.6f, 0.0f, 8.0f);
    y += 40.0f;
  }

  // --- タグ（実績・ランキング・感想を送る・終了）---
  {
    y += 1.1f * kCq;
    struct Item { const wchar_t *label; const char *action; };
    std::vector<Item> items;
    if constexpr (core::kTrialBuild) {
      items = {{L"感想を送る", "feedback"}, {L"終了", "exit"}};
    } else {
      items = {{L"実績", "achievement"},
               {L"ランキング", "ranking"},
               {L"感想を送る", "feedback"},
               {L"終了", "exit"}};
    }
    auto s = MakeStyle("Yu Gothic UI Semibold", 1.05f * kCq, kLinkBlue);
    s.align = graphics::TextAlign::Center;
    s.valign = graphics::TextVAlign::Middle;
    // 背景の a が 0 だと枠も描かれないので、見えないほどの値を入れる
    s.bgColor = {1.0f, 1.0f, 1.0f, 0.001f};
    s.borderWidth = 0.08f * kCq;
    s.borderColor = {0.624f, 0.690f, 0.839f, 1.0f}; // #9fb0d6
    s.cornerRadius = 0.4f * kCq;
    const float h = s.fontSize * 1.45f + 0.4f * kCq + 2.0f;
    float x = kInnerX;
    for (size_t i = 0; i < items.size(); ++i) {
      const float w = MeasureWidth(ctx, items[i].label, s) + 1.6f * kCq + 2.0f;
      const float start = kSheetIn + 0.62f + 0.05f * static_cast<float>(i);
      Tag tag;
      tag.action = items[i].action;
      addText(items[i].label, x, y, w, h, s, 12, start, 0.5f, 0.0f, 8.0f);
      tag.face = lastBg; // ホバーで白くするのは背景の方
      tag.button = addHit(tag.action, x, y, w, h, start, 0.5f, 0.0f, 8.0f);
      m_tags.push_back(tag);
      x += w + 0.6f * kCq;
    }
  }

  // --- 白い輪（ホバーで選んだリンクに広がる。普段は隠しておく）---
  for (auto &ring : m_rings) {
    for (ecs::Entity *slot : {&ring.glow, &ring.line}) {
      *slot = create();
      auto &t = ctx.world.Add<components::UIText>(*slot);
      t.text.clear();
      t.style.bgColor = {1.0f, 1.0f, 1.0f, 0.001f};
      t.style.borderColor = {1.0f, 1.0f, 1.0f, 0.0f};
      t.layer = slot == &ring.line ? 16 : 15;
      t.perspectiveGroup = kSheetPerspectiveGroup;
      t.visible = false;
    }
  }

  // --- リンクの影・検索欄・プレビュー札（Direct2D で直接描く）---
  {
    auto makeDraw = [&](int layer, int group, void (TitleMenuSheet::*fn)(graphics::TextRenderer &) const) {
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
    // 見出し「ゴルフ」は検索欄の文字が移ってそのままなるので、移る途中も移った後も同じ描き方で描く。
    // 移る途中は消えていく検索欄の上を通るので、検索欄（20）より前に置く
    m_headingDraw = makeDraw(21, kSheetPerspectiveGroup, &TitleMenuSheet::DrawHeading);
    m_previewDraw = makeDraw(30, 0, &TitleMenuSheet::DrawPreview);  // 札は紙の面に載せず、まっすぐ
  }

  // --- 決定時の白い光（普段は隠しておく）---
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
    t.x = 0.0f; t.y = 0.0f;
    t.width = 1280.0f; t.height = 720.0f;
    t.style.bgColor = {1.0f, 1.0f, 1.0f, 1.0f};
    t.fullScreenCover = true;
    t.opacity = 0.0f;
    t.layer = 230; // 円（200 番台）より前
    t.visible = false;
  }
}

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
    // マウスで選んだときは、マウスの位置から輪を広げる。
    // 紙は傾けて描いているので、画面上の位置を傾ける前の紙の上へ戻す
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

std::string TitleMenuSheet::Update(core::GameContext &ctx, float dt, bool interactive) {
  std::string activated;
  const int count = static_cast<int>(m_links.size());
  interactive = interactive && m_ready && m_menuVisible;

  // プレビュー札の対象（マウスが乗っているリンクかノーヒント）
  int mouseTarget = -1;
  if (interactive) {
    for (int i = 0; i < count; ++i) {
      const auto *btn = ctx.world.Get<components::UIButton>(m_links[static_cast<size_t>(i)].button);
      if (btn && btn->visible && (btn->state == components::ButtonState::Hovered ||
                                  btn->state == components::ButtonState::Pressed)) {
        mouseTarget = i;
      }
    }
    if (mouseTarget < 0) {
      const auto *btn = ctx.world.Get<components::UIButton>(m_noHintButton);
      if (btn && btn->visible && (btn->state == components::ButtonState::Hovered ||
                                  btn->state == components::ButtonState::Pressed)) {
        mouseTarget = NoHintTarget();
      }
    }
  }

  if (interactive && count > 0) {
    int hovered = -1;
    bool clicked = false;
    for (int i = 0; i < count; ++i) {
      const auto *btn = ctx.world.Get<components::UIButton>(m_links[static_cast<size_t>(i)].button);
      if (!btn || !btn->visible) continue;
      if (btn->state == components::ButtonState::Hovered ||
          btn->state == components::ButtonState::Pressed) {
        hovered = i;
        clicked = btn->state == components::ButtonState::Pressed &&
                  ctx.input.GetMouseButtonDown(0);
      }
    }
    // マウスは指す先が変わったときとクリックのときだけ選ぶ（キーで動かした選択を戻さない）
    if (hovered >= 0 && (hovered != m_lastHovered || clicked)) {
      Select(ctx, hovered, true);
    }
    m_lastHovered = hovered;
    if (ctx.input.GetKeyDown(VK_DOWN)) {
      Select(ctx, m_selected < 0 ? 0 : (m_selected + 1) % count);
      ShowPreview(m_selected);  // 上下キーで選んだ瞬間に札を出す
    } else if (ctx.input.GetKeyDown(VK_UP)) {
      Select(ctx, m_selected < 0 ? count - 1 : (m_selected + count - 1) % count);
      ShowPreview(m_selected);
    } else if (m_selected >= 0 &&
               (ctx.input.GetKeyDown(VK_RETURN) || ctx.input.GetKeyDown(VK_SPACE))) {
      activated = m_links[static_cast<size_t>(m_selected)].action;
      Select(ctx, m_selected); // 決定でも輪を出す
    }
  }

  // 選んだリンクだけ白い帯にする（HTML の .on）
  for (int i = 0; i < count; ++i) {
    if (auto *face = ctx.world.Get<components::UIText>(m_links[static_cast<size_t>(i)].face)) {
      face->style.bgColor = i == m_selected ? kLinkFaceOn : kLinkFace;
    }
  }

  // タグはホバーで白く浮かせる
  for (const auto &tag : m_tags) {
    const auto *btn = ctx.world.Get<components::UIButton>(tag.button);
    auto *face = ctx.world.Get<components::UIText>(tag.face);
    if (!btn || !face) continue;
    const bool hot = interactive && (btn->state == components::ButtonState::Hovered ||
                                     btn->state == components::ButtonState::Pressed);
    face->style.bgColor = hot ? XMFLOAT4{1.0f, 1.0f, 1.0f, 0.92f}
                              : XMFLOAT4{1.0f, 1.0f, 1.0f, 0.001f};
  }

  // ノーヒントのスイッチ: つまみを滑らせ、ホバーで地を少し濃くする
  if (const auto *btn = ctx.world.Get<components::UIButton>(m_noHintButton)) {
    m_noHintHovered = interactive && (btn->state == components::ButtonState::Hovered ||
                                      btn->state == components::ButtonState::Pressed);
    const float target = m_noHintOn ? 1.0f : 0.0f;
    m_noHintKnobT += (target - m_noHintKnobT) * std::min(1.0f, dt * 18.0f);
    const float t = m_noHintKnobT;
    PlaceNoHintKnob(ctx);
    auto *track = ctx.world.Get<components::UIText>(m_noHintTrack);
    if (track) {
      const float k = m_noHintHovered ? 0.85f : 1.0f;
      const XMFLOAT4 &a = kNoHintOffTrack;
      const XMFLOAT4 &b = kNoHintOnColor;
      track->style.bgColor = {(a.x + (b.x - a.x) * t) * k, (a.y + (b.y - a.y) * t) * k,
                              (a.z + (b.z - a.z) * t) * k, 1.0f};
    }
  }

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
    if (!line || !glow) continue;
    const float local = m_ringAge - kRingStagger * static_cast<float>(i);
    if (m_ringAge < 0.0f || local < 0.0f || local > kRingDuration) {
      line->visible = glow->visible = false;
      continue;
    }
    // HTML: scale(.15)→scale(1.15)、opacity .95→0、ease-out 0.7 秒
    const float e = EaseOut(local / kRingDuration);
    const float scale = 0.15f + 1.0f * e;
    const float alpha = 0.95f * (1.0f - e);

    const float lineW = kRingLine * scale;
    // 枠は輪郭線の中心に描かれるので、border-box の内側に収まる径にする
    const float d = (kRingSize - kRingLine) * scale;
    line->x = m_ringCx - d * 0.5f;
    line->y = m_ringCy - d * 0.5f;
    line->width = line->height = d;
    line->style.cornerRadius = d * 0.5f;
    line->style.borderWidth = lineW;
    line->style.borderColor = {1.0f, 1.0f, 1.0f, 0.95f * alpha};
    line->visible = true;

    // box-shadow 0 0 1cqw の白いにじみ（太い薄い輪で近づける）
    const float glowW = (kRingLine + 1.0f * kCq) * scale;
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
  m_pvLastMouseTarget = -1;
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
  if (m_all.empty()) return false;
  const auto mouse = ctx.input.GetMousePosition();
  float mx = static_cast<float>(mouse.x), my = static_cast<float>(mouse.y);
  if (ctx.textRenderer) {
    if (const auto *g = ctx.textRenderer->FindPerspectiveGroup(kSheetPerspectiveGroup)) {
      g->Unproject(mx, my, mx, my);
    }
  }
  constexpr float kPad = 8.0f;
  if (mx >= kSheetX - kPad && mx <= kSheetX + kSheetW + kPad && my >= kSheetY - kPad &&
      my <= kSheetY + kSheetH + kPad) {
    return true;
  }
  // プレビュー札の上も、芝や木には触れさせない
  if (m_pvShown >= 0 && ctx.textRenderer) {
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
  ApplyIntro(ctx);  // 紙・当たり・検索欄・札の出し入れは導入の状態に合わせて決める
}

void TitleMenuSheet::SetNoHint(core::GameContext &ctx, bool on) {
  (void)ctx;
  m_noHintOn = on; // 見た目は Update でつまみを滑らせて追いつかせる
}

void TitleMenuSheet::BeginLaunch(core::GameContext &ctx) {
  HidePreview();
  m_pvPinTarget = -1;  // 撮影用の固定が、起動後に札を出し直さないように
  UpdateLaunch(ctx, 0.0f);
}

void TitleMenuSheet::UpdateLaunch(core::GameContext &ctx, float elapsed) {
  // HTML の .flash: 0.16 秒後から 0.9 秒、ease-in。
  //   0%: opacity 0, scale .4 / 30%: opacity 1, scale 2 / 100%: scale 26
  // 円の中は radial-gradient(#fff 35%, rgba(255,255,255,.85) 55%, 透明 72%)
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
  // 文字の無い UIText は毎フレーム直接描かれる（キャッシュを通らない）ので、
  // 円は HTML どおり画面の外まで大きくしてよい
  const float drawRadius = radius;

  // radial-gradient(#fff 35%, rgba(255,255,255,.85) 55%, 透明 72%) は、正方形の箱では
  // 半径比で 0.49 / 0.78 / 1.02 に当たる。外から内へ半透明の円を重ね、
  // 重なった濃さがこの勾配になるよう 1 枚ずつの濃さを決める
  const auto gradient = [](float rho) {
    if (rho >= 1.02f) return 0.0f;
    if (rho >= 0.78f) return 0.85f * (1.02f - rho) / 0.24f;
    if (rho >= 0.49f) return 0.85f + 0.15f * (0.78f - rho) / 0.29f;
    return 1.0f;
  };
  const size_t n = m_flashDiscs.size();
  float prevCoverage = 0.0f;
  for (size_t i = 0; i < n; ++i) {
    auto *t = ctx.world.Get<components::UIText>(m_flashDiscs[i]);
    if (!t) continue;
    const float ratio = 1.02f - (1.02f - 0.49f) * static_cast<float>(i + 1) /
                                    static_cast<float>(n);
    const float coverage = gradient(ratio + 1.0e-4f);
    const float layerAlpha =
        prevCoverage >= 1.0f ? 0.0f
                             : std::clamp((coverage - prevCoverage) / (1.0f - prevCoverage),
                                          0.0f, 1.0f);
    prevCoverage = coverage;
    // 箱の比 ratio の円は、その外側の 1 枚と次の 1 枚の間に縁がくる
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

  // 芯（比 0.49）が画面の四隅（中心から最も遠い角まで約 740px）に届くまでに、
  // 止めた円の外も全画面の白で覆っていく
  if (auto *cover = ctx.world.Get<components::UIText>(m_flashCover)) {
    // 最後に芯が四隅を越えるあたりで、レターボックスの余白も含めて白く埋める
    const float core = radius * 0.49f;
    const float k = std::clamp((core - 640.0f) / (kFlashBase * 0.5f * 26.0f * 0.49f - 640.0f),
                               0.0f, 1.0f);
    cover->opacity = k * k * (3.0f - 2.0f * k);
    cover->visible = cover->opacity > 0.0f;
  }
}

// ============================================================================
// 導入（検索から紙が開く）
// ============================================================================

namespace {

D2D1::Matrix3x2F AsMatrix(const D2D1_MATRIX_3X2_F &m) {
  return *reinterpret_cast<const D2D1::Matrix3x2F *>(&m);
}

D2D1_COLOR_F WithAlpha(const D2D1_COLOR_F &c, float a) { return D2D1::ColorF(c.r, c.g, c.b, c.a * a); }

graphics::TextStyle TextOf(const char *family, float size, const D2D1_COLOR_F &color,
                           graphics::TextAlign align = graphics::TextAlign::Left) {
  graphics::TextStyle s;
  s.fontFamily = family;
  s.fontSize = size;
  s.color = {color.r, color.g, color.b, color.a};
  s.align = align;
  return s;
}

/** @brief 閉じた/開いた図形を作る（fn で BeginFigure 〜 EndFigure を書く） */
template <class F>
Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildPath(graphics::TextRenderer &tr, F &&fn) {
  Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
  auto *factory = tr.GetD2DFactory();
  if (!factory || FAILED(factory->CreatePathGeometry(&geo))) return nullptr;
  Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
  if (FAILED(geo->Open(&sink))) return nullptr;
  fn(sink.Get());
  sink->Close();
  return geo;
}

/** @brief 2 色が変わっていくブラシ */
Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush>
MakeGradient(graphics::TextRenderer &tr, D2D1_POINT_2F from, D2D1_POINT_2F to,
             const D2D1_COLOR_F &a, const D2D1_COLOR_F &b) {
  Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
  auto *d2d = tr.GetD2DContext();
  if (!d2d) return nullptr;
  const D2D1_GRADIENT_STOP stops[2] = {{0.0f, a}, {1.0f, b}};
  Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
  if (FAILED(d2d->CreateGradientStopCollection(stops, 2, &coll))) return nullptr;
  d2d->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to), coll.Get(),
                                 &brush);
  return brush;
}

/** @brief 透明度つきの描画の範囲を始める（opacity が 1 なら何もしない）。終わりは PopLayerIf */
bool PushFade(graphics::TextRenderer &tr, float opacity) {
  auto *d2d = tr.GetD2DContext();
  if (!d2d || opacity >= 0.999f) return false;
  d2d->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr,
                                        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                        D2D1::IdentityMatrix(), std::clamp(opacity, 0.0f, 1.0f)),
                 nullptr);
  return true;
}
void PopLayer(graphics::TextRenderer &tr) { tr.GetD2DContext()->PopLayer(); }

/** @brief 作り置いた形で切り抜く範囲を始める（形は現在の変換に従う）。終わりは PopLayer */
void PushMaskClip(graphics::TextRenderer &tr, ID2D1Geometry *mask) {
  if (!mask) return;
  tr.GetD2DContext()->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), mask), nullptr);
}

/** @brief 候補 1 行（見本の S）。art が負なら挿絵なし（灰色の枠に画像アイコン） */
struct Candidate {
  const wchar_t *title;
  const wchar_t *desc;
  int art;
};
constexpr int kNoArt = -1;
using menu_art::Art;
const Candidate kCandGo[5] = {
    {L"ゴール", L"たどり着けばカップインとなる目的の記事", static_cast<int>(Art::Flag)},
    {L"ゴルフ", L"クラブで球を打ち、少ない打数で穴に入れる球技", static_cast<int>(Art::Ball)},
    {L"碁盤", L"囲碁や五目並べに使う、縦横 19 本の線を引いた盤", kNoArt},
    {L"午後", L"正午から夜の 12 時までの間", kNoArt},
    {L"ゴム", L"引き伸ばしても元に戻る性質をもつ物質", kNoArt}};
const Candidate kCandGoru[5] = {
    {L"ゴルフ", L"クラブで球を打ち、少ない打数で穴に入れる球技", static_cast<int>(Art::Ball)},
    {L"ゴルフ場", L"ゴルフをするために造られた広い芝の土地", static_cast<int>(Art::Course)},
    {L"ゴルフクラブ", L"球を打つための長い柄の道具", static_cast<int>(Art::Club)},
    {L"ゴルファー", L"ゴルフをする人", static_cast<int>(Art::Golfer)},
    {L"ゴルフボール", L"表面に小さなくぼみがある白い球", static_cast<int>(Art::Ball)}};
const Candidate kCandGolf[5] = {
    {L"ゴルフ", L"クラブで球を打ち、少ない打数で穴に入れる球技", static_cast<int>(Art::Ball)},
    {L"ゴルフ場", L"ゴルフをするために造られた広い芝の土地", static_cast<int>(Art::Course)},
    {L"ゴルフクラブ", L"球を打つための長い柄の道具", static_cast<int>(Art::Club)},
    {L"ゴルフボール", L"表面に小さなくぼみがある白い球", static_cast<int>(Art::Ball)},
    {L"ゴルフの歴史", L"羊飼いの遊びから世界の競技になるまで", static_cast<int>(Art::Hist)}};

} // namespace

void TitleMenuSheet::SyncIntro(core::GameContext &ctx, float clock, bool skipped) {
  if (skipped) {
    SkipIntro(ctx);
    return;
  }
  SetIntroClock(ctx, clock);
}

bool TitleMenuSheet::AdvanceIntro(core::GameContext &ctx, float dt) {
  if (m_introDone) return false;
  // 演出中のクリックかキーで、紙が開ききった状態へ飛ぶ（撮影中は抑える）
  if (!title_cinematic::TitleFrameCapture::Instance().ShouldSuppressUserSkip() &&
      m_introClock >= 0.0f) {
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
  m_introClock = std::max(m_introClock, kDoneAt);
  ApplyIntro(ctx);
}

void TitleMenuSheet::SetIntroClock(core::GameContext &ctx, float clock) {
  m_introClock = clock;
  if (clock >= kDoneAt) m_introDone = true;
  if (clock >= kReadyAt) m_ready = true;
  ApplyIntro(ctx);
}

void TitleMenuSheet::PlaceNoHintKnob(core::GameContext &ctx) {
  auto *track = ctx.world.Get<components::UIText>(m_noHintTrack);
  if (auto *knob = ctx.world.Get<components::UIText>(m_noHintKnob); knob && track) {
    // 地と同じ入場のずれに乗せるため、地の位置から置く
    knob->x = track->x + 2.0f + (m_noHintKnobOnX - m_noHintKnobOffX) * m_noHintKnobT;
  }
}

void TitleMenuSheet::ApplyIntro(core::GameContext &ctx) {
  const float c = m_introClock;
  const bool show = m_menuVisible;

  // 紙とその中身（入場は元の振り付けのまま、検索欄が見出しへ移る kOpenAt から）
  for (const Reveal &r : m_reveals) {
    auto *t = ctx.world.Get<components::UIText>(r.entity);
    if (!t) continue;
    float opacity = 1.0f, ease = 1.0f;
    if (!m_introDone) {
      const float p = std::clamp((c - r.start) / std::max(r.duration, 1.0e-4f), 0.0f, 1.0f);
      if (r.cssEase) {
        opacity = CssEase(p);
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

  // 見出し「ゴルフ」は、検索欄の文字が大きくなって移る終わりぎわに入れ替わる
  if (auto *h = ctx.world.Get<components::UIText>(m_heading)) {
    h->visible = false;  // 見出しは DrawHeading で描く
  }

  // 当たりは操作できるようになってから
  auto setButton = [&](ecs::Entity e) {
    if (auto *b = ctx.world.Get<components::UIButton>(e)) {
      b->visible = show && m_ready;
      b->opacity = 1.0f;
    }
  };
  for (const auto &link : m_links) setButton(link.button);
  for (const auto &tag : m_tags) setButton(tag.button);
  setButton(m_noHintButton);

  auto setDraw = [&](ecs::Entity e, bool visible) {
    if (auto *d = ctx.world.Get<components::UICustomDraw>(e)) d->visible = visible;
  };
  setDraw(m_searchDraw, show && !m_introDone && c >= 0.05f && c < kOpenAt + 0.9f);
  setDraw(m_shadowDraw, show && c >= kOpenAt);
  setDraw(m_headingDraw, show && (m_introDone || c >= kOpenAt));
  setDraw(m_previewDraw, show && m_pvShown >= 0);

  // 上の入場の位置合わせは、つまみを OFF の位置（作ったときの位置）へ戻してしまう。
  // 札の出し入れなどで途中から呼ばれても ON のままに見えるよう、いまの状態の位置へ置き直す
  PlaceNoHintKnob(ctx);
}

// ============================================================================
// リンクの下の影（見本 .lk::before）
// ============================================================================

void TitleMenuSheet::EnsureCache(graphics::TextRenderer &tr) const {
  if (m_cache.generation == tr.ResourceGeneration() && m_cache.shadowGeo) return;
  m_cache = DrawCache{};
  m_cache.generation = tr.ResourceGeneration();
  auto *factory = tr.GetD2DFactory();
  if (!factory) return;
  constexpr float kShadowH = 8.0f;
  // 影: 幅 1 の形で、左は 8px・右は 28%（約 2.2px）の高さ
  m_cache.shadowGeo = BuildPath(tr, [&](ID2D1GeometrySink *s) {
    s->BeginFigure(D2D1::Point2F(0.0f, 0.0f), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(D2D1::Point2F(1.0f, 0.0f));
    s->AddLine(D2D1::Point2F(1.0f, kShadowH * 0.28f));
    s->AddLine(D2D1::Point2F(0.0f, kShadowH));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  m_cache.shadowBrush =
      MakeGradient(tr, D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(0.0f, kShadowH),
                   D2D1::ColorF(30.0f / 255.0f, 45.0f / 255.0f, 25.0f / 255.0f, 0.26f),
                   D2D1::ColorF(30.0f / 255.0f, 45.0f / 255.0f, 25.0f / 255.0f, 0.0f));
  // 札の矢印（頂点の高さを 0 に置いた形。使うときに py だけ動かす）
  auto triangle = [&](D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c) {
    return BuildPath(tr, [&](ID2D1GeometrySink *s) {
      s->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
      s->AddLine(b);
      s->AddLine(c);
      s->EndFigure(D2D1_FIGURE_END_CLOSED);
    });
  };
  m_cache.arrowGold = triangle(D2D1::Point2F(-10.0f, 10.0f), D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(0.0f, 20.0f));
  m_cache.arrowPaper = triangle(D2D1::Point2F(-8.0f, 10.0f), D2D1::Point2F(1.0f, 1.0f), D2D1::Point2F(1.0f, 19.0f));
  factory->CreateRoundedRectangleGeometry(
      D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, kPvWidth, kPvPicH + 6.0f), 3.0f, 3.0f),
      &m_cache.picMask);
  factory->CreateRoundedRectangleGeometry(
      D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, 52.0f, 52.0f), 3.0f, 3.0f), &m_cache.thumbMask);
  const float fx0 = 18.0f + (kPvWidth - 36.0f) * 0.7f, fx1 = kPvWidth - 18.0f;
  m_cache.bodyFade = MakeGradient(tr, D2D1::Point2F(fx0, 0.0f), D2D1::Point2F(fx1, 0.0f),
                                  D2D1::ColorF(1.0f, 253.0f / 255.0f, 248.0f / 255.0f, 0.0f),
                                  D2D1::ColorF(1.0f, 253.0f / 255.0f, 248.0f / 255.0f, 1.0f));
  factory->CreateStrokeStyle(
      D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                  D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
                                  D2D1_DASH_STYLE_DOT, 0.0f),
      nullptr, 0, &m_cache.dots);
}

void TitleMenuSheet::DrawLinkShadows(graphics::TextRenderer &tr) const {
  auto *d2d = tr.GetD2DContext();
  if (!d2d || !m_ctx) return;
  EnsureCache(tr);
  if (!m_cache.shadowGeo || !m_cache.shadowBrush) return;
  D2D1_MATRIX_3X2_F prevRaw;
  d2d->GetTransform(&prevRaw);
  for (const Link &link : m_links) {
    const auto *face = m_ctx->world.Get<components::UIText>(link.face);
    if (!face || !face->visible || face->opacity <= 0.001f) continue;
    // 影は帯の下の線の上（padding box の下端）から 8px。左端は 8px、右端は約 2.2px（28%）
    const float x0 = face->x + 5.0f;
    const float x1 = face->x + link.w - 5.0f;
    const float y0 = face->y + (link.h - kLinkEdge);
    // 幅 1 の形を横へ伸ばして置く（形と色は作り置き、位置は変換で動かす）
    d2d->SetTransform(D2D1::Matrix3x2F::Scale(x1 - x0, 1.0f) *
                      D2D1::Matrix3x2F::Translation(x0, y0) * AsMatrix(prevRaw));
    m_cache.shadowBrush->SetOpacity(std::clamp(face->opacity, 0.0f, 1.0f));
    d2d->FillGeometry(m_cache.shadowGeo.Get(), m_cache.shadowBrush.Get());
  }
  d2d->SetTransform(prevRaw);
}

// ============================================================================
// 検索欄（見本 .sbox。紙と同じ傾いた面の上、紙の左上が原点）
// ============================================================================

void TitleMenuSheet::DrawSearch(graphics::TextRenderer &tr) const {
  using menu_art::Rgb;
  auto *d2d = tr.GetD2DContext();
  auto *factory = tr.GetD2DFactory();
  if (!d2d || !factory) return;
  EnsureCache(tr);
  const float c = m_introClock;
  if (c < 0.05f) return;

  const float W = kSheetW;
  constexpr float kBtnW = 77.0f;
  constexpr float kFieldH = 48.0f;
  const float inpW = W - kBtnW;
  const D2D1_COLOR_F ink = Rgb(0x202122);
  const D2D1_COLOR_F paper = Rgb(0xfffdf8);

  // 現れ方: 下から 20px 浮き上がる 0.2 秒。紙へ移るときは 0.3 秒で消える
  const float inEase = CssEase(std::clamp((c - 0.05f) / 0.2f, 0.0f, 1.0f));
  float opacity = inEase;
  if (c >= kOpenAt) opacity *= 1.0f - CssEase(std::clamp((c - kOpenAt) / 0.3f, 0.0f, 1.0f));
  const float dy = 20.0f * (1.0f - inEase);

  D2D1_MATRIX_3X2_F prevRaw;
  d2d->GetTransform(&prevRaw);
  const D2D1::Matrix3x2F plane =
      D2D1::Matrix3x2F::Translation(kSheetX, kSheetY) * AsMatrix(prevRaw);

  auto fill = [&](const D2D1_COLOR_F &color, const D2D1_RECT_F &r) {
    if (auto *b = tr.GetSolidBrush(color)) d2d->FillRectangle(r, b);
  };
  auto fillRound = [&](const D2D1_COLOR_F &color, const D2D1_RECT_F &r, float rad) {
    if (auto *b = tr.GetSolidBrush(color))
      d2d->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b);
  };

  if (opacity > 0.001f) {
    const D2D1::Matrix3x2F boxSpace = D2D1::Matrix3x2F::Translation(0.0f, dy) * plane;
    d2d->SetTransform(boxSpace);
    const bool faded = PushFade(tr, opacity);

    // --- 読み込みの青い線（検索欄の上端を 0.45 秒で走る）---
    if (c >= 2.45f) {
      const float w = W * CubicBezier(0.3f, 0.6f, 0.4f, 1.0f,
                                      std::clamp((c - 2.45f) / 0.45f, 0.0f, 1.0f));
      fillRound(Rgb(0x2a4fa8), D2D1::RectF(0.0f, -4.0f, w, -1.0f), 1.5f);
    }

    // --- 入力欄（左だけ角が丸く、右の線は無い）---
    const bool focus = c >= 0.4f;
    auto leftPath = [&](float inset, float rightX, bool closed) {
      const float r = std::max(3.0f - inset, 0.5f);
      return BuildPath(tr, [&](ID2D1GeometrySink *s) {
        s->BeginFigure(D2D1::Point2F(rightX, inset),
                       closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        s->AddLine(D2D1::Point2F(inset + r, inset));
        s->AddArc(D2D1::ArcSegment(D2D1::Point2F(inset, inset + r), D2D1::SizeF(r, r), 0.0f,
                                   D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
        s->AddLine(D2D1::Point2F(inset, kFieldH - inset - r));
        s->AddArc(D2D1::ArcSegment(D2D1::Point2F(inset + r, kFieldH - inset), D2D1::SizeF(r, r),
                                   0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                                   D2D1_ARC_SIZE_SMALL));
        s->AddLine(D2D1::Point2F(rightX, kFieldH - inset));
        s->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
      });
    };
    if (auto geo = leftPath(0.0f, inpW, true)) {
      if (auto *b = tr.GetSolidBrush(paper)) d2d->FillGeometry(geo.Get(), b);
    }
    if (auto geo = leftPath(0.5f, inpW, false)) {
      if (auto *b = tr.GetSolidBrush(Rgb(focus ? 0x2a4fa8 : 0x72777d)))
        d2d->DrawGeometry(geo.Get(), b, 1.0f);
    }
    if (focus) {  // box-shadow: inset 0 0 0 1px（入力中は内側にも 1px）
      if (auto geo = leftPath(1.5f, inpW - 0.5f, true)) {
        if (auto *b = tr.GetSolidBrush(Rgb(0x2a4fa8))) d2d->DrawGeometry(geo.Get(), b, 1.0f);
      }
    }
    menu_art::DrawSearchIcon(tr, D2D1::RectF(15.0f, 13.0f, 37.0f, 35.0f), Rgb(0x54595d));

    // --- 検索ボタン（右だけ角が丸い）---
    if (auto geo = BuildPath(tr, [&](ID2D1GeometrySink *s) {
          const float x0 = inpW + 0.5f, x1 = W - 0.5f, y0 = 0.5f, y1 = kFieldH - 0.5f, r = 2.5f;
          s->BeginFigure(D2D1::Point2F(x0, y0), D2D1_FIGURE_BEGIN_FILLED);
          s->AddLine(D2D1::Point2F(x1 - r, y0));
          s->AddArc(D2D1::ArcSegment(D2D1::Point2F(x1, y0 + r), D2D1::SizeF(r, r), 0.0f,
                                     D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
          s->AddLine(D2D1::Point2F(x1, y1 - r));
          s->AddArc(D2D1::ArcSegment(D2D1::Point2F(x1 - r, y1), D2D1::SizeF(r, r), 0.0f,
                                     D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
          s->AddLine(D2D1::Point2F(x0, y1));
          s->EndFigure(D2D1_FIGURE_END_CLOSED);
        })) {
      if (auto *b = tr.GetSolidBrush(Rgb(0xf8f6ef))) d2d->FillGeometry(geo.Get(), b);
      if (auto *b = tr.GetSolidBrush(Rgb(0x72777d))) d2d->DrawGeometry(geo.Get(), b, 1.0f);
    }
    {
      graphics::TextRenderer::TextBlockOptions o;
      o.lineHeight = 46.0f;
      tr.DrawTextBlock(L"検索", D2D1::RectF(inpW, 1.0f, W, 47.0f),
                       TextOf("Yu Gothic UI Bold", 20.0f, Rgb(0x404244), graphics::TextAlign::Center), o);
    }

    // --- 入力中の文字（ローマ字入力の途中表示と、変換中・確定）---
    {
      static const struct { float t; const wchar_t *s; } kSeq[] = {
          {0.55f, L"ｇ"}, {0.66f, L"ご"}, {0.82f, L"ごｒ"},
          {0.94f, L"ごる"}, {1.12f, L"ごるｆ"}, {1.24f, L"ごるふ"}};
      std::wstring fixed, comp;
      int mode = 0;  // 1 = 未確定（点線の下線）、2 = 変換中（水色の地と太い下線）
      if (c >= 1.8f) {
        fixed = L"ゴルフ";
      } else if (c >= 1.5f) {
        comp = L"ゴルフ";
        mode = 2;
      } else {
        for (const auto &q : kSeq) {
          if (c >= q.t) {
            comp = q.s;
            mode = 1;
          }
        }
      }
      const auto style = TextOf("Yu Gothic UI Semibold", 21.0f, ink);
      graphics::TextRenderer::TextBlockOptions o;
      o.lineHeight = 21.0f;
      constexpr float kTextX = 49.0f, kTextY = 13.5f;
      float endX = kTextX;
      if (c < 0.4f) {
        tr.DrawTextBlock(L"Wikipedia内を検索", D2D1::RectF(kTextX, kTextY, kTextX + 300.0f, kTextY + 21.0f),
                         TextOf("Yu Gothic UI Semibold", 21.0f, Rgb(0x72777d)), o);
      } else {
        const std::wstring all = fixed + comp;
        auto measure = [&](const std::wstring &str) {
          if (str.empty()) return 0.0f;
          auto mo = o;
          mo.measureOnly = true;
          return tr.DrawTextBlock(str, D2D1::RectF(0.0f, 0.0f, 300.0f, 30.0f), style, mo).width;
        };
        const float fixedW = measure(fixed);
        const float allW = measure(all);
        endX = kTextX + allW;
        if (c < kOpenAt) {  // 移り始めたら、文字は「移る文字」の側で描く
          if (mode == 2) {
            fill(Rgb(0xcfe0ff), D2D1::RectF(kTextX + fixedW, 10.35f, endX, 37.65f));
          }
          tr.DrawTextBlock(all, D2D1::RectF(kTextX, kTextY, kTextX + 300.0f, kTextY + 21.0f), style, o);
          if (mode == 2) {
            fill(ink, D2D1::RectF(kTextX + fixedW, 37.65f, endX, 40.65f));
          } else if (mode == 1) {
            if (auto *b = tr.GetSolidBrush(ink))
              d2d->DrawLine(D2D1::Point2F(kTextX + fixedW + 1.0f, 38.65f),
                            D2D1::Point2F(endX - 1.0f, 38.65f), b, 2.0f, m_cache.dots.Get());
          }
        }
      }
      // カーソルは 1.06 秒周期で点滅（入力中になった 0.4 秒から）
      if (focus && c < kOpenAt && std::fmod(c - 0.4f, 1.06f) < 0.53f) {  // 文字が移り始めたら消す
        fill(ink, D2D1::RectF(endX + 1.0f, 11.0f, endX + 3.0f, 37.0f));
      }
    }

    // --- 候補（ローマ字の途中で入れ替わる）---
    if (c >= 0.70f) {
      const Candidate *list = kCandGolf;
      const wchar_t *query = L"ゴルフ";
      if (c < 0.98f) {
        list = kCandGo;
        query = L"ご";
      } else if (c < 1.8f) {
        list = kCandGoru;
        query = L"ごる";
      }
      constexpr float kBoxY = 47.0f, kBoxH = 414.0f, kRowH = 72.0f;
      // 箱の影（Codex と同じ 2 重の薄い影を、ぼかしの段で近づける）
      for (int k = 4; k >= 1; --k) {
        const float f = static_cast<float>(k);
        fillRound(Rgb(0x000000, 0.015f),
                  D2D1::RectF(-f, kBoxY + 4.0f - f, W + f, kBoxY + kBoxH + 4.0f + f), 3.0f + f);
      }
      for (int k = 6; k >= 1; --k) {
        const float f = static_cast<float>(k);
        fillRound(Rgb(0x000000, 0.012f),
                  D2D1::RectF(-f, kBoxY - f, W + f, kBoxY + kBoxH + f), 3.0f + f);
      }
      fillRound(paper, D2D1::RectF(0.0f, kBoxY, W, kBoxY + kBoxH), 3.0f);
      if (auto *b = tr.GetSolidBrush(Rgb(0xa2a9b1)))
        d2d->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0.5f, kBoxY + 0.5f, W - 0.5f,
                                                               kBoxY + kBoxH - 0.5f), 3.0f, 3.0f),
                                  b, 1.0f);

      // 行ごとの消え方: 2.45 秒から 0.18 秒で、下へ 8px 動きながら消える（行ごとに 0.03 秒ずつ遅れる）
      auto leaveProgress = [&](int index) {
        if (c < 2.45f) return 0.0f;
        return CssEase(std::clamp((c - 2.45f - 0.03f * static_cast<float>(index)) / 0.18f, 0.0f, 1.0f));
      };
      for (int i = 0; i < 5; ++i) {
        const float p = leaveProgress(i);
        if (p >= 0.999f) continue;
        const float y0 = kBoxY + 1.0f + kRowH * static_cast<float>(i);
        d2d->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, 8.0f * p) * boxSpace);
        const bool rowFaded = PushFade(tr, 1.0f - p);

        if (i == 0 && c >= 2.05f) {
          fill(Rgb(c >= 2.40f ? 0xdadde3 : 0xeaecf0), D2D1::RectF(1.0f, y0, W - 1.0f, y0 + kRowH));
        }
        // 挿絵は出さず、文字だけにする
        graphics::TextRenderer::TextBlockOptions to;
        to.lineHeight = 27.0f;
        tr.DrawTextBlock(list[i].title, D2D1::RectF(16.0f, y0 + 11.0f, W - 13.0f, y0 + 38.0f),
                         TextOf("Yu Gothic UI Bold", 20.0f, ink), to);
        graphics::TextRenderer::TextBlockOptions so;
        so.lineHeight = 22.95f;
        so.singleLineEllipsis = true;
        tr.DrawTextBlock(list[i].desc, D2D1::RectF(16.0f, y0 + 38.0f, W - 13.0f, y0 + 61.0f),
                         TextOf("Yu Gothic UI", 17.0f, Rgb(0x54595d)), so);
        if (rowFaded) PopLayer(tr);
      }
      {  // 最後の行「<b>語</b> を含むページを検索」
        const float p = leaveProgress(5);
        if (p < 0.999f) {
          const float y0 = kBoxY + 1.0f + kRowH * 5.0f;
          d2d->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, 8.0f * p) * boxSpace);
          const bool footFaded = PushFade(tr, 1.0f - p);
          fill(Rgb(0xeaecf0), D2D1::RectF(1.0f, y0 - 1.0f, W - 1.0f, y0));
          menu_art::DrawPageSearchIcon(tr, D2D1::RectF(26.0f, y0 + 12.5f, 52.0f, y0 + 38.5f), Rgb(0x54595d));
          graphics::TextRenderer::TextBlockOptions fo;
          fo.lineHeight = 26.0f;
          fo.boldStart = 0;
          fo.boldLength = static_cast<UINT32>(std::wstring(query).size());
          tr.DrawTextBlock(std::wstring(query) + L" を含むページを検索",
                           D2D1::RectF(77.0f, y0 + 12.5f, W - 8.0f, y0 + 38.5f),
                           TextOf("Yu Gothic UI", 18.0f, ink), fo);
          if (footFaded) PopLayer(tr);
        }
      }
      d2d->SetTransform(boxSpace);
    }
    if (faded) PopLayer(tr);
  }

  d2d->SetTransform(prevRaw);
}

// 見出し「ゴルフ」。検索欄に打ち込んだ文字（ゴシック 21px）が、大きくなりながら見出しの位置へ移り、
// 移る途中で同じ位置・同じ大きさのまま明朝の極太へ溶けて、そのまま見出しになる。
// 別の文字へ入れ替えないので、着いたときに字体や位置が跳ばない。
void TitleMenuSheet::DrawHeading(graphics::TextRenderer &tr) const {
  using menu_art::Rgb;
  auto *d2d = tr.GetD2DContext();
  if (!d2d) return;
  const float c = m_introClock;
  float p = 1.0f, fade = 1.0f;  // p: 移る進み具合、fade: 明朝の濃さ
  if (!m_introDone) {
    if (c < kOpenAt) return;
    const float t = std::clamp((c - kOpenAt) / 0.62f, 0.0f, 1.0f);
    p = CubicBezier(0.3f, 0.7f, 0.2f, 1.0f, t);
    // いちばん速く動いている間（0.06〜0.30 秒）に字体を溶かす
    fade = CssEase(std::clamp((t - 0.1f) / 0.38f, 0.0f, 1.0f));
  }
  constexpr float kHeadSize = 3.0f * kCq;  // 38.4px
  const float scale = (21.0f + (kHeadSize - 21.0f) * p) / kHeadSize;
  const float cx = 49.0f + (m_headingX - 49.0f) * p;
  const float cy = 24.0f + (m_headingCenterY - 24.0f) * p;

  D2D1_MATRIX_3X2_F prevRaw;
  d2d->GetTransform(&prevRaw);
  // 紙の左上を原点にし、文字の大きさは見出しの大きさで固定して変換で縮める（大きさごとに書体を作らない）
  d2d->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) *
                    D2D1::Matrix3x2F::Translation(kSheetX + cx, kSheetY + cy) * AsMatrix(prevRaw));
  graphics::TextRenderer::TextBlockOptions o;
  o.lineHeight = kHeadSize;
  const D2D1_RECT_F rect = D2D1::RectF(0.0f, -0.5f * kHeadSize, 400.0f, 0.5f * kHeadSize);
  const D2D1_COLOR_F ink = Rgb(0x202122);
  if (fade < 0.999f) {
    tr.DrawTextBlock(L"ゴルフ", rect, TextOf("Yu Gothic UI Semibold", kHeadSize, WithAlpha(ink, 1.0f - fade)), o);
  }
  if (fade > 0.001f) {
    tr.DrawTextBlock(L"ゴルフ", rect, TextOf(SerifHeadingFont(true), kHeadSize, WithAlpha(ink, fade)), o);
  }
  d2d->SetTransform(prevRaw);
}

// ============================================================================
// プレビュー札（見本 .pv。まっすぐに、対象の右へ出る）
// ============================================================================

struct TitleMenuSheet::PreviewInfo {
  menu_art::Art art = menu_art::Art::Flag;
  std::wstring title;  ///< 太字の語
  std::wstring body;   ///< 語に続く本文
  std::wstring meta;   ///< 下の段の小さな灰色の文
};

TitleMenuSheet::PreviewInfo TitleMenuSheet::MakePreviewInfo(int target) const {
  PreviewInfo info;
  std::string action = "oni_mode";
  if (target >= 0 && target < static_cast<int>(m_links.size())) {
    action = m_links[static_cast<size_t>(target)].action;
  }
  if (action == "new_game") {
    info.art = Art::Flag;
    info.title = L"はじめから";
    info.body = L" とは、スタートの記事から球を打ち、本文のリンクに入れて次の記事へ進みながら、ゴールの記事を目指す遊び方である。ショットの回数が打数になる。";
    info.meta.clear();  // リンクの札は本文だけ
  } else if (action == "tutorial") {
    info.art = Art::Ball;
    info.title = L"チュートリアル";
    info.body = L" とは、カメラ・クラブ選び・狙い・強さといったショットの操作と、マップの使い方、リンクのカップへの入れ方を、順に覚える練習のラウンドである。";
    info.meta.clear();  // リンクの札は本文だけ
  } else if (action == "daily") {
    info.art = Art::Cal;
    info.title = L"デイリーチャレンジ";
    info.body = L" とは、その日ごとに決まる同じコースを全員が回り、打数を競う遊び方である。";
    info.meta.clear();  // リンクの札は本文だけ
  } else if (action == "course") {
    info.art = Art::Map;
    info.title = L"コース選択";
    info.body = L" とは、スタートとゴールにしたい記事の名前を自分で入力し、その 2 つの記事の間を回る遊び方である。";
  } else if (action == "option") {
    info.art = Art::Opt;
    info.title = L"オプション";
    info.body = L" とは、画面の表示・画質・セーフモードなどの設定を変える画面である。";
  } else {  // oni_mode
    info.art = Art::NoHint;
    info.title = L"ノーヒント";
    info.body = L" とは、ゴールまでの近さで色分けされるカップの色や、ゴールへ直接つながるカップの案内、ミニマップの絞り込みを隠し、記事の中身だけを頼りに回る遊び方である。";
    info.meta = m_noHintOn ? L"いま ON ・ クリックで OFF" : L"いま OFF ・ クリックで ON";
  }
  return info;
}

int TitleMenuSheet::PreviewCount() const {
  return static_cast<int>(m_links.size()) + (m_noHintButton != ecs::NULL_ENTITY ? 1 : 0);
}

void TitleMenuSheet::ShowPreview(int target) {
  if (target < 0 || target >= PreviewCount()) return;
  m_pvLeave = -1.0f;
  if (target == m_pvShown) return;
  m_pvShown = target;
  m_pvAge = 0.0f;  // 別の対象へ移ったら、浮き上がりからやり直す
  m_pvLayoutValid = false;
  if (m_ctx) ApplyIntro(*m_ctx);
}

void TitleMenuSheet::HidePreview() {
  m_pvShown = -1;
  m_pvLeave = -1.0f;
  m_pvPinned = false;
  m_pvOnCard = false;
  if (m_ctx) {
    if (auto *d = m_ctx->world.Get<components::UICustomDraw>(m_previewDraw)) d->visible = false;
  }
}

bool TitleMenuSheet::TargetScreenBounds(const graphics::TextRenderer &tr, int target, float &left,
                                        float &top, float &right, float &bottom) const {
  float x, y, w, h;
  if (target >= 0 && target < static_cast<int>(m_links.size())) {
    const Link &l = m_links[static_cast<size_t>(target)];
    x = l.x; y = l.y; w = l.w; h = l.h;
  } else if (target == NoHintTarget() && m_noHintButton != ecs::NULL_ENTITY) {
    x = m_noHintRect.x; y = m_noHintRect.y; w = m_noHintRect.w; h = m_noHintRect.h;
  } else {
    return false;
  }
  const graphics::UiPerspective *group = tr.FindPerspectiveGroup(kSheetPerspectiveGroup);
  const float corners[4][2] = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}};
  bool first = true;
  for (const auto &corner : corners) {
    float sx = corner[0], sy = corner[1];
    if (group && !group->Project(corner[0], corner[1], sx, sy)) return false;
    if (first) {
      left = right = sx;
      top = bottom = sy;
      first = false;
    } else {
      left = std::min(left, sx);
      right = std::max(right, sx);
      top = std::min(top, sy);
      bottom = std::max(bottom, sy);
    }
  }
  return true;
}

bool TitleMenuSheet::PreviewRect(graphics::TextRenderer &tr, float &x, float &y, float &w,
                                 float &h, float &arrowY) const {
  if (m_pvShown < 0) return false;
  float l, t, r, b;
  if (!TargetScreenBounds(tr, m_pvShown, l, t, r, b)) return false;
  const PreviewInfo info = MakePreviewInfo(m_pvShown);
  if (!m_pvLayoutValid || m_pvLayoutTarget != m_pvShown) {
    graphics::TextRenderer::TextBlockOptions o;
    o.lineHeight = 23.0f;
    o.measureOnly = true;
    const auto res = tr.DrawTextBlock(info.title + info.body, D2D1::RectF(0.0f, 0.0f, kPvWidth - 36.0f, 10.0f),
                                      TextOf("Yu Gothic UI", 16.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f)), o);
    m_pvTextLines = static_cast<int>(res.lineCount);
    m_pvLayoutTarget = m_pvShown;
    m_pvLayoutValid = true;
  }
  const float exH = std::min(116.0f, 23.0f * static_cast<float>(m_pvTextLines));
  const float footH = info.meta.empty() ? 20.0f : 40.0f;  // 余白 6 + 14（文があれば 1 行 20 を足す）
  w = kPvWidth;
  h = kPvPicH + 18.0f + exH + 4.0f + footH;
  const float cy = (t + b) * 0.5f;
  x = r + kPvGap;
  // 札の実際の高さで画面内に収める。矢印が対象の縦中央に来るよう、札の上端は中央の少し上
  y = std::clamp(cy - std::min(40.0f, h * 0.5f), 20.0f, 720.0f - 20.0f - h);
  arrowY = std::clamp(cy - y, 14.0f, std::max(14.0f, h - 14.0f));
  return true;
}

void TitleMenuSheet::PinPreview(core::GameContext &ctx, int index) {
  const int count = PreviewCount();
  if (count <= 0) return;
  const int target = std::clamp(index, 0, count - 1);
  m_pvPinTarget = target;
  m_pvPinned = true;
  if (target < static_cast<int>(m_links.size())) Select(ctx, target);
}

void TitleMenuSheet::UpdatePreview(core::GameContext &ctx, float dt, bool interactive,
                                   int mouseTarget, std::string &activated) {
  if (m_pvShown >= 0) m_pvAge += dt;

  // 撮影用: 操作できるようになったら、その対象の札を出しっぱなしにする
  if (m_pvPinTarget >= 0 && m_ready && m_menuVisible && m_pvShown != m_pvPinTarget) {
    ShowPreview(m_pvPinTarget);
    m_pvPinned = true;
  }

  const auto mouse = ctx.input.GetMousePosition();
  bool onCard = false;
  float x = 0, y = 0, w = 0, h = 0, arrowY = 0;
  if (m_pvShown >= 0 && m_pvAge > 0.0f && ctx.textRenderer &&
      PreviewRect(*ctx.textRenderer, x, y, w, h, arrowY)) {
    onCard = mouse.x >= x && mouse.x <= x + w && mouse.y >= y && mouse.y <= y + h;
  }

  if (interactive) {
    if (mouseTarget != m_pvLastMouseTarget) {
      if (mouseTarget >= 0) {
        ShowPreview(mouseTarget);  // 乗せた瞬間に出す（待たない）
      } else if (m_pvShown >= 0 && !onCard) {
        m_pvLeave = 0.0f;  // 外したら 0.3 秒後に消す
      }
    }
    if (mouseTarget < 0) {
      if (onCard) {
        m_pvLeave = -1.0f;  // 札の上にマウスがあれば消さない
      } else if (m_pvOnCard && m_pvShown >= 0 && m_pvLeave < 0.0f) {
        m_pvLeave = 0.0f;
      }
    }
  }
  m_pvLastMouseTarget = mouseTarget;
  m_pvOnCard = onCard;
  // 操作できない間（接続確認中など）に札が残らないよう、固定でなければ消す時間を始める
  if (!interactive && !m_pvPinned && m_pvShown >= 0 && m_pvLeave < 0.0f) {
    m_pvLeave = 0.0f;
  }

  if (m_pvLeave >= 0.0f && !m_pvPinned) {
    m_pvLeave += dt;
    if (m_pvLeave >= kPvLeaveSec) HidePreview();
  }

  // 札をクリックすると、対象をクリックしたのと同じ（ノーヒントならスイッチを切り替える）
  if (interactive && onCard && m_pvShown >= 0 && activated.empty() &&
      ctx.input.GetMouseButtonDown(0)) {
    if (m_pvShown == NoHintTarget()) {
      activated = "oni_mode";
    } else if (m_pvShown < static_cast<int>(m_links.size())) {
      activated = m_links[static_cast<size_t>(m_pvShown)].action;
      Select(ctx, m_pvShown);
    }
  }
}

void TitleMenuSheet::DrawPreview(graphics::TextRenderer &tr) const {
  using menu_art::Rgb;
  auto *d2d = tr.GetD2DContext();
  if (!d2d || m_pvShown < 0) return;
  float x, y, w, h, arrowY;
  if (!PreviewRect(tr, x, y, w, h, arrowY)) return;
  const PreviewInfo info = MakePreviewInfo(m_pvShown);

  // 0.2 秒、ease で 20px 浮き上がりながら現れる
  const float e = CssEase(std::clamp(m_pvAge / kPvShowSec, 0.0f, 1.0f));
  const float dy = 20.0f * (1.0f - e);
  D2D1_MATRIX_3X2_F prev;
  d2d->GetTransform(&prev);
  d2d->SetTransform(D2D1::Matrix3x2F::Translation(x, y + dy) * AsMatrix(prev));
  const bool faded = PushFade(tr, e);

  const D2D1_COLOR_F paper = Rgb(0xfffdf8);
  const D2D1_COLOR_F gold = Rgb(0xe3cf8f);

  // 影: 0 30px 90px -20px rgba(0,0,0,.3)（広がり -20 で縮めた箱を 30px 下へずらし、ぼかしを重ねで近づける）
  {
    constexpr int kLayers = 14;
    constexpr float kSigma = 45.0f;
    constexpr float kStep = 3.4f * kSigma / (kLayers - 1);
    float prevCoverage = 0.0f;
    for (int k = 0; k < kLayers; ++k) {
      const float outer = 2.2f * kSigma - static_cast<float>(k) * kStep;
      const float mid = outer - 0.5f * kStep;
      const float coverage = 0.3f * 0.5f * std::erfc(mid / (kSigma * 1.41421356f));
      const float alpha = 1.0f - (1.0f - coverage) / (1.0f - prevCoverage);
      prevCoverage = coverage;
      const float g = outer;  // この層の箱は、縮めた箱を g だけ広げたもの
      const D2D1_RECT_F r = D2D1::RectF(20.0f - g, 50.0f - g, w - 20.0f + g, h + 10.0f + g);
      if (r.right - r.left <= 4.0f || r.bottom - r.top <= 4.0f || alpha <= 0.0f) continue;
      const float rad = std::clamp(3.0f + g, 3.0f, 60.0f);
      if (auto *b = tr.GetSolidBrush(Rgb(0x000000, alpha)))
        d2d->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b);
    }
  }
  // 縁: 0 0 0 1px #e3cf8f（外側に 1px）
  if (auto *b = tr.GetSolidBrush(gold))
    d2d->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(-0.5f, -0.5f, w + 0.5f, h + 0.5f),
                                                3.5f, 3.5f), b, 1.0f);
  if (auto *b = tr.GetSolidBrush(paper))
    d2d->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, w, h), 3.0f, 3.0f), b);

  // 左向きの矢印（金の三角と、その内側の紙色の三角）
  const float py = arrowY - 10.0f;
  EnsureCache(tr);
  {
    D2D1_MATRIX_3X2_F cardRaw;
    d2d->GetTransform(&cardRaw);
    d2d->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, py) * AsMatrix(cardRaw));
    if (m_cache.arrowGold)
      if (auto *br = tr.GetSolidBrush(gold)) d2d->FillGeometry(m_cache.arrowGold.Get(), br);
    if (m_cache.arrowPaper)
      if (auto *br = tr.GetSolidBrush(paper)) d2d->FillGeometry(m_cache.arrowPaper.Get(), br);
    d2d->SetTransform(cardRaw);
  }

  // 挿絵（上の角だけ丸い）。kPvPicH が 0 なら出さない
  if (kPvPicH > 0.0f) {
  PushMaskClip(tr, m_cache.picMask.Get());
  d2d->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, w, kPvPicH), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  menu_art::DrawArt(tr, info.art, D2D1::RectF(0.0f, 0.0f, w, kPvPicH), false);
  d2d->PopAxisAlignedClip();
  PopLayer(tr);
  }

  // 本文（16/23px・余白 18px）。最後の行は右へ薄れる
  const float exTop = kPvPicH + 18.0f;
  const float exH = std::min(116.0f, 23.0f * static_cast<float>(m_pvTextLines));
  {
    d2d->PushAxisAlignedClip(D2D1::RectF(18.0f, exTop, w - 18.0f, exTop + exH),
                             D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    graphics::TextRenderer::TextBlockOptions o;
    o.lineHeight = 23.0f;
    o.boldStart = 0;
    o.boldLength = static_cast<UINT32>(info.title.size());
    tr.DrawTextBlock(info.title + info.body, D2D1::RectF(18.0f, exTop, w - 18.0f, exTop + 400.0f),
                     TextOf("Yu Gothic UI", 16.0f, Rgb(0x202122)), o);
    d2d->PopAxisAlignedClip();
    const float fx0 = 18.0f + (w - 36.0f) * 0.7f, fx1 = w - 18.0f;
    if (m_cache.bodyFade)
      d2d->FillRectangle(D2D1::RectF(fx0, exTop + exH - 23.0f, fx1, exTop + exH), m_cache.bodyFade.Get());
  }

  // 下の段の小さな灰色の文
  if (!info.meta.empty()) {
    graphics::TextRenderer::TextBlockOptions o;
    o.lineHeight = 20.0f;
    tr.DrawTextBlock(info.meta, D2D1::RectF(18.0f, exTop + exH + 4.0f + 6.0f, w - 18.0f, exTop + exH + 40.0f),
                     TextOf("Yu Gothic UI Semibold", 14.0f, Rgb(0x72777d)), o);
  }

  if (faded) PopLayer(tr);
  d2d->SetTransform(prev);
}

} // namespace game::scenes
