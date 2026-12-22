#pragma once
/**
 * @file TextRenderer.h
 * @brief Direct2D 1.1/DirectWrite を使用した高品質テキスト描画
*/

#include "../core/Logger.h"
#include "../core/ScreenConstants.h"
#include "BrushCache.h"
#include "FontManager.h"
#include "TextStyle.h"
#include "UiPerspective.h"
#include <DirectXMath.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dwrite.h>
#include <dxgi.h>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <wincodec.h> // WIC
#include <wrl/client.h>

namespace graphics {

using Microsoft::WRL::ComPtr;

/** @brief レイアウト内の文字単位の水平位置と幅 */
struct TextCharacterSlot {
  float left = 0.0f;
  float width = 0.0f;
};

/**
 * @brief テキスト描画クラス（D2D1.1 API使用）
 * @details Direct2D 1.1/DirectWrite の初期化・管理・描画 API を提供
 */
class TextRenderer {
public:
  TextRenderer() = default;
  ~TextRenderer() { Shutdown(); }

  // コピー禁止
  TextRenderer(const TextRenderer &) = delete;
  TextRenderer &operator=(const TextRenderer &) = delete;

  /**
   * @brief 初期化
   * @param swapChain D3D11 のスワップチェーン（バックバッファ取得用）
   * @return 成功なら true
   */
  bool Initialize(IDXGISwapChain *swapChain);

  /** @brief 終了処理 */
  void Shutdown();

  /**
   * @brief フォントをロード
   * @param fontName 登録名
   * @param filePath フォントファイルパス
   * @return 成功なら true
   */
  bool LoadFont(const std::string &fontName, const std::string &filePath) {
    return m_fontManager.LoadFont(fontName, filePath);
  }

  /** @brief 描画セッション開始 */
  void BeginDraw();

  /** @brief 描画セッション終了 */
  void EndDraw();

  /** @brief 矩形を塗りつぶし */
  void FillRect(const D2D1_RECT_F &rect, const DirectX::XMFLOAT4 &color);

  /**
   * @brief 仮想解像度基準のレターボックス変換を無視し、物理画面全体を塗りつぶす。
   * @details 画面フェードや暗転オーバーレイなど「アスペクト比に関わらず必ず
   *          画面の隅々まで覆いたい」描画専用。通常のUI要素は歪み防止のため
   *          仮想解像度でレターボックスされるが、これらは意図的にそれを迂回する。
   */
  void FillFullScreenRect(const DirectX::XMFLOAT4 &color);

  /**
   * @brief 傾けて描く UI のまとまりを登録します（id は 1 以上）。
   * @details UIText / UIButton の perspectiveGroup に同じ id を入れると、
   *          そのまとまりはこの設定で傾いて描かれ、当たり判定も傾きに合う。
   */
  void SetPerspectiveGroup(int id, const UiPerspective &group) {
    m_perspectiveGroups[id] = group;
  }
  /** @brief 登録を消します（そのまとまりは傾けずに描かれる）。 */
  void ClearPerspectiveGroup(int id) { m_perspectiveGroups.erase(id); }
  /** @brief 登録された設定を返します。無ければ nullptr。 */
  const UiPerspective *FindPerspectiveGroup(int id) const {
    const auto it = m_perspectiveGroups.find(id);
    return it == m_perspectiveGroups.end() ? nullptr : &it->second;
  }
  /**
   * @brief まとまりの描画を始めます。以後の描画はオフスクリーンへ入る。
   * @return 始められなかったとき false（そのまま画面へ描けばよい）。
   */
  bool BeginPerspectiveGroup(int id);
  /** @brief オフスクリーンを傾けて画面へ貼り、描画先を戻します。 */
  void EndPerspectiveGroup();

  /** @brief 角丸矩形を塗りつぶし */
  void FillRoundedRect(const D2D1_RECT_F &rect, float radius,
                       const DirectX::XMFLOAT4 &color);

  /** @brief 角丸矩形の枠線を描画 */
  void DrawRoundedRect(const D2D1_RECT_F &rect, float radius,
                       const DirectX::XMFLOAT4 &color, float width);

  /**
   * @brief 凸・凹を問わない閉じた多角形を塗りつぶします。
   * @param points 頂点配列です（仮想解像度）。3点未満の場合は何も描画しません。
   * @param count 頂点数です。
   * @param color 塗り色です。
   */
  void FillPolygon(const D2D1_POINT_2F *points, UINT32 count,
                   const DirectX::XMFLOAT4 &color);

  /** @brief 画像をロード（キャッシュ機能付き） */
  bool LoadBitmapFromFile(const std::string &filePath);

  /** @brief 画像を描画 */
  void RenderImage(const std::string &filePath, const D2D1_RECT_F &destRect,
                   float alpha = 1.0f, float rotation = 0.0f,
                   bool grayscaleTint = false,
                   const DirectX::XMFLOAT4 &tintColor =
                       {1.0f, 1.0f, 1.0f, 1.0f});

  /** @brief 画像を描画 (Raw SRV) */
  void RenderImage(ID3D11ShaderResourceView *srv, const D2D1_RECT_F &destRect,
                   float alpha = 1.0f, float rotation = 0.0f,
                   bool grayscaleTint = false,
                   const DirectX::XMFLOAT4 &tintColor =
                       {1.0f, 1.0f, 1.0f, 1.0f});

  /** @brief テキスト描画（詳細スタイル指定・直接描画パス） */
  void RenderText(const std::wstring &text, const D2D1_RECT_F &rect,
                  const TextStyle &style);

  /** @brief テキスト描画（簡易版） */
  void RenderText(const std::wstring &text, float x, float y,
                  const TextStyle &style);

  /**
   * @brief テキスト描画（ラスタキャッシュパス）
   * @details 安定している（毎フレーム内容が変わらない）UIテキスト向け。
   *          初回はオフスクリーンビットマップへ一度だけ本描画（影/8方向アウトライン/
   *          本体/背景）を行い、以降は同一内容・同一スタイル・同一レイアウトサイズ
   *          であればDrawBitmap一発で合成する。位置(x,y)はキャッシュ識別に含めない。
   */
  void RenderTextCached(const std::wstring &text, const D2D1_RECT_F &rect,
                        const TextStyle &style);

  /**
   * @brief 指定幅で折り返したときのテキストの描画高さを測ります。
   * @param text 測定するテキストです。
   * @param style フォント・サイズ・揃えを参照するスタイルです。
   * @param maxWidth 折り返し幅です（仮想解像度）。
   * @return 描画高さです。測定できない場合は負値を返します。
   */
  float MeasureTextHeight(const std::wstring &text, const TextStyle &style,
                          float maxWidth);

  /**
   * @brief 各文字のレイアウト内水平位置と幅を計測します。
   * @param text 測定するテキストです。
   * @param style フォント・サイズ・揃えを参照するスタイルです。
   * @param maxWidth レイアウト幅です（仮想解像度）。
   * @return 文字ごとの位置情報です。
   */
  std::vector<TextCharacterSlot> MeasureCharacterSlots(const std::wstring &text,
                                                       const TextStyle &style,
                                                       float maxWidth);

  /** @brief DrawTextBlock の細かい指定 */
  struct TextBlockOptions {
    float lineHeight = 0.0f;     ///< 行の高さ（0 = フォントの標準。CSS の line-height と同じく行の中央に文字を置く）
    UINT32 boldStart = 0;        ///< 太字にする範囲の先頭（文字位置）
    UINT32 boldLength = 0;       ///< 太字にする文字数（0 = 太字なし）
    bool singleLineEllipsis = false; ///< 折り返さず、幅を超えたら末尾を … にする
    bool anchorBaseline = false; ///< true なら rect.top を 1 行目のベースラインの位置として置く
    bool measureOnly = false;    ///< true なら測るだけで描かない
  };
  /** @brief DrawTextBlock の結果（仮想解像度の寸法） */
  struct TextBlockResult {
    float width = 0.0f;
    float height = 0.0f;
    UINT32 lineCount = 0;
  };
  /**
   * @brief 行の高さ・一部太字・省略記号を指定できる文字描画（UICustomDraw などから使う）。
   * @details 折り返し幅は rect の幅。位置は rect の左上（anchorBaseline のときは 1 行目のベースライン）。
   *          現在の変換（傾けるまとまりの中なら、その面）に従って描く。
   */
  TextBlockResult DrawTextBlock(const std::wstring &text, const D2D1_RECT_F &rect,
                                const TextStyle &style,
                                const TextBlockOptions &options);
  /** @brief 細かい指定なしで描画する（既定引数の {} は Clang でエラーになるため多重定義にしている） */
  TextBlockResult DrawTextBlock(const std::wstring &text, const D2D1_RECT_F &rect,
                                const TextStyle &style) {
    return DrawTextBlock(text, rect, style, TextBlockOptions{});
  }

  /**
   * @brief デバイス依存のリソース（ブラシ・レイヤー用の図形など）を作り置く側が、作り直しの要否を調べる番号。
   * @details Shutdown のたびに増える。値が変わっていたら、作り置いたものを捨てて作り直す。
   */
  uint32_t ResourceGeneration() const { return m_resourceGeneration; }

  /** @brief 自由な描画用: D2D の描画コンテキスト（BeginDraw の間だけ使う） */
  ID2D1DeviceContext *GetD2DContext() const { return m_d2dContext.Get(); }
  /** @brief 自由な描画用: D2D ファクトリ（ジオメトリ作成） */
  ID2D1Factory1 *GetD2DFactory() const { return m_d2dFactory.Get(); }
  /** @brief 自由な描画用: 色のブラシ（キャッシュ付き。呼び出し側で解放しない） */
  ID2D1SolidColorBrush *GetSolidBrush(const D2D1_COLOR_F &color) {
    return m_brushCache.GetBrush(color);
  }

  /** @brief 画面サイズ取得 */
  float GetWidth() const { return core::kVirtualScreenWidth; }
  float GetHeight() const { return core::kVirtualScreenHeight; }

  /**
   * @brief ウィンドウ/スワップチェーンのリサイズ直前に呼ぶ。
   *        バックバッファを参照しているD2Dターゲットを解放する
   *        （解放しないとID3D11DXGISwapChain::ResizeBuffersが失敗する）。
   */
  void ReleaseTargetForResize();

  /**
   * @brief GraphicsDevice::Resize() でスワップチェーンの再生成が終わった後に呼ぶ。
   *        新しいバックバッファからD2Dターゲットを作り直す。
   * @return 成功なら true
   */
  bool RecreateTargetAfterResize();

  /** @brief 有効かどうか */
  bool IsValid() const { return m_d2dContext != nullptr; }
  void RenderButtonFire(const D2D1_RECT_F &rect, float time);

private:
  /** @brief バックバッファを D2D ターゲットとして設定 */
  HRESULT CreateTargetBitmap(IDXGISwapChain *swapChain);
  void DrawImageBitmap(ID2D1Bitmap1 *bitmap, const D2D1_RECT_F &destRect,
                       float alpha, float rotation, bool grayscaleTint,
                       const DirectX::XMFLOAT4 &tintColor);

  /**
   * @brief 仮想解像度(core::kVirtualScreenWidth x core::kVirtualScreenHeight)から実バックバッファへの変換行列。
   * @details 縦横independentに引き伸ばすとアスペクト比が16:9からずれる解像度で
   *          UIが歪むため、縦横同一倍率（アスペクト比維持）でスケールし、
   *          余った領域は中央寄せ（レターボックス/ピラーボックス）で吸収する。
   */
  D2D1::Matrix3x2F ComputeVirtualToScreenTransform() const;

  /** @brief 上記と同じ倍率（スカラー値のみ） */
  float ComputeUniformScale() const;

  /**
   * @brief 背景/影/アウトライン/本体を描画する共通コア処理
   * @details RenderText と RenderTextCached のオフスクリーン生成の両方から呼ばれる。
   */
  void DrawTextCore(const std::wstring &text, const D2D1_RECT_F &rect,
                    const TextStyle &style);

  /** @brief IDWriteTextLayout をキャッシュ経由で取得（なければ作成） */
  IDWriteTextLayout *GetOrCreateTextLayout(const std::wstring &text,
                                           IDWriteTextFormat *format,
                                           const std::string &fontFamily,
                                           float fontSize, TextAlign align,
                                           float maxWidth, float maxHeight);

  ComPtr<IDXGISwapChain> m_swapChain;

  // 傾けて描く UI のまとまり
  std::unordered_map<int, UiPerspective> m_perspectiveGroups;
  ComPtr<ID2D1Bitmap1> m_groupBitmap;   ///< まとまりを描くオフスクリーン（使い回す）
  ComPtr<ID2D1Image> m_groupPrevTarget;
  D2D1_MATRIX_3X2_F m_groupPrevTransform = D2D1::Matrix3x2F::Identity();
  D2D1_TEXT_ANTIALIAS_MODE m_groupPrevAA = D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE;
  int m_activeGroupId = 0;  ///< 描いている最中のまとまりの id（0 なら無し。登録の入れ替えに耐えるよう、要素へのポインタは持たない）

  // D2D 1.1 オブジェクト
  ComPtr<ID2D1Factory1> m_d2dFactory;
  ComPtr<ID2D1DeviceContext> m_d2dContext;
  ComPtr<ID2D1Bitmap1> m_buttonFireBitmap;
  float m_buttonFireTime = -1.0f;
  ComPtr<ID2D1Effect> m_imageColorMatrixEffect;
  ComPtr<IDWriteFactory> m_dwriteFactory;
  ComPtr<IWICImagingFactory> m_wicFactory; // WIC
  ComPtr<ID2D1StrokeStyle> m_outlineStrokeStyle; ///< 文字縁取り用（丸結合）

  // 画像キャッシュ
  std::map<std::string, ComPtr<ID2D1Bitmap1>> m_bitmapCache;

  /**
   * @brief SRVラップ用D2Dビットマップのキャッシュエントリ
   * @details キーのID3D11Resource*が指すリソースをComPtrで保持し続けることで、
   *          解放済みアドレスが別リソースに再利用されてキーが衝突する事態を防ぐ。
   */
  struct SrvBitmapCacheEntry {
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID2D1Bitmap1> bitmap;
  };
  std::unordered_map<ID3D11Resource *, SrvBitmapCacheEntry> m_srvBitmapCache;

  /**
   * @brief 灰色化＋色付けした画像のキャッシュエントリ
   * @details ミニマップのホール目印のように同じ画像を同じ色で何百個も描くとき、
   *          毎回 D2D エフェクトを通すと元画像の全画素を個数分処理して非常に重い。
   *          色ごとに一度だけ小さく変換して保存し、以降は普通の画像として描く。
   */
  struct TintedBitmapCacheEntry {
    ComPtr<ID2D1Bitmap1> source; ///< キーのアドレスが再利用されないよう元画像を保持する
    ComPtr<ID2D1Bitmap1> tinted;
  };
  struct TintedBitmapKey {
    ID2D1Bitmap1 *source = nullptr;
    uint32_t tintRgba = 0;
    bool operator==(const TintedBitmapKey &o) const {
      return source == o.source && tintRgba == o.tintRgba;
    }
  };
  struct TintedBitmapKeyHash {
    size_t operator()(const TintedBitmapKey &k) const {
      return std::hash<const void *>()(k.source) ^ (static_cast<size_t>(k.tintRgba) * 0x9E3779B97F4A7C15ull);
    }
  };
  std::unordered_map<TintedBitmapKey, TintedBitmapCacheEntry, TintedBitmapKeyHash> m_tintedBitmapCache;

  /** @brief 灰色化＋色付け済みの画像を返します（なければ作って保存）。失敗時は nullptr。 */
  ID2D1Bitmap1 *GetOrCreateTintedBitmap(ID2D1Bitmap1 *bitmap,
                                        const DirectX::XMFLOAT4 &tintColor);

  // サブシステム
  FontManager m_fontManager;
  BrushCache m_brushCache;

  /**
   * @brief IDWriteTextLayoutキャッシュのキー
   * @details text/フォントファミリー/正確なfloatフォントサイズ/アラインメント/
   *          レイアウト幅・高さの完全一致で識別する。
   */
  struct TextLayoutKey {
    std::wstring text;
    std::string fontFamily;
    uint32_t fontSizeBits = 0;
    TextAlign align = TextAlign::Left;
    uint32_t widthBits = 0;
    uint32_t heightBits = 0;

    bool operator==(const TextLayoutKey &o) const {
      return fontSizeBits == o.fontSizeBits && widthBits == o.widthBits &&
             heightBits == o.heightBits && align == o.align &&
             fontFamily == o.fontFamily && text == o.text;
    }
  };
  struct TextLayoutKeyHash {
    size_t operator()(const TextLayoutKey &k) const {
      size_t h = std::hash<std::wstring>{}(k.text);
      h = h * 31 + std::hash<std::string>{}(k.fontFamily);
      h = h * 31 + k.fontSizeBits;
      h = h * 31 + static_cast<size_t>(k.align);
      h = h * 31 + k.widthBits;
      h = h * 31 + k.heightBits;
      return h;
    }
  };
  struct TextLayoutEntry {
    ComPtr<IDWriteTextLayout> layout;
    uint64_t lastUsedFrame = 0;
    // 縁取り用のグリフ輪郭。描いた位置（左上）が同じなら作り直さずに使う。
    ComPtr<ID2D1Geometry> outline;
    uint32_t outlineXBits = 0;
    uint32_t outlineYBits = 0;
    bool hasOutline = false;
  };
  /** @brief キャッシュの項目ごと取得（なければ作成）。失敗時は nullptr */
  TextLayoutEntry *GetOrCreateTextLayoutEntry(const std::wstring &text,
                                              IDWriteTextFormat *format,
                                              const std::string &fontFamily,
                                              float fontSize, TextAlign align,
                                              float maxWidth, float maxHeight);
  std::unordered_map<TextLayoutKey, TextLayoutEntry, TextLayoutKeyHash>
      m_layoutCache;
  static constexpr size_t kMaxLayoutCacheEntries = 512;

  /**
   * @brief 安定テキストのラスタ（ビットマップ）キャッシュのキー
   * @details テキスト内容 + 描画に関わる全スタイルフィールド + レイアウト
   *          幅・高さで識別する。位置(x, y)は含めない。
   */
  struct RasterCacheKey {
    std::wstring text;
    TextStyle style;
    uint32_t widthBits = 0;
    uint32_t heightBits = 0;

    bool operator==(const RasterCacheKey &o) const {
      return widthBits == o.widthBits && heightBits == o.heightBits &&
             text == o.text && style == o.style;
    }
  };
  struct RasterCacheKeyHash {
    size_t operator()(const RasterCacheKey &k) const;
  };
  struct RasterCacheEntry {
    ComPtr<ID2D1Bitmap1> bitmap;
    // ビットマップが覆う範囲。描画先の rect 左上からの位置と大きさ（仮想座標系）。
    // 文字や背景が実際に描かれる範囲だけに切り詰めてある。
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float coverWidth = 0.0f;
    float coverHeight = 0.0f;
    size_t approxBytes = 0;
    uint64_t lastUsedFrame = 0;
  };
  std::unordered_map<RasterCacheKey, RasterCacheEntry, RasterCacheKeyHash>
      m_rasterCache;
  static constexpr size_t kMaxRasterCacheEntries = 160;
  static constexpr size_t kMaxRasterCacheBytes = 24u * 1024u * 1024u;
  size_t m_rasterCacheBytes = 0;
  uint32_t m_resourceGeneration = 0;
  /// DrawTextBlock が組んだ TextLayout の作り置き（同じ文・同じ指定なら使い回す）
  struct BlockLayoutEntry {
    ComPtr<IDWriteTextLayout> layout;
    float baseline = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    UINT32 lineCount = 0;
  };
  std::unordered_map<std::wstring, BlockLayoutEntry> m_blockLayoutCache;

  uint64_t m_frameCounter = 0;

  /** @brief レイアウトキャッシュのエントリ上限超過時に古いエントリを破棄します。 */
  void EvictLayoutCacheIfNeeded();
  /**
   * @brief エントリ数上限、および (現在バイト数 + 挿入予定バイト数) が上限を
   *        超えないようになるまで、最古のエントリから追い出す。
   */
  void EvictRasterCacheIfNeeded(size_t incomingBytes);


  float m_width = 0.0f;
  float m_height = 0.0f;
  int m_drawRefCount = 0;
};

} // namespace graphics
