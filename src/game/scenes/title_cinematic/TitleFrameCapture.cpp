/**
 * @file TitleFrameCapture.cpp
 * @brief バックバッファの画像と、再生した音声の時刻・ファイル名・音量を保存する。
 */

#ifdef WIKIGOLF_DEBUG_TOOLS
#include "TitleFrameCapture.h"
#include "../../../core/GameContext.h"
#include "../../../core/Logger.h"
#include "../../../graphics/GraphicsDevice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <wincodec.h>

#pragma comment(lib, "windowscodecs.lib")

namespace game::scenes::title_cinematic {
namespace {

std::string ReadEnvVar(const char *name) {
  char *value = nullptr;
  size_t len = 0;
  if (_dupenv_s(&value, &len, name) != 0 || !value) {
    return {};
  }
  std::string result(value);
  std::free(value);
  return result;
}

bool IsTruthyEnv(const char *name) {
  const std::string val = ReadEnvVar(name);
  return val == "1" || val == "true" || val == "TRUE";
}

std::vector<float> ParseTimesList(const std::string &raw) {
  std::vector<float> times;
  std::stringstream ss(raw);
  std::string item;
  while (std::getline(ss, item, ',')) {
    try {
      const float t = std::stof(item);
      if (t >= 0.0f) {
        times.push_back(t);
      }
    } catch (...) {
    }
  }
  std::sort(times.begin(), times.end());
  return times;
}

} // namespace

bool ShouldSkipTitleIntro() { return IsTruthyEnv("WIKIGOLF_TITLE_SKIP_INTRO"); }

TitleFrameCapture &TitleFrameCapture::Instance() {
  static TitleFrameCapture instance;
  return instance;
}

TitleFrameCapture::TitleFrameCapture() {
  const std::string dir = ReadEnvVar("WIKIGOLF_TITLE_CAPTURE_DIR");
  if (dir.empty()) {
    return;
  }
  m_enabled = true;
  m_outputDir = std::filesystem::path(dir);
  std::error_code ec;
  std::filesystem::create_directories(m_outputDir, ec);

  const std::string mode = ReadEnvVar("WIKIGOLF_TITLE_CAPTURE_MODE");
  m_sequenceMode = (mode == "sequence");
  m_autoExit = IsTruthyEnv("WIKIGOLF_TITLE_CAPTURE_AUTOEXIT");
  const char *modeName = "keyframes";
  m_fps = 30.0f;
  if (m_sequenceMode) {
    modeName = "sequence";
    m_fps = 60.0f;
  }

  const std::string fpsEnv = ReadEnvVar("WIKIGOLF_TITLE_CAPTURE_FPS");
  if (!fpsEnv.empty()) {
    try {
      const float parsed = std::stof(fpsEnv);
      if (parsed >= 1.0f && parsed <= 240.0f) {
        m_fps = parsed;
      }
    } catch (...) {
    }
  }

  const std::string durEnv = ReadEnvVar("WIKIGOLF_TITLE_CAPTURE_DURATION");
  if (!durEnv.empty()) {
    try {
      const float parsed = std::stof(durEnv);
      if (parsed > 0.1f) {
        m_autoExitDuration = parsed;
      }
    } catch (...) {
    }
  }

  const std::string timesEnv = ReadEnvVar("WIKIGOLF_TITLE_CAPTURE_TIMES");
  if (!timesEnv.empty()) {
    m_keyframeTimes = ParseTimesList(timesEnv);
  }
  if (m_keyframeTimes.empty()) {
    m_keyframeTimes = {0.40f, 1.50f, 2.70f, 3.40f, 4.50f, 5.70f, 6.60f,
                       7.15f, 7.65f, 8.40f, 8.85f, 9.50f, 10.20f, 11.10f,
                       11.65f, 12.70f, 13.45f, 15.20f, 16.80f, 18.60f, 20.65f};
  }
  LOG_INFO("TitleCapture",
           "Capture enabled mode={} fps={:.1f} autoExit={} duration={:.2f}s",
           modeName, m_fps, m_autoExit, m_autoExitDuration);
}

TitleFrameCapture::~TitleFrameCapture() { FlushAudioEvents(); }

void TitleFrameCapture::BeginFlyoverTimeline() {
  if (!m_enabled) {
    return;
  }
  m_timelineActive = true;
  m_timelineTime = 0.0f;
  m_nextKeyframeIndex = 0;
  m_sequenceFrameIndex = 0;
  m_audioEvents.clear();
  m_audioFlushed = false;
  m_vsyncAdjusted = false;
}

void TitleFrameCapture::EndTimeline(core::GameContext &ctx) {
  if (!m_timelineActive) return;
  m_timelineActive = false;
  if (m_vsyncAdjusted) {
    ctx.graphics.SetVSync(m_previousVsync);
    m_vsyncAdjusted = false;
  }
  FlushAudioEvents();
  m_stagingTexture.Reset();
}

void TitleFrameCapture::SetTimelineTime(float timeSeconds) {
  if (!m_enabled) {
    return;
  }
  m_timelineTime = timeSeconds;
}

float TitleFrameCapture::OverrideDeltaTime(float rawDt) const {
  if (m_enabled && m_timelineActive) {
    return 1.0f / std::max(m_fps, 1.0f);
  }
  return rawDt;
}

void TitleFrameCapture::RecordAudioEvent(float timeSeconds, const char *cueName,
                                         float volume) {
  if (!m_enabled || !cueName) {
    return;
  }
  m_audioEvents.push_back({timeSeconds, cueName, volume});
}

void TitleFrameCapture::OnBeforePresent(core::GameContext &ctx) {
  if (!m_enabled || !m_timelineActive) {
    return;
  }
  if (!m_vsyncAdjusted) {
    m_previousVsync = ctx.graphics.GetVSync();
    ctx.graphics.SetVSync(false);
    m_vsyncAdjusted = true;
  }

  IDXGISwapChain *swapChain = ctx.graphics.GetSwapChain();
  ID3D11Device *device = ctx.graphics.GetDevice();
  ID3D11DeviceContext *context = ctx.graphics.GetContext();
  if (!swapChain || !device || !context) {
    return;
  }

  Microsoft::WRL::ComPtr<ID3D11Texture2D> backbuffer;
  if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backbuffer))) || !backbuffer) {
    return;
  }

  D3D11_TEXTURE2D_DESC desc = {};
  backbuffer->GetDesc(&desc);
  if (!EnsureStagingTexture(device, desc)) {
    return;
  }

  if (m_sequenceMode) {
    char filename[64] = {};
    std::snprintf(filename, sizeof(filename), "seq_%06zu.bmp",
                  m_sequenceFrameIndex++);
    SaveFrameBmp(context, backbuffer.Get(), m_outputDir / filename);
  } else {
    while (m_nextKeyframeIndex < m_keyframeTimes.size() &&
           m_timelineTime >= m_keyframeTimes[m_nextKeyframeIndex]) {
      char filename[64] = {};
      std::snprintf(filename, sizeof(filename), "kf_%02zu_%05.2fs.png",
                    m_nextKeyframeIndex, m_timelineTime);
      SaveFramePng(context, backbuffer.Get(), m_outputDir / filename);
      ++m_nextKeyframeIndex;
    }
  }

  const bool keysFinished =
      m_sequenceMode || m_nextKeyframeIndex >= m_keyframeTimes.size();
  if (m_autoExit && keysFinished && m_timelineTime >= m_autoExitDuration) {
    EndTimeline(ctx);
    ctx.shouldClose = true;
  }
}

bool TitleFrameCapture::EnsureStagingTexture(
    ID3D11Device *device, const D3D11_TEXTURE2D_DESC &backbufferDesc) {
  if (m_stagingTexture && m_stagingWidth == backbufferDesc.Width &&
      m_stagingHeight == backbufferDesc.Height &&
      m_stagingFormat == backbufferDesc.Format) {
    return true;
  }
  m_stagingTexture.Reset();
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = backbufferDesc.Width;
  desc.Height = backbufferDesc.Height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = backbufferDesc.Format;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  if (FAILED(device->CreateTexture2D(&desc, nullptr, &m_stagingTexture))) {
    return false;
  }
  m_stagingWidth = desc.Width;
  m_stagingHeight = desc.Height;
  m_stagingFormat = desc.Format;
  return true;
}

bool TitleFrameCapture::SaveFramePng(ID3D11DeviceContext *context,
                                     ID3D11Texture2D *backbuffer,
                                     const std::filesystem::path &outputPath) {
  context->CopyResource(m_stagingTexture.Get(), backbuffer);
  D3D11_MAPPED_SUBRESOURCE mapped = {};
  if (FAILED(context->Map(m_stagingTexture.Get(), 0, D3D11_MAP_READ, 0,
                          &mapped))) {
    return false;
  }

  const UINT width = m_stagingWidth;
  const UINT height = m_stagingHeight;
  const size_t stride = static_cast<size_t>(width) * 4;
  m_scratchPixels.resize(stride * height);
  const bool swapRB = (m_stagingFormat == DXGI_FORMAT_R8G8B8A8_UNORM ||
                       m_stagingFormat == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);

  for (UINT y = 0; y < height; ++y) {
    const uint8_t *src =
        static_cast<const uint8_t *>(mapped.pData) + y * mapped.RowPitch;
    uint8_t *dst = m_scratchPixels.data() + y * stride;
    if (!swapRB) {
      std::memcpy(dst, src, stride);
      for (UINT x = 0; x < width; ++x) {
        dst[x * 4 + 3] = 255;
      }
    } else {
      for (UINT x = 0; x < width; ++x) {
        dst[x * 4 + 0] = src[x * 4 + 2];
        dst[x * 4 + 1] = src[x * 4 + 1];
        dst[x * 4 + 2] = src[x * 4 + 0];
        dst[x * 4 + 3] = 255;
      }
    }
  }
  context->Unmap(m_stagingTexture.Get(), 0);

  Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                              CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
    return false;
  }
  Microsoft::WRL::ComPtr<IWICStream> stream;
  if (FAILED(factory->CreateStream(&stream)) ||
      FAILED(stream->InitializeFromFilename(outputPath.c_str(),
                                            GENERIC_WRITE))) {
    return false;
  }
  Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
  if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr,
                                    &encoder)) ||
      FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) {
    return false;
  }
  Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
  if (FAILED(encoder->CreateNewFrame(&frame, nullptr)) ||
      FAILED(frame->Initialize(nullptr)) ||
      FAILED(frame->SetSize(width, height))) {
    return false;
  }
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  if (FAILED(frame->SetPixelFormat(&format)) ||
      FAILED(frame->WritePixels(height, static_cast<UINT>(stride),
                                static_cast<UINT>(m_scratchPixels.size()),
                                m_scratchPixels.data())) ||
      FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
    return false;
  }
  return true;
}

bool TitleFrameCapture::SaveFrameBmp(ID3D11DeviceContext *context,
                                     ID3D11Texture2D *backbuffer,
                                     const std::filesystem::path &outputPath) {
  context->CopyResource(m_stagingTexture.Get(), backbuffer);
  D3D11_MAPPED_SUBRESOURCE mapped = {};
  if (FAILED(context->Map(m_stagingTexture.Get(), 0, D3D11_MAP_READ, 0,
                          &mapped))) {
    return false;
  }

  const uint32_t width = m_stagingWidth;
  const uint32_t height = m_stagingHeight;
  const uint32_t rowBytes = ((width * 3u + 3u) & ~3u);
  const uint32_t imageSize = rowBytes * height;
  const uint32_t fileSize = 54u + imageSize;
  m_scratchPixels.assign(fileSize, 0);

  uint8_t *hdr = m_scratchPixels.data();
  hdr[0] = 'B';
  hdr[1] = 'M';
  std::memcpy(hdr + 2, &fileSize, 4);
  const uint32_t pixelOffset = 54u;
  std::memcpy(hdr + 10, &pixelOffset, 4);
  const uint32_t dibSize = 40u;
  std::memcpy(hdr + 14, &dibSize, 4);
  std::memcpy(hdr + 18, &width, 4);
  std::memcpy(hdr + 22, &height, 4);
  const uint16_t planes = 1u;
  const uint16_t bpp = 24u;
  std::memcpy(hdr + 26, &planes, 2);
  std::memcpy(hdr + 28, &bpp, 2);
  std::memcpy(hdr + 34, &imageSize, 4);

  const bool swapRB = (m_stagingFormat == DXGI_FORMAT_R8G8B8A8_UNORM ||
                       m_stagingFormat == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
  uint8_t *pixels = hdr + 54u;
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t *src = static_cast<const uint8_t *>(mapped.pData) +
                         (height - 1u - y) * mapped.RowPitch;
    uint8_t *dst = pixels + y * rowBytes;
    if (!swapRB) {
      for (uint32_t x = 0; x < width; ++x) {
        dst[x * 3 + 0] = src[x * 4 + 0];
        dst[x * 3 + 1] = src[x * 4 + 1];
        dst[x * 3 + 2] = src[x * 4 + 2];
      }
    } else {
      for (uint32_t x = 0; x < width; ++x) {
        dst[x * 3 + 0] = src[x * 4 + 2];
        dst[x * 3 + 1] = src[x * 4 + 1];
        dst[x * 3 + 2] = src[x * 4 + 0];
      }
    }
  }
  context->Unmap(m_stagingTexture.Get(), 0);

  std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  out.write(reinterpret_cast<const char *>(m_scratchPixels.data()),
            static_cast<std::streamsize>(m_scratchPixels.size()));
  return static_cast<bool>(out);
}

void TitleFrameCapture::FlushAudioEvents() {
  if (!m_enabled || m_audioFlushed) {
    return;
  }
  m_audioFlushed = true;
  std::ofstream out(m_outputDir / "audio_events.csv", std::ios::trunc);
  if (!out) {
    return;
  }
  out << "time_sec,cue,volume\n";
  for (const auto &ev : m_audioEvents) {
    out << ev.timeSeconds << ',' << ev.cueName << ',' << ev.volume << '\n';
  }
}

} // namespace game::scenes::title_cinematic
#endif
