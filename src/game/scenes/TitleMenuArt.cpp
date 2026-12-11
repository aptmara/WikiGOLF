/**
 * @file TitleMenuArt.cpp
 * @brief タイトルメニューの挿絵の実装（見本 HTML の SVG を Direct2D で写したもの）
 */

#include "TitleMenuArt.h"

#include <map>
#include <utility>
#include "../../graphics/TextRenderer.h"
#include <cmath>
#include <string>
#include <unordered_map>
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>

namespace game::scenes::menu_art {

using Microsoft::WRL::ComPtr;

namespace {

D2D1::Matrix3x2F AsMatrix(const D2D1_MATRIX_3X2_F &m) {
  return *reinterpret_cast<const D2D1::Matrix3x2F *>(&m);
}

/** @brief Windows に入っているフォントファミリーか調べます（結果は覚えておく）。 */
bool HasSystemFontFamily(const wchar_t *family) {
  static std::unordered_map<std::wstring, bool> cache;
  const auto it = cache.find(family);
  if (it != cache.end()) return it->second;
  bool exists = false;
  ComPtr<IDWriteFactory> factory;
  ComPtr<IDWriteFontCollection> fonts;
  if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                    reinterpret_cast<IUnknown **>(factory.GetAddressOf()))) &&
      SUCCEEDED(factory->GetSystemFontCollection(&fonts, FALSE))) {
    UINT32 index = 0;
    BOOL found = FALSE;
    exists = SUCCEEDED(fonts->FindFamilyName(family, &index, &found)) && found;
  }
  cache.emplace(family, exists);
  return exists;
}

// 見本の P（色）
constexpr unsigned kSky = 0xbfe1f6;
constexpr unsigned kHill = 0x7fb85a;
constexpr unsigned kHill2 = 0x5f9a44;
constexpr unsigned kSand = 0xead9a6;
constexpr unsigned kRed = 0xdd3333;
constexpr unsigned kBlue = 0x2a4fa8;

/**
 * @brief 線の形（StrokeStyle）の作り置き。ファクトリから作る図形資源は、デバイスを作り直しても
 *        使えるが、ファクトリ自体が替わる（Shutdown のあと）ときは捨てて作り直す。
 */
ComPtr<ID2D1StrokeStyle> CachedStroke(graphics::TextRenderer &tr, ID2D1Factory1 *factory,
                                      float dash, float gap) {
  static std::map<std::pair<float, float>, ComPtr<ID2D1StrokeStyle>> cache;
  static ID2D1Factory1 *owner = nullptr;
  static uint32_t generation = 0;
  if (owner != factory || generation != tr.ResourceGeneration()) {
    cache.clear();
    owner = factory;
    generation = tr.ResourceGeneration();
  }
  auto &slot = cache[{dash, gap}];
  if (slot) return slot;
  if (dash > 0.0f) {
    const float pattern[2] = {dash, gap};  // D2D の破線の長さは線の太さを 1 とした倍率
    factory->CreateStrokeStyle(
        D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                    D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.0f,
                                    D2D1_DASH_STYLE_CUSTOM, 0.0f),
        pattern, 2, &slot);
  } else {  // dash == 0: 端が丸い実線
    factory->CreateStrokeStyle(
        D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                    D2D1_CAP_STYLE_ROUND),
        nullptr, 0, &slot);
  }
  return slot;
}

/** @brief 絵を描く道具（SVG の要素に近い呼び方で図形を描く） */
class Painter {
public:
  explicit Painter(graphics::TextRenderer &tr)
      : m_tr(tr), m_d2d(tr.GetD2DContext()), m_factory(tr.GetD2DFactory()) {}

  bool Valid() const { return m_d2d && m_factory; }

  void Rect(float x, float y, float w, float h, unsigned fill, float alpha = 1.0f) {
    if (auto *b = m_tr.GetSolidBrush(Rgb(fill, alpha)))
      m_d2d->FillRectangle(D2D1::RectF(x, y, x + w, y + h), b);
  }
  void RectStroke(float x, float y, float w, float h, float r, unsigned fill,
                  unsigned stroke, float sw) {
    const auto rr = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r);
    if (auto *b = m_tr.GetSolidBrush(Rgb(fill))) m_d2d->FillRoundedRectangle(rr, b);
    if (auto *b = m_tr.GetSolidBrush(Rgb(stroke))) m_d2d->DrawRoundedRectangle(rr, b, sw);
  }
  void RoundRect(float x, float y, float w, float h, float r, unsigned fill) {
    if (auto *b = m_tr.GetSolidBrush(Rgb(fill)))
      m_d2d->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), b);
  }
  void Ellipse(float cx, float cy, float rx, float ry, unsigned fill) {
    if (auto *b = m_tr.GetSolidBrush(Rgb(fill)))
      m_d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), b);
  }
  void Circle(float cx, float cy, float r, unsigned fill) { Ellipse(cx, cy, r, r, fill); }
  void CircleStroke(float cx, float cy, float r, unsigned fill, unsigned stroke, float sw) {
    Circle(cx, cy, r, fill);
    if (auto *b = m_tr.GetSolidBrush(Rgb(stroke)))
      m_d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b, sw);
  }
  void Line(float x1, float y1, float x2, float y2, unsigned color, float sw,
            bool round = false) {
    auto *b = m_tr.GetSolidBrush(Rgb(color));
    if (!b) return;
    ComPtr<ID2D1StrokeStyle> holder;
    if (round) holder = CachedStroke(m_tr, m_factory, 0.0f, 0.0f);
    ID2D1StrokeStyle *style = holder.Get();
    m_d2d->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), b, sw, style);
  }

  /** @brief 閉じた図形を塗る。fn(sink) で BeginFigure 〜 EndFigure を書く。 */
  template <class F> void FillPath(unsigned fill, F &&fn) {
    auto geo = MakePath(fn);
    if (!geo) return;
    if (auto *b = m_tr.GetSolidBrush(Rgb(fill))) m_d2d->FillGeometry(geo.Get(), b);
  }
  /** @brief 線だけの図形を描く（dash > 0 なら破線。SVG と同じ「線の太さに関係しない長さ」） */
  template <class F>
  void StrokePath(unsigned color, float sw, F &&fn, float dash = 0.0f, float gap = 0.0f) {
    auto geo = MakePath(fn);
    if (!geo) return;
    auto *b = m_tr.GetSolidBrush(Rgb(color));
    if (!b) return;
    ComPtr<ID2D1StrokeStyle> style;
    if (dash > 0.0f) {
      style = CachedStroke(m_tr, m_factory, dash / sw, gap / sw);
    }
    m_d2d->DrawGeometry(geo.Get(), b, sw, style.Get());
  }

  graphics::TextRenderer &Renderer() { return m_tr; }
  ID2D1DeviceContext *Context() { return m_d2d; }

private:
  template <class F> ComPtr<ID2D1PathGeometry> MakePath(F &fn) {
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(m_factory->CreatePathGeometry(&geo))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink))) return nullptr;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    fn(sink.Get());
    sink->Close();
    return geo;
  }

  graphics::TextRenderer &m_tr;
  ID2D1DeviceContext *m_d2d;
  ID2D1Factory1 *m_factory;
};

using Sink = ID2D1GeometrySink;
inline D2D1_POINT_2F Pt(float x, float y) { return D2D1::Point2F(x, y); }
inline void Quad(Sink *s, float cx, float cy, float x, float y) {
  s->AddQuadraticBezier(D2D1::QuadraticBezierSegment(Pt(cx, cy), Pt(x, y)));
}
inline void Cubic(Sink *s, float x1, float y1, float x2, float y2, float x, float y) {
  s->AddBezier(D2D1::BezierSegment(Pt(x1, y1), Pt(x2, y2), Pt(x, y)));
}
inline void Arc(Sink *s, float x, float y, float r, bool clockwise, bool large = false) {
  s->AddArc(D2D1::ArcSegment(Pt(x, y), D2D1::SizeF(r, r), 0.0f,
                             clockwise ? D2D1_SWEEP_DIRECTION_CLOCKWISE
                                       : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                             large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
}

// ---- 各絵（見本の art の SVG を、同じ座標のまま写す）----

void DrawFlag(Painter &p) {
  p.Rect(0, 0, 320, 192, kSky);
  p.FillPath(kHill, [](Sink *s) {  // M0 120 Q90 80 180 112 T320 100 V192H0z
    s->BeginFigure(Pt(0, 120), D2D1_FIGURE_BEGIN_FILLED);
    Quad(s, 90, 80, 180, 112);
    Quad(s, 270, 144, 320, 100);
    s->AddLine(Pt(320, 192));
    s->AddLine(Pt(0, 192));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  p.FillPath(kHill2, [](Sink *s) {  // M0 150 Q120 120 320 150 V192H0z
    s->BeginFigure(Pt(0, 150), D2D1_FIGURE_BEGIN_FILLED);
    Quad(s, 120, 120, 320, 150);
    s->AddLine(Pt(320, 192));
    s->AddLine(Pt(0, 192));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  p.Ellipse(170, 150, 46, 10, 0x9bd07a);
  p.Line(172, 150, 172, 78, 0xffffff, 3);
  p.FillPath(kRed, [](Sink *s) {  // M174 78 L210 88 L174 98z
    s->BeginFigure(Pt(174, 78), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(Pt(210, 88));
    s->AddLine(Pt(174, 98));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  p.Circle(172, 150, 5, 0x1d2b12);
}

void DrawBall(Painter &p) {
  p.Rect(0, 0, 320, 192, kSky);
  p.FillPath(kHill, [](Sink *s) {  // M0 140 Q160 118 320 140 V192H0z
    s->BeginFigure(Pt(0, 140), D2D1_FIGURE_BEGIN_FILLED);
    Quad(s, 160, 118, 320, 140);
    s->AddLine(Pt(320, 192));
    s->AddLine(Pt(0, 192));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  p.Rect(157, 118, 6, 36, 0xf2efe4);
  p.FillPath(0xf2efe4, [](Sink *s) {  // M146 118h28l-6 6h-16z
    s->BeginFigure(Pt(146, 118), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(Pt(174, 118));
    s->AddLine(Pt(168, 124));
    s->AddLine(Pt(152, 124));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  p.CircleStroke(160, 92, 28, 0xffffff, 0xd8dde3, 2);
  const float dimples[5][2] = {{150, 84}, {162, 80}, {172, 90}, {156, 98}, {168, 104}};
  for (const auto &d : dimples) p.Circle(d[0], d[1], 2.5f, 0xc9d2dc);
  p.StrokePath(kBlue, 3, [](Sink *s) {  // M200 70 q30 -20 70 -6
    s->BeginFigure(Pt(200, 70), D2D1_FIGURE_BEGIN_HOLLOW);
    Quad(s, 230, 50, 270, 64);
    s->EndFigure(D2D1_FIGURE_END_OPEN);
  }, 6, 6);
  p.FillPath(kBlue, [](Sink *s) {  // M268 58 l8 8 -11 3z
    s->BeginFigure(Pt(268, 58), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(Pt(276, 66));
    s->AddLine(Pt(265, 69));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
}

void DrawCal(Painter &p) {
  const Today today = GetToday();
  p.Rect(0, 0, 320, 192, 0xeef3e6);
  p.RectStroke(96, 26, 128, 140, 8, 0xffffff, 0xc8ccd1, 2);
  p.FillPath(kRed, [](Sink *s) {  // M96 34a8 8 0 0 1 8-8h112a8 8 0 0 1 8 8v26H96z
    s->BeginFigure(Pt(96, 34), D2D1_FIGURE_BEGIN_FILLED);
    Arc(s, 104, 26, 8, true);
    s->AddLine(Pt(216, 26));
    Arc(s, 224, 34, 8, true);
    s->AddLine(Pt(224, 60));
    s->AddLine(Pt(96, 60));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });

  auto &tr = p.Renderer();
  graphics::TextRenderer::TextBlockOptions anchor;
  anchor.anchorBaseline = true;
  graphics::TextStyle style;
  style.align = graphics::TextAlign::Center;

  style.fontFamily = "Yu Gothic UI Bold";
  style.fontSize = 17.0f;
  style.color = {1.0f, 1.0f, 1.0f, 1.0f};
  tr.DrawTextBlock(std::to_wstring(today.year) + L"年 " + std::to_wstring(today.month) + L"月",
                   D2D1::RectF(96, 50, 224, 80), style, anchor);

  style.fontFamily = SerifHeadingFont(true);
  style.fontSize = 56.0f;
  style.color = {0.125f, 0.129f, 0.133f, 1.0f};  // #202122
  tr.DrawTextBlock(std::to_wstring(today.day), D2D1::RectF(96, 118, 224, 190), style, anchor);

  const wchar_t *kWeek = L"日月火水木金土";
  const unsigned weekColor = today.weekday == 0 ? kRed : today.weekday == 6 ? kBlue : 0x54595d;
  const D2D1_COLOR_F wc = Rgb(weekColor);
  style.fontFamily = "Yu Gothic UI Bold";
  style.fontSize = 15.0f;
  style.color = {wc.r, wc.g, wc.b, 1.0f};
  tr.DrawTextBlock(std::wstring(1, kWeek[today.weekday % 7]) + L"曜日",
                   D2D1::RectF(96, 140, 224, 170), style, anchor);
}

void DrawMap(Painter &p) {
  p.Rect(0, 0, 320, 192, 0xf6f1e3);
  const float cards[3][2] = {{30, 40}, {130, 100}, {226, 40}};
  for (const auto &c : cards) p.RectStroke(c[0], c[1], 70, 44, 4, 0xffffff, 0xc8ccd1, 1);
  p.Rect(38, 50, 40, 5, 0xa2a9b1);
  p.Rect(138, 110, 40, 5, 0xa2a9b1);
  p.Rect(234, 50, 40, 5, 0xa2a9b1);
  p.StrokePath(kBlue, 3, [](Sink *s) {  // M100 62 C130 62 120 122 130 122 M200 122 C230 122 210 62 226 62
    s->BeginFigure(Pt(100, 62), D2D1_FIGURE_BEGIN_HOLLOW);
    Cubic(s, 130, 62, 120, 122, 130, 122);
    s->EndFigure(D2D1_FIGURE_END_OPEN);
    s->BeginFigure(Pt(200, 122), D2D1_FIGURE_BEGIN_HOLLOW);
    Cubic(s, 230, 122, 210, 62, 226, 62);
    s->EndFigure(D2D1_FIGURE_END_OPEN);
  }, 5, 6);
  p.CircleStroke(65, 72, 6, 0xffffff, 0x1d2b12, 2);
  p.Line(262, 78, 262, 52, 0x555555, 2);
  p.FillPath(kRed, [](Sink *s) {  // M263 52 l16 5 -16 5z
    s->BeginFigure(Pt(263, 52), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(Pt(279, 57));
    s->AddLine(Pt(263, 62));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
}

void DrawOpt(Painter &p) {
  p.Rect(0, 0, 320, 192, 0xeef1f5);
  const float ys[3] = {62, 96, 130};
  for (float y : ys) p.Line(70, y, 250, y, 0xa2a9b1, 6, true);
  p.Line(70, 62, 180, 62, kBlue, 6, true);
  p.Line(70, 96, 120, 96, kBlue, 6, true);
  p.Line(70, 130, 220, 130, kBlue, 6, true);
  p.CircleStroke(180, 62, 10, 0xffffff, kBlue, 3);
  p.CircleStroke(120, 96, 10, 0xffffff, kBlue, 3);
  p.CircleStroke(220, 130, 10, 0xffffff, kBlue, 3);
}

void DrawClub(Painter &p) {
  p.Rect(0, 0, 320, 192, kSky);
  p.Line(120, 30, 186, 150, 0x555555, 5);
  p.FillPath(0x7a8794, [](Sink *s) {  // M180 146 l30 4 -2 12 -34 -4z
    s->BeginFigure(Pt(180, 146), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(Pt(210, 150));
    s->AddLine(Pt(208, 162));
    s->AddLine(Pt(174, 158));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
}

void DrawCourse(Painter &p) {
  p.Rect(0, 0, 320, 192, kHill);
  p.StrokePath(0x9bd07a, 40, [](Sink *s) {  // M40 160 C100 40 220 160 280 40
    s->BeginFigure(Pt(40, 160), D2D1_FIGURE_BEGIN_HOLLOW);
    Cubic(s, 100, 40, 220, 160, 280, 40);
    s->EndFigure(D2D1_FIGURE_END_OPEN);
  });
  p.Ellipse(230, 130, 24, 10, kSand);
  p.Circle(70, 60, 16, kHill2);
  p.Circle(250, 170, 14, kHill2);
}

void DrawGolfer(Painter &p) {
  p.Rect(0, 0, 320, 192, kSky);
  p.FillPath(kHill, [](Sink *s) {  // M0 150 Q160 130 320 150 V192H0z
    s->BeginFigure(Pt(0, 150), D2D1_FIGURE_BEGIN_FILLED);
    Quad(s, 160, 130, 320, 150);
    s->AddLine(Pt(320, 192));
    s->AddLine(Pt(0, 192));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
  });
  p.Circle(160, 58, 14, 0x7a8794);
  p.RoundRect(148, 74, 24, 44, 8, 0xa8b4c0);
  p.Line(152, 118, 144, 150, 0x7a8794, 8);
  p.Line(168, 118, 176, 150, 0x7a8794, 8);
  p.Line(170, 84, 214, 40, 0x555555, 4);
}

void DrawHist(Painter &p) {
  p.Rect(0, 0, 320, 192, 0xefe6cf);
  p.RectStroke(96, 30, 128, 132, 0, 0xf8f1dc, 0xc9b27a, 2);
  p.Line(112, 56, 208, 56, 0xb9a46e, 3);
  p.Line(112, 74, 208, 74, 0xb9a46e, 3);
  p.Line(112, 92, 190, 92, 0xb9a46e, 3);
  p.Line(150, 140, 176, 110, 0x6b5a35, 3);
  p.CircleStroke(146, 142, 5, 0xffffff, 0x6b5a35, 1);
}

void DrawNoHint(Painter &p) {
  p.Rect(0, 0, 320, 192, 0xf6f1e3);
  const float ys[3] = {46, 84, 122};
  for (float y : ys) p.RectStroke(70, y, 180, 26, 5, 0xe9edf6, kBlue, 2);
  p.RoundRect(82, 55, 70, 8, 2, kBlue);
  p.RoundRect(82, 93, 92, 8, 2, kBlue);
  p.RoundRect(82, 131, 58, 8, 2, kBlue);
  p.Circle(226, 59, 6, 0xc8ccd1);
  p.Circle(226, 97, 6, 0xc8ccd1);
  p.Circle(226, 135, 6, 0xc8ccd1);
  p.Line(208, 40, 244, 156, kRed, 5, true);
}

/** @brief 20x20 の座標のアイコンを描く用に、座標を dest へ写します。 */
class IconScope {
public:
  IconScope(graphics::TextRenderer &tr, const D2D1_RECT_F &dest) : m_d2d(tr.GetD2DContext()) {
    if (!m_d2d) return;
    m_d2d->GetTransform(&m_prev);
    const float sx = (dest.right - dest.left) / 20.0f;
    const float sy = (dest.bottom - dest.top) / 20.0f;
    m_d2d->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) *
                        D2D1::Matrix3x2F::Translation(dest.left, dest.top) *
                        AsMatrix(m_prev));
  }
  ~IconScope() {
    if (m_d2d) m_d2d->SetTransform(m_prev);
  }

private:
  ID2D1DeviceContext *m_d2d = nullptr;
  D2D1_MATRIX_3X2_F m_prev{};
};

} // namespace

Today GetToday() {
  SYSTEMTIME st{};
  GetLocalTime(&st);
  Today t;
  t.year = st.wYear;
  t.month = st.wMonth;
  t.day = st.wDay;
  t.weekday = st.wDayOfWeek;
  return t;
}

const char *SerifHeadingFont(bool black) {
  if (HasSystemFontFamily(L"Noto Serif JP")) {
    return black ? "Noto Serif JP Black" : "Noto Serif JP Bold";
  }
  return "Yu Mincho Bold";
}

D2D1_COLOR_F Rgb(unsigned hex, float alpha) {
  return D2D1::ColorF(static_cast<float>((hex >> 16) & 0xff) / 255.0f,
                      static_cast<float>((hex >> 8) & 0xff) / 255.0f,
                      static_cast<float>(hex & 0xff) / 255.0f, alpha);
}

void DrawArt(graphics::TextRenderer &tr, Art art, const D2D1_RECT_F &dest, bool cropCenter) {
  Painter p(tr);
  if (!p.Valid()) return;
  auto *d2d = p.Context();

  D2D1_MATRIX_3X2_F prev;
  d2d->GetTransform(&prev);
  const float srcX = cropCenter ? 64.0f : 0.0f;
  const float srcW = cropCenter ? 192.0f : 320.0f;
  const float sx = (dest.right - dest.left) / srcW;
  const float sy = (dest.bottom - dest.top) / 192.0f;
  d2d->SetTransform(D2D1::Matrix3x2F::Translation(-srcX, 0.0f) * D2D1::Matrix3x2F::Scale(sx, sy) *
                    D2D1::Matrix3x2F::Translation(dest.left, dest.top) *
                    AsMatrix(prev));
  d2d->PushAxisAlignedClip(D2D1::RectF(srcX, 0.0f, srcX + srcW, 192.0f),
                           D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  switch (art) {
  case Art::Flag: DrawFlag(p); break;
  case Art::Ball: DrawBall(p); break;
  case Art::Cal: DrawCal(p); break;
  case Art::Map: DrawMap(p); break;
  case Art::Opt: DrawOpt(p); break;
  case Art::Club: DrawClub(p); break;
  case Art::Course: DrawCourse(p); break;
  case Art::Golfer: DrawGolfer(p); break;
  case Art::Hist: DrawHist(p); break;
  case Art::NoHint: DrawNoHint(p); break;
  }
  d2d->PopAxisAlignedClip();
  d2d->SetTransform(prev);
}

void DrawImageIcon(graphics::TextRenderer &tr, const D2D1_RECT_F &dest, const D2D1_COLOR_F &color) {
  Painter p(tr);
  if (!p.Valid()) return;
  IconScope scope(tr, dest);
  auto *b = tr.GetSolidBrush(color);
  if (!b) return;
  // M2 2h16v16H2z M4 4v8l3-3 3 3 2-2 4 4V4z と、右上の小さな丸（枠の中を抜いた絵）
  ComPtr<ID2D1PathGeometry> geo;
  if (FAILED(tr.GetD2DFactory()->CreatePathGeometry(&geo))) return;
  ComPtr<ID2D1GeometrySink> s;
  if (FAILED(geo->Open(&s))) return;
  s->SetFillMode(D2D1_FILL_MODE_WINDING);
  s->BeginFigure(Pt(2, 2), D2D1_FIGURE_BEGIN_FILLED);
  s->AddLine(Pt(18, 2));
  s->AddLine(Pt(18, 18));
  s->AddLine(Pt(2, 18));
  s->EndFigure(D2D1_FIGURE_END_CLOSED);
  s->BeginFigure(Pt(4, 4), D2D1_FIGURE_BEGIN_FILLED);
  s->AddLine(Pt(4, 12));
  s->AddLine(Pt(7, 9));
  s->AddLine(Pt(10, 12));
  s->AddLine(Pt(12, 10));
  s->AddLine(Pt(16, 14));
  s->AddLine(Pt(16, 4));
  s->EndFigure(D2D1_FIGURE_END_CLOSED);
  s->BeginFigure(Pt(13, 7), D2D1_FIGURE_BEGIN_FILLED);
  Arc(s.Get(), 10, 7, 1.5f, true, true);
  Arc(s.Get(), 13, 7, 1.5f, true);
  s->EndFigure(D2D1_FIGURE_END_CLOSED);
  s->Close();
  tr.GetD2DContext()->FillGeometry(geo.Get(), b);
}

void DrawSearchIcon(graphics::TextRenderer &tr, const D2D1_RECT_F &dest, const D2D1_COLOR_F &color) {
  Painter p(tr);
  if (!p.Valid()) return;
  IconScope scope(tr, dest);
  auto *b = tr.GetSolidBrush(color);
  if (!b) return;
  auto *d2d = tr.GetD2DContext();
  d2d->DrawEllipse(D2D1::Ellipse(Pt(8, 8), 6.0f, 6.0f), b, 2.0f);
  d2d->DrawLine(Pt(12.4f, 12.4f), Pt(18.3f, 18.3f), b, 2.0f);
}

void DrawPageSearchIcon(graphics::TextRenderer &tr, const D2D1_RECT_F &dest,
                        const D2D1_COLOR_F &color) {
  Painter p(tr);
  if (!p.Valid()) return;
  IconScope scope(tr, dest);
  auto *b = tr.GetSolidBrush(color);
  if (!b) return;
  auto *d2d = tr.GetD2DContext();
  d2d->DrawRectangle(D2D1::RectF(3.0f, 1.0f, 17.0f, 19.0f), b, 2.0f);
  d2d->DrawEllipse(D2D1::Ellipse(Pt(9.5f, 9.0f), 2.8f, 2.8f), b, 1.8f);
  d2d->DrawLine(Pt(11.5f, 11.2f), Pt(14.2f, 14.6f), b, 1.8f);
}

} // namespace game::scenes::menu_art
