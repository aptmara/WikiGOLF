#pragma once
/**
 * @file AudioSystem.h
 * @brief XAudio2を使用したオーディオ再生システム
*/

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <wrl/client.h>
#include <xaudio2.h>

namespace core {
struct GameContext;
}

namespace game::systems {

// XAudio2コールバック（再生終了検知用）
class VoiceCallback : public IXAudio2VoiceCallback {
public:
  void STDMETHODCALLTYPE OnStreamEnd() override { isFinished = true; }

  // 他は空実装
  void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
  void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
  void STDMETHODCALLTYPE OnBufferEnd(void *) override {}
  void STDMETHODCALLTYPE OnBufferStart(void *) override {}
  void STDMETHODCALLTYPE OnLoopEnd(void *) override {}
  void STDMETHODCALLTYPE OnVoiceError(void *, HRESULT) override {}

  bool isFinished = false;
};

class AudioSystem {
public:
  AudioSystem() = default;
  ~AudioSystem();

  /**
   * @brief XAudio2エンジンおよびマスタリングボイスを初期化します。
   * @return 初期化成否
   */
  bool Initialize();

  /** @brief XAudio2リソースを解放しオーディオエンジンをシャットダウンします。 */
  void Shutdown();

  /**
   * @brief 毎フレーム呼び出され、再生完了したボイスリソースのクリーンアップを行います。
   * @param ctx ゲームコンテキスト
   */
  void Update(core::GameContext &ctx);

  /**
   * @brief 効果音を再生
   * @param name ファイル名 (Assets/sounds/以下のパス)
   */
  void PlaySE(core::GameContext &ctx, const std::string &name,
              float volume = 1.0f, float pitch = 0.0f);

  /** @brief 任意パスの音声をラベル付きで一回再生 */
  void PlayOneShotFile(core::GameContext &ctx, const std::string &label,
                       const std::string &path, float volume = 1.0f,
                       float pitch = 0.0f);

  /** @brief ラベル付き一回再生音声を停止 */
  void StopOneShot(const std::string &label);

  /** @brief ラベル付き一回再生音声を、seconds 秒かけて小さくしてから止める */
  void FadeOutOneShot(const std::string &label, float seconds);

  /**
   * @brief BGMを再生（ループ）
   * @param name ファイル名
   */
  void PlayBGM(core::GameContext &ctx, const std::string &name,
               float volume = 0.6f);

  /** @brief BGM停止 */
  void StopBGM();

  /**
   * @brief BGMをフェードアウトさせてジングルを再生し、終了後にBGMをフェードインする
   * @param label ジングル識別子（StopOneShotで止めた場合もフェードインする）
   * @param path 音声ファイルパス
   * @param fadeOutSeconds BGMのフェードアウト時間（秒）
   * @param fadeInSeconds ジングル終了後のBGMフェードイン時間（秒）
   */
  void PlayJingleWithBgmDuck(core::GameContext &ctx, const std::string &label,
                             const std::string &path, float volume = 1.0f,
                             float fadeOutSeconds = 0.4f,
                             float fadeInSeconds = 1.5f);

  /** @brief 全体音量設定 */
  void SetMasterVolume(float volume);

  /** @brief 同時再生最大数 */
  static constexpr size_t MAX_ACTIVE_SE = 16;

  /**
   * @brief ループSEの設定（ラベルごとに状態管理）
   * @param label 識別子（"BallRoll"等）
   * @param name ファイル名。空文字、またはvolume=0で停止。
   */
  void SetLoopingSE(core::GameContext &ctx, const std::string &label,
                    const std::string &name, float volume = 1.0f,
                    float pitch = 0.0f);

  /**
   * @brief 着地バウンドSEを再生
   * @param name ファイル名
   * @param volume 音量
   * @param pitch ピッチ
   * @param maxDuration 最大再生時間（秒）
   */
  void PlayLandingSE(core::GameContext &ctx, const std::string &name,
                     float volume = 1.0f, float pitch = 0.0f,
                     float maxDuration = 0.6f);

  /**
   * @brief 着地バウンドSEを停止
   * @param fadeSeconds フェード時間（秒）
   */
  void StopLandingSE(float fadeSeconds = 0.1f);

private:
  Microsoft::WRL::ComPtr<IXAudio2> m_xaudio2;
  IXAudio2MasteringVoice *m_masterVoice = nullptr;

  struct ActiveVoice {
    IXAudio2SourceVoice *voice = nullptr;
    VoiceCallback callback;
    std::string debugName;
    std::string currentFile;
    float currentVolume = 1.0f;
    float targetVolume = 1.0f;
    float fadeSpeed = 0.0f;
    float durationTimer = 0.0f;
    float maxDuration = -1.0f;
    bool isStopping = false;
  };

  // SE用プール（再生中リスト）
  std::vector<std::unique_ptr<ActiveVoice>> m_activeSEs;

  // ループSE（ラベル管理）
  std::map<std::string, std::unique_ptr<ActiveVoice>> m_loopingSEs;

  // ラベル付き一回再生音声
  std::map<std::string, std::unique_ptr<ActiveVoice>> m_oneShotVoices;

  // フェードアウト中ボイス
  std::vector<std::unique_ptr<ActiveVoice>> m_fadingVoices;

  // 着地バウンド専用ボイス
  std::unique_ptr<ActiveVoice> m_landingVoice;

  // BGM用
  IXAudio2SourceVoice *m_bgmVoice = nullptr;
  std::string m_currentBgmName;
  VoiceCallback m_bgmCallback; // ループするのでEndは来ないが
  float m_bgmBaseVolume = 0.6f;

  // ジングル再生中のBGMダッキング（0=無音, 1=通常音量）
  std::string m_bgmDuckLabel;
  float m_bgmDuckLevel = 1.0f;
  float m_bgmDuckFadeOutSpeed = 1.0f;
  float m_bgmDuckFadeInSpeed = 1.0f;

  void UpdateBgmDuck(float dt);
};

} // namespace game::systems
