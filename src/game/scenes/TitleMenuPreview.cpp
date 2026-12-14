/**
 * @file TitleMenuPreview.cpp
 * @brief 項目ごとの説明文を選び、画面内での表示位置とポインターの重なりを計算する。
 */
#include "TitleMenuSheet.h"
#include "TitleMenuLayout.h"
#include "TitleMenuEasing.h"
#include "TitleMenuArt.h"
#include "TitleMenuDrawing.h"
#include "../../core/GameContext.h"
#include "../../ecs/World.h"
#include "../../graphics/TextRenderer.h"
#include "../../core/Input.h"
#include "../components/UICustomDraw.h"
#include <algorithm>
#include <cmath>

namespace game::scenes {
using namespace title_menu;
using menu_art::Art;

namespace {
/** @brief 作り置いた形で切り抜く範囲を始める（形は現在の変換に従う）。終わりは PopLayer */
void PushMaskClip(graphics::TextRenderer &tr, ID2D1Geometry *mask) {
  if (!mask) {
    return;
  }
  tr.GetD2DContext()->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), mask), nullptr);
}
} // namespace

struct TitleMenuSheet::PreviewInfo {
  menu_art::Art art = menu_art::Art::Flag;
  std::wstring title; ///< 太字の語
  std::wstring body;  ///< 語に続く本文
  std::wstring meta;  ///< 下の段の小さな灰色の文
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
    info.body = L" とは、スタートの記事から球を打ち、本文のリンクに入れて次の記事へ進みながら、"
                L"ゴールの記事を目指す遊び方である。ショットの回数が打数になる。";
  } else if (action == "tutorial") {
    info.art = Art::Ball;
    info.title = L"チュートリアル";
    info.body = L" とは、カメラ・クラブ選び・狙い・強さといったショットの操作と、"
                L"マップの使い方、リンクのカップへの入れ方を、順に覚える練習のラウンドである。";
  } else if (action == "daily") {
    info.art = Art::Cal;
    info.title = L"デイリーチャレンジ";
    info.body = L" とは、その日ごとに決まる同じコースを全員が回り、打数を競う遊び方である。";
  } else if (action == "course") {
    info.art = Art::Map;
    info.title = L"コース選択";
    info.body = L" とは、スタートとゴールにしたい記事の名前を自分で入力し、"
                L"その 2 つの記事の間を回る遊び方である。";
  } else if (action == "option") {
    info.art = Art::Opt;
    info.title = L"オプション";
    info.body = L" とは、画面の表示・画質・セーフモードなどの設定を変える画面である。";
  } else {
    info.art = Art::NoHint;
    info.title = L"ノーヒント";
    info.body = L" とは、ゴールまでの近さで色分けされるカップの色や、ゴールへ直接つながるカップの案内、"
                L"ミニマップの絞り込みを隠し、記事の中身だけを頼りに回る遊び方である。";
    if (m_noHintOn) {
      info.meta = L"いま ON ・ クリックで OFF";
    } else {
      info.meta = L"いま OFF ・ クリックで ON";
    }
  }
  return info;
}

int TitleMenuSheet::PreviewCount() const {
  int count = static_cast<int>(m_links.size());
  if (m_noHintButton != ecs::NULL_ENTITY) {
    ++count;
  }
  return count;
}

void TitleMenuSheet::ShowPreview(int target) {
  if (target < 0 || target >= PreviewCount()) {
    return;
  }
  m_previewLeaveTime = -1.0f;
  if (target == m_previewTarget) {
    return;
  }
  m_previewTarget = target;
  m_previewElapsed = 0.0f;
  m_previewLayoutValid = false;
  if (m_ctx) {
    ApplyIntro(*m_ctx);
  }
}

void TitleMenuSheet::HidePreview() {
  m_previewTarget = -1;
  m_previewLeaveTime = -1.0f;
  m_previewPinned = false;
  m_previewOnCard = false;
  if (m_ctx) {
    if (auto *d = m_ctx->world.Get<components::UICustomDraw>(m_previewDraw)) {
      d->visible = false;
    }
  }
}

bool TitleMenuSheet::TargetScreenBounds(const graphics::TextRenderer &tr, int target, float &left,
                                        float &top, float &right, float &bottom) const {
  float x, y, w, h;
  if (target >= 0 && target < static_cast<int>(m_links.size())) {
    const Link &l = m_links[static_cast<size_t>(target)];
    x = l.x;
    y = l.y;
    w = l.w;
    h = l.h;
  } else if (target == NoHintTarget() && m_noHintButton != ecs::NULL_ENTITY) {
    x = m_noHintRect.x;
    y = m_noHintRect.y;
    w = m_noHintRect.w;
    h = m_noHintRect.h;
  } else {
    return false;
  }
  const graphics::UiPerspective *group = tr.FindPerspectiveGroup(kSheetPerspectiveGroup);
  const float corners[4][2] = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}};
  bool first = true;
  for (const auto &corner : corners) {
    float sx = corner[0], sy = corner[1];
    if (group && !group->Project(corner[0], corner[1], sx, sy)) {
      return false;
    }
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

bool TitleMenuSheet::PreviewRect(graphics::TextRenderer &tr, float &x, float &y, float &w, float &h,
                                 float &arrowY) const {
  if (m_previewTarget < 0) {
    return false;
  }
  float l, t, r, b;
  if (!TargetScreenBounds(tr, m_previewTarget, l, t, r, b)) {
    return false;
  }
  const PreviewInfo info = MakePreviewInfo(m_previewTarget);
  if (!m_previewLayoutValid || m_previewLayoutTarget != m_previewTarget) {
    graphics::TextRenderer::TextBlockOptions o;
    o.lineHeight = 23.0f;
    o.measureOnly = true;
    const auto res = tr.DrawTextBlock(
        info.title + info.body, D2D1::RectF(0.0f, 0.0f, kPreviewWidth - 36.0f, 10.0f),
        TextOf("Yu Gothic UI", 16.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f)), o);
    m_previewTextLines = static_cast<int>(res.lineCount);
    m_previewLayoutTarget = m_previewTarget;
    m_previewLayoutValid = true;
  }
  const float exH = std::min(116.0f, 23.0f * static_cast<float>(m_previewTextLines));
  float footH = 20.0f;
  if (!info.meta.empty()) {
    footH += 20.0f;
  }
  w = kPreviewWidth;
  h = kPreviewImageHeight + 18.0f + exH + 4.0f + footH;
  const float cy = (t + b) * 0.5f;
  x = r + kPreviewGap;

  y = std::clamp(cy - std::min(40.0f, h * 0.5f), 20.0f, 720.0f - 20.0f - h);
  arrowY = std::clamp(cy - y, 14.0f, std::max(14.0f, h - 14.0f));
  return true;
}

void TitleMenuSheet::PinPreview(core::GameContext &ctx, int index) {
  const int count = PreviewCount();
  if (count <= 0) {
    return;
  }
  const int target = std::clamp(index, 0, count - 1);
  m_previewPinTarget = target;
  m_previewPinned = true;
  if (target < static_cast<int>(m_links.size())) {
    Select(ctx, target);
  }
}

void TitleMenuSheet::UpdatePreview(core::GameContext &ctx, float dt, bool interactive,
                                   int mouseTarget, std::string &activated) {
  if (m_previewTarget >= 0) {
    m_previewElapsed += dt;
  }

  if (m_previewPinTarget >= 0 && m_ready && m_menuVisible &&
      m_previewTarget != m_previewPinTarget) {
    ShowPreview(m_previewPinTarget);
    m_previewPinned = true;
  }

  const auto mouse = ctx.input.GetMousePosition();
  bool onCard = false;
  float x = 0, y = 0, w = 0, h = 0, arrowY = 0;
  if (m_previewTarget >= 0 && m_previewElapsed > 0.0f && ctx.textRenderer &&
      PreviewRect(*ctx.textRenderer, x, y, w, h, arrowY)) {
    onCard = mouse.x >= x && mouse.x <= x + w && mouse.y >= y && mouse.y <= y + h;
  }

  if (interactive) {
    if (mouseTarget != m_previewLastMouseTarget) {
      if (mouseTarget >= 0) {
        ShowPreview(mouseTarget);
      } else if (m_previewTarget >= 0 && !onCard) {
        m_previewLeaveTime = 0.0f;
      }
    }
    if (mouseTarget < 0) {
      if (onCard) {
        m_previewLeaveTime = -1.0f;
      } else if (m_previewOnCard && m_previewTarget >= 0 && m_previewLeaveTime < 0.0f) {
        m_previewLeaveTime = 0.0f;
      }
    }
  }
  m_previewLastMouseTarget = mouseTarget;
  m_previewOnCard = onCard;

  if (!interactive && !m_previewPinned && m_previewTarget >= 0 && m_previewLeaveTime < 0.0f) {
    m_previewLeaveTime = 0.0f;
  }

  if (m_previewLeaveTime >= 0.0f && !m_previewPinned) {
    m_previewLeaveTime += dt;
    if (m_previewLeaveTime >= kPreviewLeaveSec) {
      HidePreview();
    }
  }

  if (interactive && onCard && m_previewTarget >= 0 && activated.empty() &&
      ctx.input.GetMouseButtonDown(0)) {
    if (m_previewTarget == NoHintTarget()) {
      activated = "oni_mode";
    } else if (m_previewTarget < static_cast<int>(m_links.size())) {
      activated = m_links[static_cast<size_t>(m_previewTarget)].action;
      Select(ctx, m_previewTarget);
    }
  }
}

void TitleMenuSheet::DrawPreview(graphics::TextRenderer &tr) const {
  using menu_art::Rgb;
  auto *d2d = tr.GetD2DContext();
  if (!d2d || m_previewTarget < 0) {
    return;
  }
  float x, y, w, h, arrowY;
  if (!PreviewRect(tr, x, y, w, h, arrowY)) {
    return;
  }
  const PreviewInfo info = MakePreviewInfo(m_previewTarget);

  const float e = EaseInOut(std::clamp(m_previewElapsed / kPreviewShowSec, 0.0f, 1.0f));
  const float dy = 20.0f * (1.0f - e);
  D2D1_MATRIX_3X2_F prev;
  d2d->GetTransform(&prev);
  d2d->SetTransform(D2D1::Matrix3x2F::Translation(x, y + dy) * AsMatrix(prev));
  const bool faded = PushFade(tr, e);

  const D2D1_COLOR_F paper = Rgb(0xfffdf8);
  const D2D1_COLOR_F gold = Rgb(0xe3cf8f);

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
      const float g = outer;
      const D2D1_RECT_F r = D2D1::RectF(20.0f - g, 50.0f - g, w - 20.0f + g, h + 10.0f + g);
      if (r.right - r.left <= 4.0f || r.bottom - r.top <= 4.0f || alpha <= 0.0f) {
        continue;
      }
      const float rad = std::clamp(3.0f + g, 3.0f, 60.0f);
      if (auto *b = tr.GetSolidBrush(Rgb(0x000000, alpha))) {
        d2d->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b);
      }
    }
  }

  if (auto *b = tr.GetSolidBrush(gold)) {
    d2d->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(-0.5f, -0.5f, w + 0.5f, h + 0.5f), 3.5f, 3.5f), b, 1.0f);
  }
  if (auto *b = tr.GetSolidBrush(paper)) {
    d2d->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, w, h), 3.0f, 3.0f), b);
  }

  const float py = arrowY - 10.0f;
  EnsureCache(tr);
  {
    D2D1_MATRIX_3X2_F cardRaw;
    d2d->GetTransform(&cardRaw);
    d2d->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, py) * AsMatrix(cardRaw));
    if (m_cache.arrowGold) {
      if (auto *br = tr.GetSolidBrush(gold)) {
        d2d->FillGeometry(m_cache.arrowGold.Get(), br);
      }
    }
    if (m_cache.arrowPaper) {
      if (auto *br = tr.GetSolidBrush(paper)) {
        d2d->FillGeometry(m_cache.arrowPaper.Get(), br);
      }
    }
    d2d->SetTransform(cardRaw);
  }

  if (kPreviewImageHeight > 0.0f) {
    PushMaskClip(tr, m_cache.picMask.Get());
    d2d->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, w, kPreviewImageHeight),
                             D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    menu_art::DrawArt(tr, info.art, D2D1::RectF(0.0f, 0.0f, w, kPreviewImageHeight), false);
    d2d->PopAxisAlignedClip();
    PopLayer(tr);
  }

  const float exTop = kPreviewImageHeight + 18.0f;
  const float exH = std::min(116.0f, 23.0f * static_cast<float>(m_previewTextLines));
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
    if (m_cache.bodyFade) {
      d2d->FillRectangle(D2D1::RectF(fx0, exTop + exH - 23.0f, fx1, exTop + exH),
                         m_cache.bodyFade.Get());
    }
  }

  if (!info.meta.empty()) {
    graphics::TextRenderer::TextBlockOptions o;
    o.lineHeight = 20.0f;
    tr.DrawTextBlock(info.meta,
                     D2D1::RectF(18.0f, exTop + exH + 4.0f + 6.0f, w - 18.0f, exTop + exH + 40.0f),
                     TextOf("Yu Gothic UI Semibold", 14.0f, Rgb(0x72777d)), o);
  }

  if (faded) {
    PopLayer(tr);
  }
  d2d->SetTransform(prev);
}

} // namespace game::scenes
