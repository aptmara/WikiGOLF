/**
 * @file TitleArticleTextureBuilder.cpp
 * @brief 記事と検索欄のテクスチャを描画し、リンクと入力文字列の位置を記録する。
 */

#include "TitleArticleTextureBuilder.h"
#include "../../../core/GameContext.h"
#include "../../../core/Logger.h"
#include "../../../graphics/GraphicsDevice.h"
#include <algorithm>
#include <cmath>
#include <d2d1_1.h>
#include <dwrite.h>
#include <string>
#include <vector>
#include <wincodec.h>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace game::scenes::title_cinematic {
namespace {

constexpr UINT kPageWidth = 1024;
constexpr UINT kPageHeight = 1280;

Microsoft::WRL::ComPtr<ID2D1Bitmap>
LoadWicBitmap(ID2D1DeviceContext *d2dContext, const wchar_t *path) {
  Microsoft::WRL::ComPtr<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                              CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
    return {};
  }
  Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
  if (FAILED(wic->CreateDecoderFromFilename(
          path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder))) {
    return {};
  }
  Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
  if (FAILED(decoder->GetFrame(0, &frame))) {
    return {};
  }
  Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
  if (FAILED(wic->CreateFormatConverter(&converter)) ||
      FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                   WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom))) {
    return {};
  }
  Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
  d2dContext->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &bitmap);
  return bitmap;
}

Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
PromoteToMippedSrv(ID3D11Device *device, ID3D11DeviceContext *context,
                   ID3D11Texture2D *renderTex, UINT width, UINT height,
                   bool compact) {
  D3D11_TEXTURE2D_DESC mipDesc = {};
  mipDesc.Width = width;
  mipDesc.Height = height;
  mipDesc.MipLevels = 0;
  mipDesc.ArraySize = 1;
  mipDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  mipDesc.SampleDesc.Count = 1;
  mipDesc.Usage = D3D11_USAGE_DEFAULT;
  mipDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  mipDesc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

  Microsoft::WRL::ComPtr<ID3D11Texture2D> mippedTex;
  if (FAILED(device->CreateTexture2D(&mipDesc, nullptr, &mippedTex))) {
    return {};
  }
  context->CopySubresourceRegion(mippedTex.Get(), 0, 0, 0, 0, renderTex, 0,
                                 nullptr);

  D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
  srvDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
  srvDesc.Texture2D.MipLevels = UINT(-1);
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
  if (FAILED(device->CreateShaderResourceView(mippedTex.Get(), &srvDesc, &srv))) {
    return {};
  }
  context->GenerateMips(srv.Get());
  if (compact) {
    D3D11_TEXTURE2D_DESC smallDesc = mipDesc;
    smallDesc.Width = width / 4;
    smallDesc.Height = height / 4;
    smallDesc.MipLevels = 1;
    smallDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    smallDesc.MiscFlags = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> smallTex;
    if (FAILED(device->CreateTexture2D(&smallDesc, nullptr, &smallTex))) {
      return {};
    }
    context->CopySubresourceRegion(smallTex.Get(), 0, 0, 0, 0, mippedTex.Get(),
                                   2, nullptr);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> smallSrv;
    if (FAILED(device->CreateShaderResourceView(smallTex.Get(), nullptr, &smallSrv))) {
      return {};
    }
    return smallSrv;
  }
  return srv;
}

void DrawAbstractBars(ID2D1DeviceContext *d2d, ID2D1SolidColorBrush *brush,
                      float left, float top, float maxWidth, int rows) {
  brush->SetColor(D2D1::ColorF(0.76f, 0.80f, 0.85f, 0.72f));
  const float widths[] = {1.0f, 0.88f, 0.94f, 0.72f, 0.84f, 0.64f};
  for (int i = 0; i < rows; ++i) {
    const float w = maxWidth * widths[i % 6];
    const float y = top + i * 34.0f;
    d2d->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(left, y, left + w, y + 14.0f), 7.0f, 7.0f),
        brush);
  }
}

void DrawCornerOrnaments(ID2D1DeviceContext *d2d, ID2D1SolidColorBrush *brush) {
  const float x0 = 44.0f;
  const float y0 = 42.0f;
  const float x1 = 980.0f;
  const float y1 = 1238.0f;
  const float arm = 36.0f;
  const float inOff = 9.0f;
  const float inArm = 22.0f;

  struct CornerSign {
    float x;
    float y;
    float sx;
    float sy;
  };
  const CornerSign corners[4] = {
      {x0, y0, 1.0f, 1.0f},
      {x1, y0, -1.0f, 1.0f},
      {x0, y1, 1.0f, -1.0f},
      {x1, y1, -1.0f, -1.0f},
  };
  for (const auto &c : corners) {
    brush->SetColor(D2D1::ColorF(0.84f, 0.70f, 0.24f, 0.88f));
    d2d->DrawLine(D2D1::Point2F(c.x, c.y),
                  D2D1::Point2F(c.x + c.sx * arm, c.y), brush, 3.0f);
    d2d->DrawLine(D2D1::Point2F(c.x, c.y),
                  D2D1::Point2F(c.x, c.y + c.sy * arm), brush, 3.0f);

    brush->SetColor(D2D1::ColorF(0.88f, 0.75f, 0.30f, 0.62f));
    const float ix = c.x + c.sx * inOff;
    const float iy = c.y + c.sy * inOff;
    d2d->DrawLine(D2D1::Point2F(ix, iy),
                  D2D1::Point2F(ix + c.sx * inArm, iy), brush, 1.5f);
    d2d->DrawLine(D2D1::Point2F(ix, iy),
                  D2D1::Point2F(ix, iy + c.sy * inArm), brush, 1.5f);
  }
}

void DrawSportsArtwork(ID2D1DeviceContext *d2d, ID2D1SolidColorBrush *brush) {
  const D2D1_RECT_F card = D2D1::RectF(476.0f, 296.0f, 948.0f, 694.0f);
  brush->SetColor(D2D1::ColorF(0.91f, 0.96f, 1.00f, 1.0f));
  d2d->FillRoundedRectangle(D2D1::RoundedRect(card, 22.0f, 22.0f), brush);

  brush->SetColor(D2D1::ColorF(0.82f, 0.92f, 0.99f, 0.85f));
  d2d->FillRoundedRectangle(
      D2D1::RoundedRect(D2D1::RectF(484.0f, 304.0f, 940.0f, 410.0f), 16.0f,
                        16.0f),
      brush);

  const D2D1_POINT_2F center = D2D1::Point2F(704.0f, 520.0f);
  brush->SetColor(D2D1::ColorF(0.68f, 0.78f, 0.89f, 0.55f));
  d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(704.0f, 492.0f), 214.0f, 146.0f),
                   brush, 5.0f);
  d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(704.0f, 492.0f), 198.0f, 134.0f),
                   brush, 3.0f);

  brush->SetColor(D2D1::ColorF(0.58f, 0.76f, 0.94f, 1.0f));
  d2d->DrawRoundedRectangle(D2D1::RoundedRect(card, 22.0f, 22.0f), brush, 3.0f);

  brush->SetColor(D2D1::ColorF(0.84f, 0.42f, 0.24f, 0.88f));
  d2d->FillEllipse(D2D1::Ellipse(center, 182.0f, 122.0f), brush);
  brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.99f, 0.90f));
  d2d->DrawEllipse(D2D1::Ellipse(center, 182.0f, 122.0f), brush, 4.0f);
  d2d->DrawEllipse(D2D1::Ellipse(center, 162.0f, 106.0f), brush, 2.5f);
  d2d->DrawEllipse(D2D1::Ellipse(center, 142.0f, 90.0f), brush, 2.5f);

  brush->SetColor(D2D1::ColorF(0.16f, 0.60f, 0.34f, 0.96f));
  d2d->FillEllipse(D2D1::Ellipse(center, 124.0f, 74.0f), brush);
  brush->SetColor(D2D1::ColorF(0.22f, 0.68f, 0.40f, 0.55f));
  d2d->FillRectangle(D2D1::RectF(614.0f, 468.0f, 654.0f, 572.0f), brush);
  d2d->FillRectangle(D2D1::RectF(704.0f, 464.0f, 744.0f, 576.0f), brush);

  brush->SetColor(D2D1::ColorF(0.98f, 0.99f, 1.0f, 0.90f));
  d2d->DrawEllipse(D2D1::Ellipse(center, 124.0f, 74.0f), brush, 4.0f);
  d2d->DrawLine(D2D1::Point2F(704.0f, 446.0f), D2D1::Point2F(704.0f, 594.0f),
                brush, 2.0f);

  brush->SetColor(D2D1::ColorF(0.96f, 0.97f, 0.98f, 0.92f));
  d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(786.0f, 526.0f), 11.0f, 6.0f),
                   brush);
  brush->SetColor(D2D1::ColorF(0.14f, 0.22f, 0.16f, 0.95f));
  d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(786.0f, 526.0f), 7.0f, 3.8f),
                   brush);

  brush->SetColor(D2D1::ColorF(0.24f, 0.28f, 0.34f, 1.0f));
  d2d->DrawLine(D2D1::Point2F(786.0f, 526.0f), D2D1::Point2F(786.0f, 430.0f),
                brush, 5.0f);
  brush->SetColor(D2D1::ColorF(0.92f, 0.26f, 0.18f, 1.0f));
  d2d->FillRectangle(D2D1::RectF(788.0f, 432.0f, 832.0f, 462.0f), brush);

  D2D1_POINT_2F prevPt = D2D1::Point2F(528.0f, 616.0f);
  for (int s = 1; s <= 14; ++s) {
    const float u = static_cast<float>(s) / 14.0f;
    const float x = 528.0f + (786.0f - 528.0f) * u;
    const float y = 616.0f + (524.0f - 616.0f) * u -
                    std::sin(u * 3.14159265f) * 155.0f;
    const D2D1_POINT_2F nextPt = D2D1::Point2F(x, y);
    brush->SetColor(D2D1::ColorF(0.96f, 0.78f, 0.22f, 0.95f));
    d2d->DrawLine(prevPt, nextPt, brush, 7.0f);
    if (s % 3 == 0 && s < 14) {
      brush->SetColor(D2D1::ColorF(1.0f, 0.96f, 0.76f, 0.90f));
      d2d->FillEllipse(D2D1::Ellipse(nextPt, 6.0f, 6.0f), brush);
    }
    prevPt = nextPt;
  }

  const D2D1_POINT_2F peak = D2D1::Point2F(657.0f, 415.0f);
  brush->SetColor(D2D1::ColorF(0.98f, 0.86f, 0.34f, 0.35f));
  d2d->FillEllipse(D2D1::Ellipse(peak, 28.0f, 28.0f), brush);
  brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f));
  d2d->FillEllipse(D2D1::Ellipse(peak, 13.0f, 13.0f), brush);

  const D2D1_POINT_2F starCenter = D2D1::Point2F(888.0f, 354.0f);
  brush->SetColor(D2D1::ColorF(0.94f, 0.74f, 0.18f, 0.92f));
  d2d->DrawLine(D2D1::Point2F(starCenter.x - 26.0f, starCenter.y),
                D2D1::Point2F(starCenter.x + 26.0f, starCenter.y), brush, 5.0f);
  d2d->DrawLine(D2D1::Point2F(starCenter.x, starCenter.y - 26.0f),
                D2D1::Point2F(starCenter.x, starCenter.y + 26.0f), brush, 5.0f);
  brush->SetColor(D2D1::ColorF(0.98f, 0.86f, 0.38f, 0.75f));
  d2d->DrawLine(D2D1::Point2F(starCenter.x - 14.0f, starCenter.y - 14.0f),
                D2D1::Point2F(starCenter.x + 14.0f, starCenter.y + 14.0f), brush,
                3.0f);
  d2d->DrawLine(D2D1::Point2F(starCenter.x - 14.0f, starCenter.y + 14.0f),
                D2D1::Point2F(starCenter.x + 14.0f, starCenter.y - 14.0f), brush,
                3.0f);
  brush->SetColor(D2D1::ColorF(1.0f, 0.96f, 0.72f, 1.0f));
  d2d->FillEllipse(D2D1::Ellipse(starCenter, 9.0f, 9.0f), brush);
}

void DrawOlympicArtwork(ID2D1DeviceContext *d2d, ID2D1SolidColorBrush *brush) {
  const D2D1_RECT_F card = D2D1::RectF(470.0f, 290.0f, 944.0f, 700.0f);
  brush->SetColor(D2D1::ColorF(0.98f, 0.97f, 0.92f, 1.0f));
  d2d->FillRoundedRectangle(D2D1::RoundedRect(card, 22.0f, 22.0f), brush);

  brush->SetColor(D2D1::ColorF(0.95f, 0.90f, 0.74f, 0.42f));
  d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(707.0f, 476.0f), 178.0f, 146.0f),
                   brush);

  brush->SetColor(D2D1::ColorF(0.84f, 0.72f, 0.30f, 1.0f));
  d2d->DrawRoundedRectangle(D2D1::RoundedRect(card, 22.0f, 22.0f), brush, 3.5f);

  const float r = 56.0f;
  const D2D1_POINT_2F centers[5] = {
      {582.0f, 448.0f}, {707.0f, 448.0f}, {832.0f, 448.0f},
      {644.5f, 506.0f}, {769.5f, 506.0f},
  };
  const D2D1_COLOR_F colors[5] = {
      D2D1::ColorF(0.05f, 0.45f, 0.85f, 1.0f),
      D2D1::ColorF(0.14f, 0.16f, 0.19f, 1.0f),
      D2D1::ColorF(0.86f, 0.18f, 0.22f, 1.0f),
      D2D1::ColorF(0.95f, 0.72f, 0.10f, 1.0f),
      D2D1::ColorF(0.12f, 0.62f, 0.30f, 1.0f),
  };
  for (int i = 0; i < 5; ++i) {
    brush->SetColor(D2D1::ColorF(1.0f, 0.99f, 0.95f, 0.55f));
    d2d->DrawEllipse(
        D2D1::Ellipse(D2D1::Point2F(centers[i].x - 2.0f, centers[i].y - 2.0f),
                      r, r),
        brush, 12.0f);
    brush->SetColor(colors[i]);
    d2d->DrawEllipse(D2D1::Ellipse(centers[i], r, r), brush, 11.0f);
  }

  brush->SetColor(D2D1::ColorF(0.84f, 0.66f, 0.18f, 0.82f));
  const D2D1_POINT_2F globeCenter = D2D1::Point2F(707.0f, 616.0f);
  for (int side = -1; side <= 1; side += 2) {
    for (int leaf = 0; leaf < 7; ++leaf) {
      const float frac = static_cast<float>(leaf) / 6.0f;
      const float thetaDeg = 18.0f + frac * 76.0f;
      const float theta = thetaDeg * 3.14159265f / 180.0f;
      const float px =
          globeCenter.x + static_cast<float>(side) * std::sin(theta) * 86.0f;
      const float py = globeCenter.y + std::cos(theta) * 62.0f - 8.0f;
      const float rotDeg =
          static_cast<float>(side) * (58.0f - frac * 72.0f);
      d2d->SetTransform(
          D2D1::Matrix3x2F::Rotation(rotDeg, D2D1::Point2F(px, py)));
      d2d->FillEllipse(
          D2D1::Ellipse(D2D1::Point2F(px, py), 11.0f, 4.8f), brush);
    }
  }
  d2d->SetTransform(D2D1::Matrix3x2F::Identity());

  brush->SetColor(D2D1::ColorF(0.16f, 0.42f, 0.76f, 0.34f));
  d2d->DrawEllipse(D2D1::Ellipse(globeCenter, 54.0f, 54.0f), brush, 3.0f);
  d2d->DrawEllipse(D2D1::Ellipse(globeCenter, 27.0f, 54.0f), brush, 2.5f);
  d2d->DrawLine(D2D1::Point2F(653.0f, 616.0f), D2D1::Point2F(761.0f, 616.0f),
                brush, 2.5f);
}

} // namespace

std::vector<TitleArticleTexture> BuildTitleArticleTextures(core::GameContext &ctx) {
  std::vector<TitleArticleTexture> result;
  ID3D11Device *device = ctx.graphics.GetDevice();
  ID3D11DeviceContext *context = ctx.graphics.GetContext();
  if (!device || !context) {
    return result;
  }

  Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory;
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                               d2dFactory.GetAddressOf()))) {
    return result;
  }
  Microsoft::WRL::ComPtr<IDWriteFactory> dwrite;
  if (FAILED(DWriteCreateFactory(
          DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
          reinterpret_cast<IUnknown **>(dwrite.GetAddressOf())))) {
    return result;
  }
  Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
  if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dxgiDevice)))) {
    return result;
  }
  Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice;
  Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2d;
  if (FAILED(d2dFactory->CreateDevice(dxgiDevice.Get(), &d2dDevice)) ||
      FAILED(d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                            &d2d))) {
    return result;
  }
  d2d->SetDpi(96.0f, 96.0f);

  D3D11_TEXTURE2D_DESC rtDesc = {};
  rtDesc.Width = kPageWidth;
  rtDesc.Height = kPageHeight;
  rtDesc.MipLevels = 1;
  rtDesc.ArraySize = 1;
  rtDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  rtDesc.SampleDesc.Count = 1;
  rtDesc.Usage = D3D11_USAGE_DEFAULT;
  rtDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  rtDesc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;

  Microsoft::WRL::ComPtr<ID3D11Texture2D> rtTex;
  Microsoft::WRL::ComPtr<IDXGISurface> dxgiSurface;
  Microsoft::WRL::ComPtr<ID2D1Bitmap1> targetBmp;
  if (FAILED(device->CreateTexture2D(&rtDesc, nullptr, &rtTex)) ||
      FAILED(rtTex.As(&dxgiSurface))) {
    return result;
  }
  D2D1_BITMAP_PROPERTIES1 bmpProps = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                        D2D1_ALPHA_MODE_PREMULTIPLIED));
  if (FAILED(d2d->CreateBitmapFromDxgiSurface(dxgiSurface.Get(), &bmpProps,
                                              &targetBmp))) {
    return result;
  }

  Microsoft::WRL::ComPtr<IDWriteTextFormat> titleFormat;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> linkFormat;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> chipFormat;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> watermarkFormat;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> headerFormat;
  dwrite->CreateTextFormat(L"Kiwi Maru Medium", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           104.0f, L"ja-JP", &titleFormat);
  dwrite->CreateTextFormat(L"Kiwi Maru Medium", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           68.0f, L"ja-JP", &linkFormat);
  dwrite->CreateTextFormat(L"Kiwi Maru Medium", nullptr,
                           DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL,
                           DWRITE_FONT_STRETCH_NORMAL, 30.0f, L"ja-JP",
                           &chipFormat);
  dwrite->CreateTextFormat(L"Georgia", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           440.0f, L"en-US", &watermarkFormat);
  dwrite->CreateTextFormat(L"Georgia", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           32.0f, L"en-US", &headerFormat);
  if (!titleFormat || !linkFormat || !chipFormat || !watermarkFormat ||
      !headerFormat) {
    return result;
  }
  linkFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  linkFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  chipFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  chipFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

  const auto golferPhoto = LoadWicBitmap(d2d.Get(), L"Assets/textures/Golfer_swing.jpg");

  struct PageBlueprint {
    const wchar_t *heading;
    const wchar_t *mainLink;
    const wchar_t *chips[3];
  };
  const PageBlueprint pages[39] = {
      {L"ゴルフ", L"スポーツ", {L"球技", L"グリーン", L"レジャー"}},
      {L"スポーツ", L"オリンピック", {L"競技", L"世界大会", L"ゴルフ"}},
      {L"オリンピック", L"Wikipedia", {L"聖火", L"地球", L"百科事典"}},
      {L"宇宙", L"銀河", {L"星", L"地球", L"天文学"}},
      {L"海", L"海洋", {L"波", L"珊瑚", L"生物"}},
      {L"音楽", L"楽器", {L"旋律", L"音", L"演奏"}},
      {L"恐竜", L"化石", {L"進化", L"地層", L"動物"}},
      {L"数学", L"幾何学", {L"数", L"図形", L"科学"}},
      {L"桜", L"植物", {L"花", L"季節", L"樹木"}},
      {L"銀河", L"恒星", {L"宇宙", L"星雲", L"重力"}},
      {L"珊瑚礁", L"海洋", {L"海", L"魚", L"生物"}},
      {L"ピアノ", L"音楽", {L"鍵盤", L"楽器", L"演奏"}},
      {L"化石", L"恐竜", {L"地層", L"進化", L"骨"}},
      {L"幾何学", L"数学", {L"図形", L"曲線", L"空間"}},
      {L"森林", L"樹木", {L"植物", L"土壌", L"生態系"}},
      {L"月", L"地球", {L"衛星", L"宇宙", L"軌道"}},
      {L"深海", L"海", {L"水", L"生物", L"海底"}},
      {L"交響曲", L"管弦楽", {L"音楽", L"作曲", L"楽器"}},
      {L"鳥", L"動物", {L"羽", L"進化", L"飛行"}},
      {L"素数", L"整数", {L"数学", L"数", L"計算"}},
      {L"苔", L"植物", {L"森林", L"水", L"生態系"}},
      {L"太陽", L"恒星", {L"光", L"宇宙", L"地球"}},
      {L"波", L"海", {L"風", L"水", L"物理学"}},
      {L"歌", L"音楽", {L"声", L"旋律", L"言語"}},
      {L"昆虫", L"生物", {L"蝶", L"羽", L"進化"}},
      {L"円周率", L"円", {L"数学", L"数", L"幾何学"}},
      {L"花", L"植物", {L"桜", L"種子", L"季節"}},
      {L"星雲", L"宇宙", {L"星", L"銀河", L"光"}},
      {L"鯨", L"海洋", {L"動物", L"水", L"生態系"}},
      {L"ヴァイオリン", L"楽器", {L"音楽", L"弦", L"演奏"}},
      {L"蝶", L"昆虫", {L"花", L"羽", L"生物"}},
      {L"曲線", L"幾何学", {L"数学", L"形", L"空間"}},
      {L"樹木", L"森林", {L"葉", L"植物", L"木"}},
      {L"惑星", L"太陽系", {L"地球", L"軌道", L"宇宙"}},
      {L"潮汐", L"月", {L"海", L"重力", L"地球"}},
      {L"リズム", L"音楽", {L"時間", L"音", L"拍子"}},
      {L"進化", L"生物", {L"生命", L"動物", L"化石"}},
      {L"対称性", L"数学", {L"図形", L"自然", L"物理学"}},
      {L"種子", L"植物", {L"花", L"森", L"生命"}},
  };

  Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
  d2d->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush);
  if (!brush) {
    return result;
  }

  for (int i = 0; i < 39; ++i) {
    d2d->SetTarget(targetBmp.Get());
    d2d->BeginDraw();
    d2d->Clear(D2D1::ColorF(0.985f, 0.982f, 0.968f, 1.0f));
    DrawCornerOrnaments(d2d.Get(), brush.Get());

    brush->SetColor(D2D1::ColorF(0.08f, 0.14f, 0.22f, 0.055f));
    d2d->DrawText(L"W", 1, watermarkFormat.Get(),
                  D2D1::RectF(560.0f, -30.0f, 1020.0f, 520.0f), brush.Get());

    brush->SetColor(D2D1::ColorF(0.18f, 0.34f, 0.62f, 0.85f));
    d2d->FillRectangle(D2D1::RectF(68.0f, 54.0f, 340.0f, 60.0f), brush.Get());
    brush->SetColor(D2D1::ColorF(0.84f, 0.70f, 0.24f, 0.90f));
    d2d->FillRectangle(D2D1::RectF(346.0f, 54.0f, 956.0f, 60.0f), brush.Get());
    brush->SetColor(D2D1::ColorF(0.24f, 0.28f, 0.34f, 0.68f));
    d2d->DrawText(L"WIKIPEDIA", 9, headerFormat.Get(),
                  D2D1::RectF(70.0f, 68.0f, 440.0f, 114.0f), brush.Get());

    brush->SetColor(D2D1::ColorF(0.09f, 0.12f, 0.16f, 1.0f));
    const std::wstring headingStr = pages[i].heading;
    d2d->DrawText(headingStr.c_str(), static_cast<UINT32>(headingStr.size()),
                  titleFormat.Get(), D2D1::RectF(72.0f, 128.0f, 950.0f, 255.0f),
                  brush.Get());
    brush->SetColor(D2D1::ColorF(0.62f, 0.68f, 0.76f, 0.90f));
    d2d->FillRectangle(D2D1::RectF(72.0f, 260.0f, 952.0f, 265.0f), brush.Get());

    DrawAbstractBars(d2d.Get(), brush.Get(), 74.0f, 315.0f, 355.0f, 8);
    DrawAbstractBars(d2d.Get(), brush.Get(), 74.0f, 635.0f, 320.0f, 3);

    if (i == 0) {
      const D2D1_RECT_F frame = D2D1::RectF(476.0f, 298.0f, 948.0f, 692.0f);
      brush->SetColor(D2D1::ColorF(0.97f, 0.96f, 0.92f, 1.0f));
      d2d->FillRoundedRectangle(D2D1::RoundedRect(frame, 20.0f, 20.0f),
                                brush.Get());
      if (golferPhoto) {
        const D2D1_RECT_F photoRect =
            D2D1::RectF(492.0f, 314.0f, 932.0f, 676.0f);
        d2d->DrawBitmap(golferPhoto.Get(), photoRect);
      }
      brush->SetColor(D2D1::ColorF(0.16f, 0.30f, 0.54f, 0.85f));
      d2d->DrawRoundedRectangle(D2D1::RoundedRect(frame, 20.0f, 20.0f),
                                brush.Get(), 1.5f);
      const D2D1_RECT_F innerFrame = D2D1::RectF(484.0f, 306.0f, 940.0f, 684.0f);
      brush->SetColor(D2D1::ColorF(0.86f, 0.73f, 0.28f, 0.95f));
      d2d->DrawRoundedRectangle(D2D1::RoundedRect(innerFrame, 15.0f, 15.0f),
                                brush.Get(), 3.0f);
      d2d->FillRectangle(D2D1::RectF(560.0f, 704.0f, 864.0f, 708.0f),
                         brush.Get());
    } else if (i == 1) {
      DrawSportsArtwork(d2d.Get(), brush.Get());
    } else if (i == 2) {
      DrawOlympicArtwork(d2d.Get(), brush.Get());
    } else {
      const D2D1_COLOR_F backgrounds[6] = {
          D2D1::ColorF(0.15f, 0.21f, 0.34f), D2D1::ColorF(0.58f, 0.78f, 0.83f),
          D2D1::ColorF(0.89f, 0.81f, 0.72f), D2D1::ColorF(0.78f, 0.74f, 0.63f),
          D2D1::ColorF(0.78f, 0.84f, 0.89f), D2D1::ColorF(0.88f, 0.82f, 0.80f)};
      const int artwork = (i - 3) % 6;
      brush->SetColor(backgrounds[artwork]);
      d2d->FillRectangle(D2D1::RectF(490.0f, 312.0f, 930.0f, 678.0f),
                         brush.Get());
      if (artwork == 0) {
        brush->SetColor(D2D1::ColorF(0.88f, 0.92f, 1.0f, 0.90f));
      } else {
        brush->SetColor(D2D1::ColorF(0.25f, 0.36f, 0.42f, 0.78f));
      }

      const auto line = [&](float x1, float y1, float x2, float y2, float width) {
        d2d->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2),
                      brush.Get(), width);
      };
      if (artwork == 0) {
        d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(710, 495), 92, 92), brush.Get(), 5);
        d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(710, 495), 155, 50), brush.Get(), 4);
        d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(844, 455), 11, 11), brush.Get());
      } else if (artwork == 1) {
        for (int row = 0; row < 3; ++row) {
          for (int s = 0; s < 28; ++s) {
            const float x1 = 548.0f + s * 12.0f, x2 = x1 + 12.0f;
            const float y = 430.0f + row * 65.0f;
            line(x1, y + 19.0f * std::sin(s * 0.45f), x2,
                 y + 19.0f * std::sin((s + 1) * 0.45f), 5.0f);
          }
        }
      } else if (artwork == 2) {
        d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(660, 550), 30, 19), brush.Get());
        d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(760, 520), 30, 19), brush.Get());
        line(688, 548, 688, 390, 9); line(788, 518, 788, 365, 9);
        line(688, 390, 788, 365, 12);
      } else if (artwork == 3) {
        d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(690, 480), 120, 74), brush.Get(), 8);
        line(790, 480, 845, 440, 10); line(630, 535, 602, 585, 9);
        line(725, 550, 755, 592, 9); line(600, 470, 555, 445, 8);
      } else if (artwork == 4) {
        line(710, 375, 570, 590, 6); line(570, 590, 850, 590, 6);
        line(850, 590, 710, 375, 6);
        d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(710, 525), 66, 66), brush.Get(), 5);
      } else {
        for (int p = 0; p < 5; ++p) {
          const float a = static_cast<float>(p) * 6.2831853f / 5.0f;
          d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(710.0f + std::cos(a) * 64.0f,
                                                       495.0f + std::sin(a) * 64.0f),
                                          48, 48), brush.Get());
        }
        brush->SetColor(D2D1::ColorF(0.92f, 0.81f, 0.55f, 1.0f));
        d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(710, 495), 24, 24), brush.Get());
      }
    }

    const D2D1_RECT_F linkRect = D2D1::RectF(132.0f, 830.0f, 892.0f, 1010.0f);
    brush->SetColor(D2D1::ColorF(0.92f, 0.95f, 0.99f, 1.0f));
    d2d->FillRectangle(linkRect, brush.Get());
    brush->SetColor(D2D1::ColorF(0.08f, 0.30f, 0.74f, 1.0f));

    const std::wstring linkLabel = std::wstring(pages[i].mainLink) + L"  ▶";
    d2d->DrawText(linkLabel.c_str(), static_cast<UINT32>(linkLabel.size()),
                  linkFormat.Get(), linkRect, brush.Get());

    const D2D1_RECT_F underline = D2D1::RectF(260.0f, 970.0f, 764.0f, 976.0f);
    d2d->FillRectangle(underline, brush.Get());

    brush->SetColor(D2D1::ColorF(0.76f, 0.80f, 0.86f, 0.65f));
    d2d->FillRectangle(D2D1::RectF(92.0f, 1052.0f, 932.0f, 1055.0f),
                       brush.Get());

    for (int c = 0; c < 3; ++c) {
      const float cx = 112.0f + c * 280.0f;
      const D2D1_RECT_F chipRect = D2D1::RectF(cx, 1085.0f, cx + 240.0f, 1165.0f);
      brush->SetColor(D2D1::ColorF(0.92f, 0.95f, 0.99f, 1.0f));
      d2d->FillRoundedRectangle(D2D1::RoundedRect(chipRect, 14.0f, 14.0f),
                                brush.Get());
      brush->SetColor(D2D1::ColorF(0.62f, 0.74f, 0.90f, 1.0f));
      d2d->DrawRoundedRectangle(D2D1::RoundedRect(chipRect, 14.0f, 14.0f),
                                brush.Get(), 2.5f);
      brush->SetColor(D2D1::ColorF(0.06f, 0.28f, 0.68f, 1.0f));
      const std::wstring chipStr = pages[i].chips[c];
      d2d->DrawText(chipStr.c_str(), static_cast<UINT32>(chipStr.size()),
                    chipFormat.Get(), chipRect, brush.Get());
    }

    if (SUCCEEDED(d2d->EndDraw())) {
      d2d->SetTarget(nullptr);
      TitleArticleTexture tex;
      tex.srv = PromoteToMippedSrv(device, context, rtTex.Get(), kPageWidth,
                                   kPageHeight, i >= 3);
      tex.linkCenterUv = {512.0f / static_cast<float>(kPageWidth),
                          920.0f / static_cast<float>(kPageHeight)};
      result.push_back(std::move(tex));
    } else {
      d2d->SetTarget(nullptr);
      LOG_ERROR("TitleArticleTexture", "Failed to render article page {}", i);
      result.push_back({});
    }
  }

  return result;
}

std::vector<TitleSearchBarTexture>
BuildTitleSearchBarTextures(core::GameContext &ctx) {
  std::vector<TitleSearchBarTexture> result;
  ID3D11Device *device = ctx.graphics.GetDevice();
  ID3D11DeviceContext *context = ctx.graphics.GetContext();
  if (!device || !context) {
    return result;
  }

  Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory;
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                               d2dFactory.GetAddressOf()))) {
    return result;
  }
  Microsoft::WRL::ComPtr<IDWriteFactory> dwrite;
  if (FAILED(DWriteCreateFactory(
          DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
          reinterpret_cast<IUnknown **>(dwrite.GetAddressOf())))) {
    return result;
  }
  Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
  if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dxgiDevice)))) {
    return result;
  }
  Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice;
  Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2d;
  if (FAILED(d2dFactory->CreateDevice(dxgiDevice.Get(), &d2dDevice)) ||
      FAILED(d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                            &d2d))) {
    return result;
  }
  d2d->SetDpi(96.0f, 96.0f);

  constexpr UINT kSearchWidth = 1024;
  constexpr UINT kSearchHeight = 256;

  D3D11_TEXTURE2D_DESC rtDesc = {};
  rtDesc.Width = kSearchWidth;
  rtDesc.Height = kSearchHeight;
  rtDesc.MipLevels = 1;
  rtDesc.ArraySize = 1;
  rtDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  rtDesc.SampleDesc.Count = 1;
  rtDesc.Usage = D3D11_USAGE_DEFAULT;
  rtDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  rtDesc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;

  Microsoft::WRL::ComPtr<ID3D11Texture2D> rtTex;
  Microsoft::WRL::ComPtr<IDXGISurface> dxgiSurface;
  Microsoft::WRL::ComPtr<ID2D1Bitmap1> targetBmp;
  if (FAILED(device->CreateTexture2D(&rtDesc, nullptr, &rtTex)) ||
      FAILED(rtTex.As(&dxgiSurface))) {
    return result;
  }
  D2D1_BITMAP_PROPERTIES1 bmpProps = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                        D2D1_ALPHA_MODE_PREMULTIPLIED));
  if (FAILED(d2d->CreateBitmapFromDxgiSurface(dxgiSurface.Get(), &bmpProps,
                                              &targetBmp))) {
    return result;
  }

  Microsoft::WRL::ComPtr<IDWriteTextFormat> queryFormat;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> buttonFormat;
  dwrite->CreateTextFormat(L"Kiwi Maru Medium", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           86.0f, L"ja-JP", &queryFormat);
  dwrite->CreateTextFormat(L"Kiwi Maru Medium", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           56.0f, L"ja-JP", &buttonFormat);
  if (!queryFormat || !buttonFormat) {
    return result;
  }
  queryFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
  queryFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  buttonFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  buttonFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

  Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
  d2d->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush);
  if (!brush) {
    return result;
  }

  const wchar_t *queries[3] = {L"ゴルフ", L"スポーツ", L"オリンピック"};
  for (int i = 0; i < 3; ++i) {
    const std::wstring queryStr = queries[i];
    constexpr float kQueryLeft = 176.0f;
    constexpr float kQueryTop = 34.0f;
    constexpr float kQueryRight = 740.0f;
    constexpr float kQueryBottom = 222.0f;

    Microsoft::WRL::ComPtr<IDWriteTextLayout> queryLayout;
    float measuredWidth = static_cast<float>(queryStr.size()) * 86.0f;
    if (SUCCEEDED(dwrite->CreateTextLayout(
            queryStr.c_str(), static_cast<UINT32>(queryStr.size()),
            queryFormat.Get(), kQueryRight - kQueryLeft,
            kQueryBottom - kQueryTop, &queryLayout))) {
      DWRITE_TEXT_METRICS metrics{};
      if (SUCCEEDED(queryLayout->GetMetrics(&metrics))) {
        measuredWidth = metrics.width;
      }
    }

    d2d->SetTarget(targetBmp.Get());
    d2d->BeginDraw();
    d2d->Clear(D2D1::ColorF(0.992f, 0.995f, 1.0f, 1.0f));

    const D2D1_RECT_F outerCard = D2D1::RectF(16.0f, 16.0f, 1008.0f, 240.0f);
    brush->SetColor(D2D1::ColorF(0.992f, 0.995f, 1.0f, 1.0f));
    d2d->FillRoundedRectangle(D2D1::RoundedRect(outerCard, 56.0f, 56.0f),
                              brush.Get());

    brush->SetColor(D2D1::ColorF(0.16f, 0.38f, 0.74f, 0.92f));
    d2d->DrawRoundedRectangle(D2D1::RoundedRect(outerCard, 56.0f, 56.0f),
                              brush.Get(), 5.0f);
    brush->SetColor(D2D1::ColorF(0.86f, 0.72f, 0.26f, 0.72f));
    d2d->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(24.0f, 24.0f, 1000.0f, 232.0f), 48.0f,
                          48.0f),
        brush.Get(), 2.0f);

    brush->SetColor(D2D1::ColorF(0.14f, 0.36f, 0.74f, 0.96f));
    d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(94.0f, 114.0f), 34.0f, 34.0f),
                     brush.Get(), 10.0f);
    d2d->DrawLine(D2D1::Point2F(118.0f, 138.0f), D2D1::Point2F(146.0f, 166.0f),
                  brush.Get(), 11.0f);

    brush->SetColor(D2D1::ColorF(0.08f, 0.13f, 0.22f, 1.0f));
    if (queryLayout) {
      d2d->DrawTextLayout(D2D1::Point2F(kQueryLeft, kQueryTop),
                          queryLayout.Get(), brush.Get());
    } else {
      d2d->DrawText(
          queryStr.c_str(), static_cast<UINT32>(queryStr.size()),
          queryFormat.Get(),
          D2D1::RectF(kQueryLeft, kQueryTop, kQueryRight, kQueryBottom),
          brush.Get());
    }

    const D2D1_RECT_F btnRect = D2D1::RectF(762.0f, 34.0f, 988.0f, 222.0f);
    brush->SetColor(D2D1::ColorF(0.137f, 0.349f, 0.722f, 1.0f));
    d2d->FillRoundedRectangle(D2D1::RoundedRect(btnRect, 42.0f, 42.0f),
                              brush.Get());
    brush->SetColor(D2D1::ColorF(0.98f, 0.99f, 1.0f, 1.0f));
    d2d->DrawText(L"検索", 2, buttonFormat.Get(), btnRect, brush.Get());

    if (SUCCEEDED(d2d->EndDraw())) {
      d2d->SetTarget(nullptr);
      TitleSearchBarTexture tex;
      tex.srv = PromoteToMippedSrv(device, context, rtTex.Get(), kSearchWidth,
                                   kSearchHeight, false);
      tex.queryStartU = kQueryLeft / static_cast<float>(kSearchWidth);
      tex.queryEndU = std::clamp(
          (kQueryLeft + measuredWidth + 8.0f) / static_cast<float>(kSearchWidth),
          tex.queryStartU + 0.05f, 0.72f);
      tex.charCount = static_cast<float>(queryStr.size());
      result.push_back(std::move(tex));
    } else {
      d2d->SetTarget(nullptr);
      LOG_ERROR("TitleArticleTexture", "Failed to render search bar {}", i);
      result.push_back({});
    }
  }

  return result;
}

} // namespace game::scenes::title_cinematic
