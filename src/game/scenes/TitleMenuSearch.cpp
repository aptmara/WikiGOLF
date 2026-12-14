/**
 * @file TitleMenuSearch.cpp
 * @brief 検索候補と入力中の文字を描画し、見出しの座標と文字サイズを補間する。
 */
#include "TitleMenuSheet.h"
#include "TitleMenuLayout.h"
#include "TitleMenuEasing.h"
#include "TitleMenuArt.h"
#include "TitleMenuDrawing.h"
#include "../../core/GameContext.h"
#include "../../ecs/World.h"
#include "../../graphics/TextRenderer.h"
#include "../components/UIText.h"
#include <algorithm>
#include <cmath>

namespace game::scenes {
using namespace title_menu;

namespace {
/** @brief fn が書き込む線分と円弧から Direct2D のパスを作る。 */
template <class F>
Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildPath(graphics::TextRenderer &tr, F &&fn) {
  Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
  auto *factory = tr.GetD2DFactory();
  if (!factory || FAILED(factory->CreatePathGeometry(&geo))) {
    return nullptr;
  }
  Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
  if (FAILED(geo->Open(&sink))) {
    return nullptr;
  }
  fn(sink.Get());
  sink->Close();
  return geo;
}

/** @brief from から to に向かって色を補間するブラシを作る。 */
Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> MakeGradient(graphics::TextRenderer &tr,
                                                              D2D1_POINT_2F from, D2D1_POINT_2F to,
                                                              const D2D1_COLOR_F &a,
                                                              const D2D1_COLOR_F &b) {
  Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
  auto *d2d = tr.GetD2DContext();
  if (!d2d) {
    return nullptr;
  }
  const D2D1_GRADIENT_STOP stops[2] = {{0.0f, a}, {1.0f, b}};
  Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
  if (FAILED(d2d->CreateGradientStopCollection(stops, 2, &coll))) {
    return nullptr;
  }
  d2d->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to), coll.Get(), &brush);
  return brush;
}

struct Candidate {
  const wchar_t *title;
  const wchar_t *desc;
};
constexpr Candidate kCandidatesForGo[5] = {
    {L"ゴール", L"たどり着けばカップインとなる目的の記事"},
    {L"ゴルフ", L"クラブで球を打ち、少ない打数で穴に入れる球技"},
    {L"碁盤", L"囲碁や五目並べに使う、縦横 19 本の線を引いた盤"},
    {L"午後", L"正午から夜の 12 時までの間"},
    {L"ゴム", L"引き伸ばしても元に戻る性質をもつ物質"}};
constexpr Candidate kCandidatesForGoru[5] = {
    {L"ゴルフ", L"クラブで球を打ち、少ない打数で穴に入れる球技"},
    {L"ゴルフ場", L"ゴルフをするために造られた広い芝の土地"},
    {L"ゴルフクラブ", L"球を打つための長い柄の道具"},
    {L"ゴルファー", L"ゴルフをする人"},
    {L"ゴルフボール", L"表面に小さなくぼみがある白い球"}};
constexpr Candidate kCandidatesForGolf[5] = {
    {L"ゴルフ", L"クラブで球を打ち、少ない打数で穴に入れる球技"},
    {L"ゴルフ場", L"ゴルフをするために造られた広い芝の土地"},
    {L"ゴルフクラブ", L"球を打つための長い柄の道具"},
    {L"ゴルフボール", L"表面に小さなくぼみがある白い球"},
    {L"ゴルフの歴史", L"羊飼いの遊びから世界の競技になるまで"}};

} // namespace

void TitleMenuSheet::EnsureCache(graphics::TextRenderer &tr) const {
  if (m_cache.generation == tr.ResourceGeneration() && m_cache.shadowGeo) {
    return;
  }
  m_cache = DrawCache{};
  m_cache.generation = tr.ResourceGeneration();
  auto *factory = tr.GetD2DFactory();
  if (!factory) {
    return;
  }
  constexpr float kShadowH = 8.0f;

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

  auto triangle = [&](D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c) {
    return BuildPath(tr, [&](ID2D1GeometrySink *s) {
      s->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
      s->AddLine(b);
      s->AddLine(c);
      s->EndFigure(D2D1_FIGURE_END_CLOSED);
    });
  };
  m_cache.arrowGold =
      triangle(D2D1::Point2F(-10.0f, 10.0f), D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(0.0f, 20.0f));
  m_cache.arrowPaper =
      triangle(D2D1::Point2F(-8.0f, 10.0f), D2D1::Point2F(1.0f, 1.0f), D2D1::Point2F(1.0f, 19.0f));
  factory->CreateRoundedRectangleGeometry(
      D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, kPreviewWidth, kPreviewImageHeight + 6.0f), 3.0f,
                        3.0f),
      &m_cache.picMask);
  const float fx0 = 18.0f + (kPreviewWidth - 36.0f) * 0.7f, fx1 = kPreviewWidth - 18.0f;
  m_cache.bodyFade = MakeGradient(tr, D2D1::Point2F(fx0, 0.0f), D2D1::Point2F(fx1, 0.0f),
                                  D2D1::ColorF(1.0f, 253.0f / 255.0f, 248.0f / 255.0f, 0.0f),
                                  D2D1::ColorF(1.0f, 253.0f / 255.0f, 248.0f / 255.0f, 1.0f));
  factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                         D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND,
                                                         10.0f, D2D1_DASH_STYLE_DOT, 0.0f),
                             nullptr, 0, &m_cache.dots);
}

void TitleMenuSheet::DrawLinkShadows(graphics::TextRenderer &tr) const {
  auto *d2d = tr.GetD2DContext();
  if (!d2d || !m_ctx) {
    return;
  }
  EnsureCache(tr);
  if (!m_cache.shadowGeo || !m_cache.shadowBrush) {
    return;
  }
  D2D1_MATRIX_3X2_F prevRaw;
  d2d->GetTransform(&prevRaw);
  for (const Link &link : m_links) {
    const auto *face = m_ctx->world.Get<components::UIText>(link.face);
    if (!face || !face->visible || face->opacity <= 0.001f) {
      continue;
    }

    const float x0 = face->x + 5.0f;
    const float x1 = face->x + link.w - 5.0f;
    const float y0 = face->y + (link.h - kLinkEdge);

    d2d->SetTransform(D2D1::Matrix3x2F::Scale(x1 - x0, 1.0f) *
                      D2D1::Matrix3x2F::Translation(x0, y0) * AsMatrix(prevRaw));
    m_cache.shadowBrush->SetOpacity(std::clamp(face->opacity, 0.0f, 1.0f));
    d2d->FillGeometry(m_cache.shadowGeo.Get(), m_cache.shadowBrush.Get());
  }
  d2d->SetTransform(prevRaw);
}

void TitleMenuSheet::DrawSearch(graphics::TextRenderer &tr) const {
  using menu_art::Rgb;
  auto *d2d = tr.GetD2DContext();
  auto *factory = tr.GetD2DFactory();
  if (!d2d || !factory) {
    return;
  }
  EnsureCache(tr);
  const float c = m_introClock;
  if (c < kSearchStart) {
    return;
  }

  const float W = kSheetWidth;
  const float inpW = W - kSearchButtonWidth;
  const D2D1_COLOR_F ink = Rgb(0x202122);
  const D2D1_COLOR_F paper = Rgb(0xfffdf8);

  const float inEase = EaseInOut(std::clamp((c - kSearchStart) / 0.2f, 0.0f, 1.0f));
  float opacity = inEase;
  if (c >= kSheetOpen) {
    opacity *= 1.0f - EaseInOut(std::clamp((c - kSheetOpen) / 0.3f, 0.0f, 1.0f));
  }
  const float dy = 20.0f * (1.0f - inEase);

  D2D1_MATRIX_3X2_F prevRaw;
  d2d->GetTransform(&prevRaw);
  const D2D1::Matrix3x2F plane =
      D2D1::Matrix3x2F::Translation(kSheetLeft, kSheetTop) * AsMatrix(prevRaw);

  auto fill = [&](const D2D1_COLOR_F &color, const D2D1_RECT_F &r) {
    if (auto *b = tr.GetSolidBrush(color)) {
      d2d->FillRectangle(r, b);
    }
  };
  auto fillRound = [&](const D2D1_COLOR_F &color, const D2D1_RECT_F &r, float rad) {
    if (auto *b = tr.GetSolidBrush(color)) {
      d2d->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b);
    }
  };

  if (opacity > 0.001f) {
    const D2D1::Matrix3x2F boxSpace = D2D1::Matrix3x2F::Translation(0.0f, dy) * plane;
    d2d->SetTransform(boxSpace);
    const bool faded = PushFade(tr, opacity);

    if (c >= 2.45f) {
      const float w =
          W * CubicBezier(0.3f, 0.6f, 0.4f, 1.0f, std::clamp((c - 2.45f) / 0.45f, 0.0f, 1.0f));
      fillRound(Rgb(0x2a4fa8), D2D1::RectF(0.0f, -4.0f, w, -1.0f), 1.5f);
    }

    const bool focus = c >= 0.4f;
    auto leftPath = [&](float inset, float rightX, bool closed) {
      const float r = std::max(3.0f - inset, 0.5f);
      return BuildPath(tr, [&](ID2D1GeometrySink *s) {
        D2D1_FIGURE_BEGIN begin = D2D1_FIGURE_BEGIN_HOLLOW;
        D2D1_FIGURE_END end = D2D1_FIGURE_END_OPEN;
        if (closed) {
          begin = D2D1_FIGURE_BEGIN_FILLED;
          end = D2D1_FIGURE_END_CLOSED;
        }
        s->BeginFigure(D2D1::Point2F(rightX, inset), begin);
        s->AddLine(D2D1::Point2F(inset + r, inset));
        s->AddArc(D2D1::ArcSegment(D2D1::Point2F(inset, inset + r), D2D1::SizeF(r, r), 0.0f,
                                   D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
        s->AddLine(D2D1::Point2F(inset, kSearchHeight - inset - r));
        s->AddArc(D2D1::ArcSegment(D2D1::Point2F(inset + r, kSearchHeight - inset),
                                   D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                                   D2D1_ARC_SIZE_SMALL));
        s->AddLine(D2D1::Point2F(rightX, kSearchHeight - inset));
        s->EndFigure(end);
      });
    };
    if (auto geo = leftPath(0.0f, inpW, true)) {
      if (auto *b = tr.GetSolidBrush(paper)) {
        d2d->FillGeometry(geo.Get(), b);
      }
    }
    if (auto geo = leftPath(0.5f, inpW, false)) {
      unsigned borderColor = 0x72777d;
      if (focus) {
        borderColor = 0x2a4fa8;
      }
      if (auto *b = tr.GetSolidBrush(Rgb(borderColor))) {
        d2d->DrawGeometry(geo.Get(), b, 1.0f);
      }
    }
    if (focus) {
      if (auto geo = leftPath(1.5f, inpW - 0.5f, true)) {
        if (auto *b = tr.GetSolidBrush(Rgb(0x2a4fa8))) {
          d2d->DrawGeometry(geo.Get(), b, 1.0f);
        }
      }
    }
    menu_art::DrawSearchIcon(tr, D2D1::RectF(15.0f, 13.0f, 37.0f, 35.0f), Rgb(0x54595d));

    if (auto geo = BuildPath(tr, [&](ID2D1GeometrySink *s) {
          const float x0 = inpW + 0.5f, x1 = W - 0.5f, y0 = 0.5f, y1 = kSearchHeight - 0.5f,
                      r = 2.5f;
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
      if (auto *b = tr.GetSolidBrush(Rgb(0xf8f6ef))) {
        d2d->FillGeometry(geo.Get(), b);
      }
      if (auto *b = tr.GetSolidBrush(Rgb(0x72777d))) {
        d2d->DrawGeometry(geo.Get(), b, 1.0f);
      }
    }
    {
      graphics::TextRenderer::TextBlockOptions o;
      o.lineHeight = 46.0f;
      tr.DrawTextBlock(
          L"検索", D2D1::RectF(inpW, 1.0f, W, 47.0f),
          TextOf("Yu Gothic UI Bold", 20.0f, Rgb(0x404244), graphics::TextAlign::Center), o);
    }

    {
      static const struct {
        float t;
        const wchar_t *s;
      } kSeq[] = {{0.55f, L"ｇ"},   {0.66f, L"ご"},     {0.82f, L"ごｒ"},
                  {0.94f, L"ごる"}, {1.12f, L"ごるｆ"}, {1.24f, L"ごるふ"}};
      std::wstring fixed, comp;
      enum class InputState { EmptyOrCommitted, Composing, Converting };
      InputState state = InputState::EmptyOrCommitted;
      if (c >= 1.8f) {
        fixed = L"ゴルフ";
      } else if (c >= 1.5f) {
        comp = L"ゴルフ";
        state = InputState::Converting;
      } else {
        for (const auto &q : kSeq) {
          if (c >= q.t) {
            comp = q.s;
            state = InputState::Composing;
          }
        }
      }
      const auto style = TextOf("Yu Gothic UI Semibold", kSearchFontSize, ink);
      graphics::TextRenderer::TextBlockOptions o;
      o.lineHeight = kSearchFontSize;
      float endX = kSearchTextLeft;
      if (c < 0.4f) {
        tr.DrawTextBlock(L"Wikipedia内を検索",
                         D2D1::RectF(kSearchTextLeft, kSearchTextTop, kSearchTextLeft + 300.0f,
                                     kSearchTextTop + kSearchFontSize),
                         TextOf("Yu Gothic UI Semibold", kSearchFontSize, Rgb(0x72777d)), o);
      } else {
        const std::wstring all = fixed + comp;
        auto measure = [&](const std::wstring &str) {
          if (str.empty()) {
            return 0.0f;
          }
          auto mo = o;
          mo.measureOnly = true;
          return tr.DrawTextBlock(str, D2D1::RectF(0.0f, 0.0f, 300.0f, 30.0f), style, mo).width;
        };
        const float fixedW = measure(fixed);
        const float allW = measure(all);
        endX = kSearchTextLeft + allW;
        if (c < kSheetOpen) {
          if (state == InputState::Converting) {
            fill(Rgb(0xcfe0ff), D2D1::RectF(kSearchTextLeft + fixedW, 10.35f, endX, 37.65f));
          }
          tr.DrawTextBlock(all,
                           D2D1::RectF(kSearchTextLeft, kSearchTextTop, kSearchTextLeft + 300.0f,
                                       kSearchTextTop + kSearchFontSize),
                           style, o);
          if (state == InputState::Converting) {
            fill(ink, D2D1::RectF(kSearchTextLeft + fixedW, 37.65f, endX, 40.65f));
          } else if (state == InputState::Composing) {
            if (auto *b = tr.GetSolidBrush(ink)) {
              d2d->DrawLine(D2D1::Point2F(kSearchTextLeft + fixedW + 1.0f, 38.65f),
                            D2D1::Point2F(endX - 1.0f, 38.65f), b, 2.0f, m_cache.dots.Get());
            }
          }
        }
      }

      if (focus && c < kSheetOpen && std::fmod(c - 0.4f, 1.06f) < 0.53f) {
        fill(ink, D2D1::RectF(endX + 1.0f, 11.0f, endX + 3.0f, 37.0f));
      }
    }

    if (c >= 0.70f) {
      const Candidate *list = kCandidatesForGolf;
      const wchar_t *query = L"ゴルフ";
      if (c < 0.98f) {
        list = kCandidatesForGo;
        query = L"ご";
      } else if (c < 1.8f) {
        list = kCandidatesForGoru;
        query = L"ごる";
      }
      constexpr float kBoxY = 47.0f, kBoxH = 414.0f, kRowH = 72.0f;

      for (int k = 4; k >= 1; --k) {
        const float f = static_cast<float>(k);
        fillRound(Rgb(0x000000, 0.015f),
                  D2D1::RectF(-f, kBoxY + 4.0f - f, W + f, kBoxY + kBoxH + 4.0f + f), 3.0f + f);
      }
      for (int k = 6; k >= 1; --k) {
        const float f = static_cast<float>(k);
        fillRound(Rgb(0x000000, 0.012f), D2D1::RectF(-f, kBoxY - f, W + f, kBoxY + kBoxH + f),
                  3.0f + f);
      }
      fillRound(paper, D2D1::RectF(0.0f, kBoxY, W, kBoxY + kBoxH), 3.0f);
      if (auto *b = tr.GetSolidBrush(Rgb(0xa2a9b1))) {
        d2d->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(0.5f, kBoxY + 0.5f, W - 0.5f, kBoxY + kBoxH - 0.5f), 3.0f,
                              3.0f),
            b, 1.0f);
      }

      auto leaveProgress = [&](int index) {
        if (c < 2.45f) {
          return 0.0f;
        }
        return EaseInOut(
            std::clamp((c - 2.45f - 0.03f * static_cast<float>(index)) / 0.18f, 0.0f, 1.0f));
      };
      for (int i = 0; i < 5; ++i) {
        const float p = leaveProgress(i);
        if (p >= 0.999f) {
          continue;
        }
        const float y0 = kBoxY + 1.0f + kRowH * static_cast<float>(i);
        d2d->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, 8.0f * p) * boxSpace);
        const bool rowFaded = PushFade(tr, 1.0f - p);

        if (i == 0 && c >= 2.05f) {
          unsigned background = 0xeaecf0;
          if (c >= 2.40f) {
            background = 0xdadde3;
          }
          fill(Rgb(background), D2D1::RectF(1.0f, y0, W - 1.0f, y0 + kRowH));
        }

        graphics::TextRenderer::TextBlockOptions to;
        to.lineHeight = 27.0f;
        tr.DrawTextBlock(list[i].title, D2D1::RectF(16.0f, y0 + 11.0f, W - 13.0f, y0 + 38.0f),
                         TextOf("Yu Gothic UI Bold", 20.0f, ink), to);
        graphics::TextRenderer::TextBlockOptions so;
        so.lineHeight = 22.95f;
        so.singleLineEllipsis = true;
        tr.DrawTextBlock(list[i].desc, D2D1::RectF(16.0f, y0 + 38.0f, W - 13.0f, y0 + 61.0f),
                         TextOf("Yu Gothic UI", 17.0f, Rgb(0x54595d)), so);
        if (rowFaded) {
          PopLayer(tr);
        }
      }
      {
        const float p = leaveProgress(5);
        if (p < 0.999f) {
          const float y0 = kBoxY + 1.0f + kRowH * 5.0f;
          d2d->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, 8.0f * p) * boxSpace);
          const bool footFaded = PushFade(tr, 1.0f - p);
          fill(Rgb(0xeaecf0), D2D1::RectF(1.0f, y0 - 1.0f, W - 1.0f, y0));
          menu_art::DrawPageSearchIcon(tr, D2D1::RectF(26.0f, y0 + 12.5f, 52.0f, y0 + 38.5f),
                                       Rgb(0x54595d));
          graphics::TextRenderer::TextBlockOptions fo;
          fo.lineHeight = 26.0f;
          fo.boldStart = 0;
          fo.boldLength = static_cast<UINT32>(std::wstring(query).size());
          tr.DrawTextBlock(std::wstring(query) + L" を含むページを検索",
                           D2D1::RectF(77.0f, y0 + 12.5f, W - 8.0f, y0 + 38.5f),
                           TextOf("Yu Gothic UI", 18.0f, ink), fo);
          if (footFaded) {
            PopLayer(tr);
          }
        }
      }
      d2d->SetTransform(boxSpace);
    }
    if (faded) {
      PopLayer(tr);
    }
  }

  d2d->SetTransform(prevRaw);
}

void TitleMenuSheet::DrawHeading(graphics::TextRenderer &tr) const {
  using menu_art::Rgb;
  auto *d2d = tr.GetD2DContext();
  if (!d2d) {
    return;
  }
  const float c = m_introClock;
  float p = 1.0f, fade = 1.0f;
  if (!m_introDone) {
    if (c < kSheetOpen) {
      return;
    }
    const float t = std::clamp((c - kSheetOpen) / 0.62f, 0.0f, 1.0f);
    p = CubicBezier(0.3f, 0.7f, 0.2f, 1.0f, t);

    fade = EaseInOut(std::clamp((t - 0.1f) / 0.38f, 0.0f, 1.0f));
  }
  const float scale =
      (kSearchFontSize + (kHeadingFontSize - kSearchFontSize) * p) / kHeadingFontSize;
  const float cx = kSearchTextLeft + (m_headingX - kSearchTextLeft) * p;
  const float cy = kSearchCenterY + (m_headingCenterY - kSearchCenterY) * p;

  D2D1_MATRIX_3X2_F prevRaw;
  d2d->GetTransform(&prevRaw);

  d2d->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) *
                    D2D1::Matrix3x2F::Translation(kSheetLeft + cx, kSheetTop + cy) *
                    AsMatrix(prevRaw));
  graphics::TextRenderer::TextBlockOptions o;
  o.lineHeight = kHeadingFontSize;
  const D2D1_RECT_F rect =
      D2D1::RectF(0.0f, -0.5f * kHeadingFontSize, 400.0f, 0.5f * kHeadingFontSize);
  const D2D1_COLOR_F ink = Rgb(0x202122);
  if (fade < 0.999f) {
    tr.DrawTextBlock(L"ゴルフ", rect,
                     TextOf("Yu Gothic UI Semibold", kHeadingFontSize, WithAlpha(ink, 1.0f - fade)),
                     o);
  }
  if (fade > 0.001f) {
    tr.DrawTextBlock(
        L"ゴルフ", rect,
        TextOf(menu_art::SerifHeadingFont(true), kHeadingFontSize, WithAlpha(ink, fade)), o);
  }
  d2d->SetTransform(prevRaw);
}

} // namespace game::scenes
