/**
 * @file TextRendererText.cpp
 * @brief Direct2D 1.1/DirectWrite テキスト描画の実装
*/

#include "TextRenderer.h"
#include "TextRendererInternals.h"
#include <algorithm>
#include <cmath>
#include <d2d1_1.h>
#include <vector>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace graphics {

using text_renderer_detail::FloatBits;

namespace {

/**
 * @brief テキストレイアウトのグリフ輪郭をD2Dジオメトリとして集めるレンダラー
 * @details ずらし描きの重ね合わせではなく輪郭そのものをストロークするため、
 *          半透明色でも濃さのムラや斜め方向の欠けが出ない。
 */
class GlyphOutlineCollector final : public IDWriteTextRenderer {
public:
  explicit GlyphOutlineCollector(ID2D1Factory *factory) : m_factory(factory) {}

  /// 集めた輪郭を1つのジオメトリグループにまとめる（無ければ nullptr）
  ComPtr<ID2D1GeometryGroup> BuildGroup() const {
    if (!m_factory || m_geometries.empty()) return nullptr;
    std::vector<ID2D1Geometry *> raw;
    raw.reserve(m_geometries.size());
    for (const auto &g : m_geometries) raw.push_back(g.Get());
    ComPtr<ID2D1GeometryGroup> group;
    if (FAILED(m_factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, raw.data(),
                                              static_cast<UINT32>(raw.size()),
                                              &group))) {
      return nullptr;
    }
    return group;
  }

  // IUnknown（スタック上でのみ使うため参照カウントは形だけ）
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **obj) override {
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWritePixelSnapping) ||
        riid == __uuidof(IDWriteTextRenderer)) {
      *obj = static_cast<IDWriteTextRenderer *>(this);
      return S_OK;
    }
    *obj = nullptr;
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
  ULONG STDMETHODCALLTYPE Release() override { return 1; }

  // IDWritePixelSnapping
  HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void *, BOOL *disabled) override {
    *disabled = TRUE;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetCurrentTransform(void *,
                                                DWRITE_MATRIX *transform) override {
    *transform = DWRITE_MATRIX{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void *, FLOAT *ppd) override {
    *ppd = 1.0f;
    return S_OK;
  }

  // IDWriteTextRenderer
  HRESULT STDMETHODCALLTYPE DrawGlyphRun(
      void *, FLOAT baselineOriginX, FLOAT baselineOriginY, DWRITE_MEASURING_MODE,
      const DWRITE_GLYPH_RUN *glyphRun, const DWRITE_GLYPH_RUN_DESCRIPTION *,
      IUnknown *) override {
    if (!glyphRun || !glyphRun->fontFace || glyphRun->glyphCount == 0) return S_OK;

    ComPtr<ID2D1PathGeometry> path;
    if (FAILED(m_factory->CreatePathGeometry(&path))) return S_OK;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(path->Open(&sink))) return S_OK;
    HRESULT hr = glyphRun->fontFace->GetGlyphRunOutline(
        glyphRun->fontEmSize, glyphRun->glyphIndices, glyphRun->glyphAdvances,
        glyphRun->glyphOffsets, glyphRun->glyphCount, glyphRun->isSideways,
        (glyphRun->bidiLevel % 2) != 0, sink.Get());
    sink->Close();
    if (FAILED(hr)) return S_OK;

    ComPtr<ID2D1TransformedGeometry> placed;
    if (SUCCEEDED(m_factory->CreateTransformedGeometry(
            path.Get(),
            D2D1::Matrix3x2F::Translation(baselineOriginX, baselineOriginY),
            &placed))) {
      m_geometries.push_back(placed);
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DrawUnderline(void *, FLOAT, FLOAT,
                                          const DWRITE_UNDERLINE *,
                                          IUnknown *) override {
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DrawStrikethrough(void *, FLOAT, FLOAT,
                                              const DWRITE_STRIKETHROUGH *,
                                              IUnknown *) override {
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DrawInlineObject(void *, FLOAT, FLOAT,
                                             IDWriteInlineObject *, BOOL, BOOL,
                                             IUnknown *) override {
    return S_OK;
  }

private:
  ID2D1Factory *m_factory = nullptr;
  std::vector<ComPtr<ID2D1Geometry>> m_geometries;
};

} // namespace

void TextRenderer::RenderText(const std::wstring &text, const D2D1_RECT_F &rect,
                              const TextStyle &style) {
  DrawTextCore(text, rect, style);
}

IDWriteTextLayout *TextRenderer::GetOrCreateTextLayout(
    const std::wstring &text, IDWriteTextFormat *format,
    const std::string &fontFamily, float fontSize, TextAlign align,
    float maxWidth, float maxHeight) {
  TextLayoutEntry *entry = GetOrCreateTextLayoutEntry(
      text, format, fontFamily, fontSize, align, maxWidth, maxHeight);
  return entry ? entry->layout.Get() : nullptr;
}

TextRenderer::TextLayoutEntry *TextRenderer::GetOrCreateTextLayoutEntry(
    const std::wstring &text, IDWriteTextFormat *format,
    const std::string &fontFamily, float fontSize, TextAlign align,
    float maxWidth, float maxHeight) {
  if (!m_dwriteFactory || !format)
    return nullptr;

  TextLayoutKey key;
  key.text = text;
  key.fontFamily = fontFamily;
  key.fontSizeBits = FloatBits(fontSize);
  key.align = align;
  key.widthBits = FloatBits(maxWidth);
  key.heightBits = FloatBits(maxHeight);

  auto it = m_layoutCache.find(key);
  if (it != m_layoutCache.end()) {
    it->second.lastUsedFrame = m_frameCounter;
    return &it->second;
  }

  ComPtr<IDWriteTextLayout> layout;
  HRESULT hr = m_dwriteFactory->CreateTextLayout(
      text.c_str(), static_cast<UINT32>(text.length()), format, maxWidth,
      maxHeight, &layout);
  if (FAILED(hr))
    return nullptr;

  EvictLayoutCacheIfNeeded();

  TextLayoutEntry entry;
  entry.layout = layout;
  entry.lastUsedFrame = m_frameCounter;
  auto res = m_layoutCache.emplace(std::move(key), std::move(entry));
  return &res.first->second;
}

float TextRenderer::MeasureTextHeight(const std::wstring &text,
                                      const TextStyle &style, float maxWidth) {
  if (text.empty()) {
    return 0.0f;
  }
  IDWriteTextFormat *format =
      m_fontManager.GetFormat(style.fontFamily, style.fontSize, style.align);
  if (!format) {
    return -1.0f;
  }
  constexpr float kUnboundedHeight = 10000.0f;
  IDWriteTextLayout *layout =
      GetOrCreateTextLayout(text, format, style.fontFamily, style.fontSize,
                            style.align, maxWidth, kUnboundedHeight);
  if (!layout) {
    return -1.0f;
  }
  DWRITE_TEXT_METRICS metrics;
  if (FAILED(layout->GetMetrics(&metrics))) {
    return -1.0f;
  }
  return metrics.height;
}

std::vector<TextCharacterSlot>
TextRenderer::MeasureCharacterSlots(const std::wstring &text,
                                    const TextStyle &style, float maxWidth) {
  std::vector<TextCharacterSlot> slots;
  if (text.empty()) {
    return slots;
  }
  IDWriteTextFormat *format =
      m_fontManager.GetFormat(style.fontFamily, style.fontSize, style.align);
  if (!format) {
    return slots;
  }
  constexpr float kUnboundedHeight = 10000.0f;
  IDWriteTextLayout *layout =
      GetOrCreateTextLayout(text, format, style.fontFamily, style.fontSize,
                            style.align, maxWidth, kUnboundedHeight);
  if (!layout) {
    return slots;
  }
  slots.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    FLOAT ptX = 0.0f;
    FLOAT ptY = 0.0f;
    DWRITE_HIT_TEST_METRICS htm{};
    if (SUCCEEDED(layout->HitTestTextPosition(static_cast<UINT32>(i), FALSE,
                                              &ptX, &ptY, &htm))) {
      slots.push_back({htm.left, htm.width});
    } else {
      slots.push_back({0.0f, 0.0f});
    }
  }
  return slots;
}

void TextRenderer::EvictLayoutCacheIfNeeded() {
  while (m_layoutCache.size() >= kMaxLayoutCacheEntries) {
    auto oldest = m_layoutCache.begin();
    for (auto it = m_layoutCache.begin(); it != m_layoutCache.end(); ++it) {
      if (it->second.lastUsedFrame < oldest->second.lastUsedFrame) {
        oldest = it;
      }
    }
    m_layoutCache.erase(oldest);
  }
}

void TextRenderer::DrawTextCore(const std::wstring &text,
                                const D2D1_RECT_F &rect,
                                const TextStyle &style) {
  if (!m_d2dContext) return;

  float maxWidth = rect.right - rect.left;
  float maxHeight = rect.bottom - rect.top;

  IDWriteTextFormat *format = nullptr;
  IDWriteTextLayout *layout = nullptr;
  TextLayoutEntry *layoutEntry = nullptr;
  if (!text.empty()) {
    format =
        m_fontManager.GetFormat(style.fontFamily, style.fontSize, style.align);
    if (format) {
      layoutEntry = GetOrCreateTextLayoutEntry(text, format, style.fontFamily,
                                               style.fontSize, style.align,
                                               maxWidth, maxHeight);
      layout = layoutEntry ? layoutEntry->layout.Get() : nullptr;
    }
  }

  // 背景描画 (bgColor.w > 0 の場合)
  if (style.bgColor.w > 0.0f) {
    D2D1_RECT_F bgRect = rect;

    if (layout) {
      DWRITE_TEXT_METRICS metrics;
      layout->GetMetrics(&metrics);

      float textW = metrics.width;
      float textH = metrics.height;
      float offsetX = 0.0f;
      if (style.align == TextAlign::Center) {
        offsetX = (maxWidth - textW) * 0.5f;
      } else if (style.align == TextAlign::Right) {
        offsetX = (maxWidth - textW);
      }
      bgRect.left += offsetX;
      bgRect.right = bgRect.left + textW;

      float padding = 8.0f;
      bgRect.left -= padding;
      bgRect.top -= padding * 0.5f;
      bgRect.right += padding;
      bgRect.bottom = bgRect.top + textH + padding;
    }

    // 描画
    if (style.cornerRadius > 0.1f) {
      D2D1_ROUNDED_RECT roundedRect = D2D1::RoundedRect(
          bgRect, style.cornerRadius, style.cornerRadius);

      if (style.useGradient) {
        ComPtr<ID2D1GradientStopCollection> pGradientStops;
        D2D1_GRADIENT_STOP gradientStops[2];
        gradientStops[0].color = {style.bgColor.x, style.bgColor.y, style.bgColor.z, style.bgColor.w};
        gradientStops[0].position = 0.0f;
        gradientStops[1].color = {style.bgGradientEnd.x, style.bgGradientEnd.y, style.bgGradientEnd.z, style.bgGradientEnd.w};
        gradientStops[1].position = 1.0f;

        if (SUCCEEDED(m_d2dContext->CreateGradientStopCollection(
                gradientStops, 2, &pGradientStops))) {
          ComPtr<ID2D1LinearGradientBrush> pLinearGradientBrush;
          if (SUCCEEDED(m_d2dContext->CreateLinearGradientBrush(
                  D2D1::LinearGradientBrushProperties(
                      D2D1::Point2F(bgRect.left, bgRect.top),
                      D2D1::Point2F(bgRect.left, bgRect.bottom)),
                  pGradientStops.Get(), &pLinearGradientBrush))) {
            m_d2dContext->FillRoundedRectangle(roundedRect, pLinearGradientBrush.Get());
          }
        }
      } else {
        ID2D1SolidColorBrush *bgBrush = m_brushCache.GetBrush(style.bgColor);
        if (bgBrush) {
          m_d2dContext->FillRoundedRectangle(roundedRect, bgBrush);
        }
      }

      if (style.borderWidth > 0.0f) {
        ID2D1SolidColorBrush *borderBrush = m_brushCache.GetBrush(style.borderColor);
        if (borderBrush) {
          m_d2dContext->DrawRoundedRectangle(roundedRect, borderBrush, style.borderWidth);
        }
      }
    } else {
      if (style.useGradient) {
          ComPtr<ID2D1GradientStopCollection> pGradientStops;
          D2D1_GRADIENT_STOP gradientStops[2];
          gradientStops[0].color = {style.bgColor.x, style.bgColor.y, style.bgColor.z, style.bgColor.w};
          gradientStops[0].position = 0.0f;
          gradientStops[1].color = {style.bgGradientEnd.x, style.bgGradientEnd.y, style.bgGradientEnd.z, style.bgGradientEnd.w};
          gradientStops[1].position = 1.0f;

          if (SUCCEEDED(m_d2dContext->CreateGradientStopCollection(
                  gradientStops, 2, &pGradientStops))) {
              ComPtr<ID2D1LinearGradientBrush> pLinearGradientBrush;
              if (SUCCEEDED(m_d2dContext->CreateLinearGradientBrush(
                      D2D1::LinearGradientBrushProperties(
                          D2D1::Point2F(bgRect.left, bgRect.top),
                          D2D1::Point2F(bgRect.left, bgRect.bottom)),
                      pGradientStops.Get(), &pLinearGradientBrush))) {
                  m_d2dContext->FillRectangle(bgRect, pLinearGradientBrush.Get());
              }
          }
      } else {
          ID2D1SolidColorBrush *bgBrush = m_brushCache.GetBrush(style.bgColor);
          if (bgBrush) {
              m_d2dContext->FillRectangle(bgRect, bgBrush);
          }
      }

      if (style.borderWidth > 0.0f) {
          ID2D1SolidColorBrush *borderBrush = m_brushCache.GetBrush(style.borderColor);
          if (borderBrush) {
              m_d2dContext->DrawRectangle(bgRect, borderBrush, style.borderWidth);
          }
      }
    }
  }

  if (text.empty()) return;
  if (!format)
    return;

  // 影の描画
  if (style.hasShadow) {
    ID2D1SolidColorBrush *shadowBrush =
        m_brushCache.GetBrush(style.shadowColor);
    if (shadowBrush) {
      if (layout) {
        m_d2dContext->DrawTextLayout(
            D2D1::Point2F(rect.left + style.shadowOffsetX,
                         rect.top + style.shadowOffsetY),
            layout, shadowBrush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
      } else {
        D2D1_RECT_F shadowRect = rect;
        shadowRect.left += style.shadowOffsetX;
        shadowRect.top += style.shadowOffsetY;
        shadowRect.right += style.shadowOffsetX;
        shadowRect.bottom += style.shadowOffsetY;

        m_d2dContext->DrawTextW(text.c_str(), static_cast<UINT32>(text.length()),
                                format, shadowRect, shadowBrush, D2D1_DRAW_TEXT_OPTIONS_NONE);
      }
    }
  }

  // アウトラインの描画: グリフ輪郭を太さ2倍でストロークし、外側半分を縁取りにする。
  // 本体は後から上に塗るので内側半分は隠れる。
  bool outlineDrawn = false;
  if (style.hasOutline && layout && m_d2dFactory && style.outlineWidth > 0.0f) {
    ID2D1SolidColorBrush *outlineBrush =
        m_brushCache.GetBrush(style.outlineColor);
    if (outlineBrush) {
      // 輪郭の作成（グリフごとのパス生成）は重いので、同じ位置なら前回の結果を使う。
      // 作り方は毎回と同じなので、描かれる線は変わらない。
      const uint32_t xBits = FloatBits(rect.left);
      const uint32_t yBits = FloatBits(rect.top);
      ComPtr<ID2D1Geometry> outline;
      bool haveOutline = false;
      if (layoutEntry && layoutEntry->hasOutline &&
          layoutEntry->outlineXBits == xBits &&
          layoutEntry->outlineYBits == yBits) {
        outline = layoutEntry->outline;
        haveOutline = true;
      } else {
        GlyphOutlineCollector collector(m_d2dFactory.Get());
        if (SUCCEEDED(layout->Draw(nullptr, &collector, rect.left, rect.top))) {
          outline = collector.BuildGroup();
          haveOutline = true;
          if (layoutEntry) {
            layoutEntry->outline = outline;
            layoutEntry->outlineXBits = xBits;
            layoutEntry->outlineYBits = yBits;
            layoutEntry->hasOutline = true;
          }
        }
      }
      if (haveOutline) {
        if (!m_outlineStrokeStyle) {
          m_d2dFactory->CreateStrokeStyle(
              D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,
                                          D2D1_CAP_STYLE_ROUND,
                                          D2D1_CAP_STYLE_ROUND,
                                          D2D1_LINE_JOIN_ROUND),
              nullptr, 0, &m_outlineStrokeStyle);
        }
        if (outline) {
          // 本体は DrawTextLayout の CLIP でレイアウト枠に切られる。輪郭も同じ枠
          // （縁取りの太さぶん外側まで）に切らないと、枠からはみ出した折り返し行の
          // 縁取りだけが黒く残る。
          const D2D1_RECT_F clip = D2D1::RectF(
              rect.left - style.outlineWidth, rect.top - style.outlineWidth,
              rect.right + style.outlineWidth, rect.bottom + style.outlineWidth);
          m_d2dContext->PushAxisAlignedClip(clip,
                                            D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
          m_d2dContext->DrawGeometry(outline.Get(), outlineBrush,
                                     style.outlineWidth * 2.0f,
                                     m_outlineStrokeStyle.Get());
          m_d2dContext->PopAxisAlignedClip();
        }
        outlineDrawn = true;
      }
    }
  }

  // フォールバック: レイアウトが無い場合は8方向にずらして描画する簡易実装
  if (style.hasOutline && !outlineDrawn) {
    ID2D1SolidColorBrush *outlineBrush =
        m_brushCache.GetBrush(style.outlineColor);
    if (outlineBrush) {
      float offsets[][2] = {{-style.outlineWidth, 0},
                            {style.outlineWidth, 0},
                            {0, -style.outlineWidth},
                            {0, style.outlineWidth},
                            {-style.outlineWidth, -style.outlineWidth},
                            {style.outlineWidth, -style.outlineWidth},
                            {-style.outlineWidth, style.outlineWidth},
                            {style.outlineWidth, style.outlineWidth}};
      for (auto &offset : offsets) {
        if (layout) {
          m_d2dContext->DrawTextLayout(
              D2D1::Point2F(rect.left + offset[0], rect.top + offset[1]),
              layout, outlineBrush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        } else {
          D2D1_RECT_F outlineRect = rect;
          outlineRect.left += offset[0];
          outlineRect.top += offset[1];
          outlineRect.right += offset[0];
          outlineRect.bottom += offset[1];

          m_d2dContext->DrawTextW(text.c_str(),
                                  static_cast<UINT32>(text.length()), format,
                                  outlineRect, outlineBrush, D2D1_DRAW_TEXT_OPTIONS_NONE);
        }
      }
    }
  }

  // 本体描画
  ID2D1SolidColorBrush *brush = m_brushCache.GetBrush(style.color);
  if (brush) {
    if (layout) {
      m_d2dContext->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout,
                                   brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    } else {
      m_d2dContext->DrawTextW(text.c_str(), static_cast<UINT32>(text.length()),
                              format, rect, brush, D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
  }
}

TextRenderer::TextBlockResult
TextRenderer::DrawTextBlock(const std::wstring &text, const D2D1_RECT_F &rect,
                            const TextStyle &style,
                            const TextBlockOptions &options) {
  TextBlockResult result;
  if (!m_d2dContext || !m_dwriteFactory || text.empty()) return result;
  IDWriteTextFormat *format =
      m_fontManager.GetFormat(style.fontFamily, style.fontSize, style.align);
  if (!format) return result;

  const float maxWidth = (std::max)(1.0f, rect.right - rect.left);

  // 同じ文・同じ指定なら、組んだ TextLayout を使い回す（毎フレーム作り直さない）
  std::wstring key = text;
  key.push_back(L'\x1');
  key += std::to_wstring(style.fontSize);
  key.push_back(L'|');
  key += std::to_wstring(maxWidth);
  key.push_back(L'|');
  key += std::to_wstring(options.lineHeight);
  key.push_back(L'|');
  key += std::to_wstring(options.boldStart);
  key.push_back(L'|');
  key += std::to_wstring(options.boldLength);
  key.push_back(L'|');
  key += std::to_wstring(static_cast<int>(style.align));
  key.push_back(options.singleLineEllipsis ? L'E' : L'W');
  key += std::wstring(style.fontFamily.begin(), style.fontFamily.end());

  float baseline = 0.0f;
  ComPtr<IDWriteTextLayout> layout;
  if (auto it = m_blockLayoutCache.find(key); it != m_blockLayoutCache.end()) {
    layout = it->second.layout;
    baseline = it->second.baseline;
    result.width = it->second.width;
    result.height = it->second.height;
    result.lineCount = it->second.lineCount;
  } else {
    if (FAILED(m_dwriteFactory->CreateTextLayout(
            text.c_str(), static_cast<UINT32>(text.length()), format, maxWidth,
            10000.0f, &layout))) {
      return result;
    }
    if (options.boldLength > 0) {
      layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD,
                            DWRITE_TEXT_RANGE{options.boldStart, options.boldLength});
    }
    if (options.singleLineEllipsis) {
      layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
      ComPtr<IDWriteInlineObject> sign;
      if (SUCCEEDED(m_dwriteFactory->CreateEllipsisTrimmingSign(layout.Get(), &sign))) {
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        layout->SetTrimming(&trimming, sign.Get());
      }
    }

    // 1 行目の標準の高さとベースラインを測り、CSS の line-height と同じ「行の中央」に揃える
    {
      UINT32 count = 0;
      layout->GetLineMetrics(nullptr, 0, &count);
      if (count > 0) {
        std::vector<DWRITE_LINE_METRICS> lines(count);
        if (SUCCEEDED(layout->GetLineMetrics(lines.data(), count, &count)) && count > 0) {
          baseline = lines[0].baseline;
          if (options.lineHeight > 0.0f) {
            baseline += (options.lineHeight - lines[0].height) * 0.5f;
          }
        }
      }
    }
    if (options.lineHeight > 0.0f) {
      layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, options.lineHeight,
                             baseline);
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    result.width = metrics.widthIncludingTrailingWhitespace;
    result.height = metrics.height;
    result.lineCount = metrics.lineCount;

    // 変わり続ける文字列で際限なく増えないよう上限を設ける
    constexpr size_t kMaxBlockLayouts = 512;
    if (m_blockLayoutCache.size() >= kMaxBlockLayouts) m_blockLayoutCache.clear();
    m_blockLayoutCache[key] = {layout, baseline, result.width, result.height, result.lineCount};
  }
  if (options.measureOnly) return result;

  ID2D1SolidColorBrush *brush = m_brushCache.GetBrush(style.color);
  if (!brush) return result;
  const float y = options.anchorBaseline ? rect.top - baseline : rect.top;
  m_d2dContext->DrawTextLayout(D2D1::Point2F(rect.left, y), layout.Get(), brush,
                               D2D1_DRAW_TEXT_OPTIONS_NONE);
  return result;
}

void TextRenderer::RenderText(const std::wstring &text, float x, float y,
                              const TextStyle &style) {
  D2D1_RECT_F rect = D2D1::RectF(x, y, m_width, m_height);
  RenderText(text, rect, style);
}


} // namespace graphics

