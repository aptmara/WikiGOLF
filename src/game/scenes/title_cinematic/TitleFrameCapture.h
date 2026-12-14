#pragma once
/**
 * @file TitleFrameCapture.h
 * @brief タイトル演出の検証用バックバッファ自動キャプチャ制御
 */

#ifdef WIKIGOLF_DEBUG_TOOLS
#include <d3d11.h>
#include <filesystem>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/** @brief 環境変数指定時に起動イントロ動画を省略するかを返します。 */
bool ShouldSkipTitleIntro();

/** @brief タイトル演出フレームと音声イベントを記録するシングルトン */
class TitleFrameCapture {
public:
  /** @brief シングルトンインスタンスを取得します。 */
  static TitleFrameCapture &Instance();

  /** @brief キャプチャ機能が有効かを返します。 */
  bool IsActive() const { return m_timelineActive; }

  /** @brief 固定時間刻みを終了し、録画開始前の垂直同期に戻す。 */
  void EndTimeline(core::GameContext &ctx);

  /** @brief タイトル演出タイムラインの開始を通知します。 */
  void BeginFlyoverTimeline();

  /** @brief 現在の演出経過時刻（秒）を更新します。 */
  void SetTimelineTime(float timeSeconds);

  /** @brief タイムライン進行用の固定刻みデルタ時間を返します。 */
  float OverrideDeltaTime(float rawDt) const;

  /** @brief 演出中の音声発火イベントを記録します。 */
  void RecordAudioEvent(float timeSeconds, const char *cueName, float volume);

  /** @brief Present直前にバックバッファを確認し、必要に応じて画像保存します。 */
  void OnBeforePresent(core::GameContext &ctx);

private:
  TitleFrameCapture();
  ~TitleFrameCapture();

  TitleFrameCapture(const TitleFrameCapture &) = delete;
  TitleFrameCapture &operator=(const TitleFrameCapture &) = delete;

  struct AudioEvent {
    float timeSeconds = 0.0f;
    std::string cueName;
    float volume = 1.0f;
  };

  bool EnsureStagingTexture(ID3D11Device *device,
                            const D3D11_TEXTURE2D_DESC &backbufferDesc);
  bool SaveFramePng(ID3D11DeviceContext *context, ID3D11Texture2D *backbuffer,
                    const std::filesystem::path &outputPath);
  bool SaveFrameBmp(ID3D11DeviceContext *context, ID3D11Texture2D *backbuffer,
                    const std::filesystem::path &outputPath);
  void FlushAudioEvents();

  bool m_enabled = false;
  bool m_sequenceMode = false;
  bool m_autoExit = false;
  bool m_timelineActive = false;
  bool m_vsyncAdjusted = false;
  bool m_previousVsync = false;
  bool m_audioFlushed = false;
  float m_fps = 30.0f;
  float m_timelineTime = 0.0f;
  float m_autoExitDuration = 23.0f;
  std::filesystem::path m_outputDir;
  std::vector<float> m_keyframeTimes;
  size_t m_nextKeyframeIndex = 0;
  size_t m_sequenceFrameIndex = 0;
  std::vector<AudioEvent> m_audioEvents;
  std::vector<uint8_t> m_scratchPixels;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> m_stagingTexture;
  UINT m_stagingWidth = 0;
  UINT m_stagingHeight = 0;
  DXGI_FORMAT m_stagingFormat = DXGI_FORMAT_UNKNOWN;
};

} // namespace game::scenes::title_cinematic
#endif
