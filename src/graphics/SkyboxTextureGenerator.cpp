/**
 * @file SkyboxTextureGenerator.cpp
 * @brief SkyboxTextureGenerator の実装
 */

#include "SkyboxTextureGenerator.h"
#include "SkyboxTextureGeneratorInternals.h"
#include <algorithm>
#include <cctype>
#include <combaseapi.h>
#include <filesystem>
#include <map>
#include <mutex>
#include <sstream>
#include <vector>
#include <wincodec.h>

using namespace DirectX;
using Microsoft::WRL::ComPtr;


namespace graphics {

const wchar_t *kSkyboxFaceSuffixes[6] = {L"_px.png", L"_nx.png", L"_py.png",
                                         L"_ny.png", L"_pz.png", L"_nz.png"};

std::wstring SkyboxTextureGenerator::GetThemeFileName(SkyboxTheme theme) {
  switch (theme) {
  case SkyboxTheme::Default:
    return L"Default";
  case SkyboxTheme::HistoryAncient:
    return L"history";
  case SkyboxTheme::Medieval:
    return L"medieval";
  case SkyboxTheme::ScienceTech:
    return L"science";
  case SkyboxTheme::SpaceAstronomy:
    return L"space";
  case SkyboxTheme::Ocean:
    return L"ocean";
  case SkyboxTheme::Mountain:
    return L"mountain";
  case SkyboxTheme::Forest:
    return L"forest";
  case SkyboxTheme::Desert:
    return L"desert";
  case SkyboxTheme::Polar:
    return L"polar";
  case SkyboxTheme::Volcano:
    return L"volcano";
  case SkyboxTheme::Urban:
    return L"urban";
  case SkyboxTheme::Sunset:
    return L"sunset";
  case SkyboxTheme::Sports:
    return L"sports";
  case SkyboxTheme::Art:
    return L"art";
  case SkyboxTheme::Music:
    return L"music";
  case SkyboxTheme::Literature:
    return L"literature";
  case SkyboxTheme::Medical:
    return L"medical";
  case SkyboxTheme::Food:
    return L"food";
  case SkyboxTheme::Religion:
    return L"religion";
  case SkyboxTheme::War:
    return L"war";
  case SkyboxTheme::Fantasy:
    return L"fantasy";
  case SkyboxTheme::Horror:
    return L"horror";
  case SkyboxTheme::SciFi:
    return L"scifi";
  case SkyboxTheme::Retro:
    return L"retro";
  case SkyboxTheme::GolfCourseClear:
    return L"golf_course_clear";
  default:
    return L"Default";
  }
}

bool SkyboxTextureGenerator::GenerateCubemap(
    ID3D11Device *device, const std::string &pageTitle,
    const std::string &pageExtract, ComPtr<ID3D11ShaderResourceView> &outSRV) {

  SkyboxTheme theme = DetermineTheme(pageTitle, pageExtract);
  return GenerateCubemapFromTheme(device, theme, outSRV);
}

bool SkyboxTextureGenerator::GenerateCubemapFromTheme(
    ID3D11Device *device, SkyboxTheme theme,
    ComPtr<ID3D11ShaderResourceView> &outSRV) {

  XMFLOAT3 topColor, horizonColor, bottomColor;
  GetThemeColors(theme, topColor, horizonColor, bottomColor);

  const int faceSize = skybox_detail::kDefaultFaceSize; // 各面512x512
  std::vector<std::vector<uint8_t>> faceData;
  GenerateFaceData(topColor, horizonColor, bottomColor, faceSize, faceData,
                   theme);

  return CreateCubemapTexture(device, faceData, faceSize, outSRV);
}

bool SkyboxTextureGenerator::GenerateCubemapToFiles(
    ID3D11Device *device, const std::string &pageTitle,
    const std::string &pageExtract, const std::wstring &baseFilePath,
    ComPtr<ID3D11ShaderResourceView> &outSRV) {

  SkyboxTheme theme = DetermineTheme(pageTitle, pageExtract);

  XMFLOAT3 topColor, horizonColor, bottomColor;
  GetThemeColors(theme, topColor, horizonColor, bottomColor);

  std::vector<std::vector<uint8_t>> faceData;
  GenerateFaceData(topColor, horizonColor, bottomColor, skybox_detail::kDefaultFaceSize,
                   faceData, theme);

  std::filesystem::path basePath(baseFilePath);
  if (!basePath.parent_path().empty()) {
    std::error_code ec;
    std::filesystem::create_directories(basePath.parent_path(), ec);
  }

  bool savedAll = true;
  for (int i = 0; i < 6; ++i) {
    std::filesystem::path facePath = basePath;
    facePath += kSkyboxFaceSuffixes[i];
    if (!skybox_detail::SaveFaceToFile(faceData[i], skybox_detail::kDefaultFaceSize, facePath.wstring())) {
      savedAll = false;
    }
  }

  if (savedAll) {
    return LoadCubemapFromFiles(device, baseFilePath, outSRV);
  }

  // 保存に失敗した場合は生成データから直接作成する
  return CreateCubemapTexture(device, faceData, skybox_detail::kDefaultFaceSize, outSRV);
}

bool SkyboxTextureGenerator::GenerateCubemapFromThemeToFiles(
    ID3D11Device *device, SkyboxTheme theme, const std::wstring &baseFilePath) {

  std::filesystem::path basePath(baseFilePath);

  // どの面が欠けているかチェック
  uint8_t faceMask = 0;
  for (int i = 0; i < 6; ++i) {
    std::filesystem::path facePath = basePath;
    facePath += kSkyboxFaceSuffixes[i];
    if (!std::filesystem::exists(facePath)) {
      faceMask |= (1 << i);
    }
  }

  // すべて存在すればスキップ
  if (faceMask == 0) {
    return true;
  }

  XMFLOAT3 topColor, horizonColor, bottomColor;
  GetThemeColors(theme, topColor, horizonColor, bottomColor);

  std::vector<std::vector<uint8_t>> faceData;
  GenerateFaceData(topColor, horizonColor, bottomColor, skybox_detail::kDefaultFaceSize,
                   faceData, theme, faceMask);

  if (!basePath.parent_path().empty()) {
    std::error_code ec;
    std::filesystem::create_directories(basePath.parent_path(), ec);
  }

  bool savedAll = true;
  for (int i = 0; i < 6; ++i) {
    if (!(faceMask & (1 << i))) {
      continue;
    }

    std::filesystem::path facePath = basePath;
    facePath += kSkyboxFaceSuffixes[i];
    if (!skybox_detail::SaveFaceToFile(faceData[i], skybox_detail::kDefaultFaceSize, facePath.wstring())) {
      savedAll = false;
    }
  }

  return savedAll;
}

bool SkyboxTextureGenerator::LoadCubemapFromFiles(
    ID3D11Device *device, const std::wstring &baseFilePath,
    ComPtr<ID3D11ShaderResourceView> &outSRV) {

  std::vector<std::vector<uint8_t>> faceData(6);
  for (int i = 0; i < 6; ++i) {
    std::filesystem::path facePath(baseFilePath);
    facePath += kSkyboxFaceSuffixes[i];
    if (!std::filesystem::exists(facePath)) {
      return false;
    }

    if (!skybox_detail::LoadFaceFromFile(facePath.wstring(), skybox_detail::kDefaultFaceSize, faceData[i])) {
      return false;
    }
  }

  return CreateCubemapTexture(device, faceData, skybox_detail::kDefaultFaceSize, outSRV);
}

bool SkyboxTextureGenerator::LoadCubemapFromSingleFile(
    ID3D11Device *device, const std::wstring &filePath,
    ComPtr<ID3D11ShaderResourceView> &outSRV) {

  std::vector<uint8_t> data;
  if (!skybox_detail::LoadFaceFromFile(filePath, skybox_detail::kDefaultFaceSize, data)) {
    return false;
  }

  // すべての面に同じデータを設定
  std::vector<std::vector<uint8_t>> faceData(6, data);
  return CreateCubemapTexture(device, faceData, skybox_detail::kDefaultFaceSize, outSRV);
}

bool SkyboxTextureGenerator::LoadSeamlessSkyCubemapFromSideFile(
    ID3D11Device *device, const std::wstring &filePath,
    ComPtr<ID3D11ShaderResourceView> &outSRV) {

  const int faceSize = skybox_detail::kDefaultFaceSize;
  std::vector<uint8_t> side;
  if (!skybox_detail::LoadFaceFromFile(filePath, faceSize, side)) {
    return false;
  }

  const auto blendChannel = [](uint8_t a, uint8_t b, float t) {
    const float v = static_cast<float>(a) +
                    (static_cast<float>(b) - static_cast<float>(a)) * t;
    return static_cast<uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
  };

  float topSum[3] = {0.0f, 0.0f, 0.0f};
  float botSum[3] = {0.0f, 0.0f, 0.0f};
  const int bottomRow = faceSize - 1;
  for (int x = 0; x < faceSize; ++x) {
    const size_t topIdx = static_cast<size_t>(x) * 4;
    const size_t botIdx =
        (static_cast<size_t>(bottomRow) * faceSize + x) * 4;
    for (int c = 0; c < 3; ++c) {
      topSum[c] += static_cast<float>(side[topIdx + c]);
      botSum[c] += static_cast<float>(side[botIdx + c]);
    }
  }
  const float invW = 1.0f / static_cast<float>(faceSize);
  const uint8_t topAvg[3] = {
      static_cast<uint8_t>(std::clamp(topSum[0] * invW, 0.0f, 255.0f)),
      static_cast<uint8_t>(std::clamp(topSum[1] * invW, 0.0f, 255.0f)),
      static_cast<uint8_t>(std::clamp(topSum[2] * invW, 0.0f, 255.0f))};
  const uint8_t botAvg[3] = {
      static_cast<uint8_t>(std::clamp(botSum[0] * invW, 0.0f, 255.0f)),
      static_cast<uint8_t>(std::clamp(botSum[1] * invW, 0.0f, 255.0f)),
      static_cast<uint8_t>(std::clamp(botSum[2] * invW, 0.0f, 255.0f))};
  const uint8_t zenith[3] = {
      static_cast<uint8_t>(std::clamp(topSum[0] * invW * 0.74f, 0.0f, 255.0f)),
      static_cast<uint8_t>(std::clamp(topSum[1] * invW * 0.85f, 0.0f, 255.0f)),
      static_cast<uint8_t>(std::clamp(topSum[2] * invW * 1.03f, 0.0f, 255.0f))};

  constexpr int kSeamBlendRows = 12;
  for (int y = 0; y < kSeamBlendRows; ++y) {
    const float topMix =
        1.0f - static_cast<float>(y) / static_cast<float>(kSeamBlendRows);
    const float sTop = topMix * topMix * (3.0f - 2.0f * topMix);
    const int yb = faceSize - 1 - y;
    for (int x = 0; x < faceSize; ++x) {
      const size_t iTop = (static_cast<size_t>(y) * faceSize + x) * 4;
      const size_t iBot = (static_cast<size_t>(yb) * faceSize + x) * 4;
      for (int c = 0; c < 3; ++c) {
        side[iTop + c] = blendChannel(side[iTop + c], topAvg[c], sTop);
        side[iBot + c] = blendChannel(side[iBot + c], botAvg[c], sTop);
      }
    }
  }

  std::vector<uint8_t> sideFlip(side.size());
  for (int y = 0; y < faceSize; ++y) {
    for (int x = 0; x < faceSize; ++x) {
      const size_t src = (static_cast<size_t>(y) * faceSize + (faceSize - 1 - x)) * 4;
      const size_t dst = (static_cast<size_t>(y) * faceSize + x) * 4;
      sideFlip[dst + 0] = side[src + 0];
      sideFlip[dst + 1] = side[src + 1];
      sideFlip[dst + 2] = side[src + 2];
      sideFlip[dst + 3] = side[src + 3];
    }
  }

  std::vector<uint8_t> topFace(side.size(), 255);
  std::vector<uint8_t> bottomFace(side.size(), 255);
  for (int y = 0; y < faceSize; ++y) {
    const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(faceSize) * 2.0f - 1.0f;
    for (int x = 0; x < faceSize; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(faceSize) * 2.0f - 1.0f;
      const float edge = std::max(std::abs(u), std::abs(v));
      const float rawT = std::clamp(edge / 0.85f, 0.0f, 1.0f);
      const float smoothT = rawT * rawT * (3.0f - 2.0f * rawT);
      const size_t dst = (static_cast<size_t>(y) * faceSize + x) * 4;
      for (int c = 0; c < 3; ++c) {
        topFace[dst + c] = blendChannel(zenith[c], topAvg[c], smoothT);
        bottomFace[dst + c] = botAvg[c];
      }
    }
  }

  std::vector<std::vector<uint8_t>> faceData(6);
  faceData[0] = sideFlip;
  faceData[1] = sideFlip;
  faceData[2] = std::move(topFace);
  faceData[3] = std::move(bottomFace);
  faceData[4] = side;
  faceData[5] = std::move(side);
  return CreateCubemapTexture(device, faceData, faceSize, outSRV);
}

bool SkyboxTextureGenerator::CreateCubemapTexture(
    ID3D11Device *device, const std::vector<std::vector<uint8_t>> &faceData,
    int faceSize, ComPtr<ID3D11ShaderResourceView> &outSRV) {

  if (!device || faceData.size() != 6) {
    return false;
  }

  // テクスチャ記述
  D3D11_TEXTURE2D_DESC texDesc = {};
  texDesc.Width = faceSize;
  texDesc.Height = faceSize;
  texDesc.MipLevels = 1;
  texDesc.ArraySize = 6; // キューブマップは6面
  texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  texDesc.SampleDesc.Count = 1;
  texDesc.Usage = D3D11_USAGE_DEFAULT;
  texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  texDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;

  // 初期データ
  D3D11_SUBRESOURCE_DATA initData[6];
  for (int i = 0; i < 6; ++i) {
    initData[i].pSysMem = faceData[i].data();
    initData[i].SysMemPitch = faceSize * 4; // RGBA形式
    initData[i].SysMemSlicePitch = 0;
  }

  // テクスチャ作成
  ComPtr<ID3D11Texture2D> texture;
  HRESULT hr = device->CreateTexture2D(&texDesc, initData, &texture);
  if (FAILED(hr)) {
    return false;
  }

  // ShaderResourceView作成
  D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
  srvDesc.Format = texDesc.Format;
  srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
  srvDesc.TextureCube.MipLevels = 1;
  srvDesc.TextureCube.MostDetailedMip = 0;

  hr = device->CreateShaderResourceView(texture.Get(), &srvDesc, &outSRV);
  if (FAILED(hr)) {
    return false;
  }

  return true;
}

} // namespace graphics
