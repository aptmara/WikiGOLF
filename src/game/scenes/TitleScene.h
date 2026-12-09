#pragma once
/**
 * @file TitleScene.h
 * @brief タイトル画面シーン（WIKI GOLF 3Dスタイル）
*/

#include "../../core/Scene.h"
#include "../../ecs/Entity.h"
#include "../../graphics/TextStyle.h"
#include <DirectXMath.h>
#include <atomic>
#include <vector>
#include <string>
#include <utility>
#include <future>
#include <memory>
#include "../../graphics/VideoPlayer.h"

namespace game::scenes {

/**
 * @brief ゲームのタイトル画面シーンクラス
 *
 * 添付画像（WIKI GOLF）のビジュアルを 3D エンジン上で再現する。
 * 構成要素:
 *   - GolfCourseClear スカイボックス（晴天・白雲・青空）
 *   - ゴルフコース地面（緑フェアウェイ）
 *   - パズル地球儀（ティー台に設置、緩やかに回転）
 *   - 旗エンティティ（右手側）
 *   - タイトルロゴ UI（画面上部中央）
 *   - 右パネルメニュー UI（6 項目）
 *   - 下部ステータスバー UI
*/
class TitleScene : public core::Scene {
public:
  TitleScene() = default;
  /** @param startupNotice メニュー表示時にポップアップで知らせる文章 */
  explicit TitleScene(std::wstring startupNotice)
      : m_startupNotice(std::move(startupNotice)) {}

  const char *GetName() const override { return "TitleScene"; }

  void OnEnter(core::GameContext &ctx) override;
  void OnUpdate(core::GameContext &ctx) override;
  void Render(core::GameContext &ctx) override;
  void OnExit(core::GameContext &ctx) override;

private:
  static constexpr const char *kIntroAudioLabel = "title_intro_video_audio";
  static constexpr const char *kFlyoverAudioLabel = "title_flyover_wind";

  // --- 3D エンティティ ---
  ecs::Entity m_cameraEntity  = 0; /**< カメラ*/
  ecs::Entity m_skyboxEntity  = 0; /**< スカイボックス*/
  ecs::Entity m_floorEntity   = 0; /**< ゴルフコース地面*/
  ecs::Entity m_globeEntity   = 0; /**< パズル地球儀*/
  ecs::Entity m_teeLoEntity   = 0; /**< ティー台・支柱（下）*/
  ecs::Entity m_teeHiEntity   = 0; /**< ティー台・カップ（上）*/
  ecs::Entity m_flagEntity    = 0; /**< 旗*/
  ecs::Entity m_shadowFocusEntity = 0; /**< シャドウマップ注視点*/

  // --- メニュー UI ---
  /**
   * @brief メニュー項目 1 つ分の状態
   * @note UIText エンティティ + ホバーアニメーション制御
*/
  struct MenuEntry {
    ecs::Entity entity;          /**< UIText エンティティ (背景・ラベル)*/
    ecs::Entity iconEntity = 0;  /**< UIText エンティティ (アイコン)*/
    std::wstring label;          /**< ラベル文字列*/
    float baseY;                 /**< Y 座標ベース値*/
    bool isHovered = false;      /**< ホバー状態*/
  };
  std::vector<MenuEntry> m_menuEntries;

  // --- 演出制御 ---
  float m_time = 0.0f;

  // --- ポップアップ演出 ---
  ecs::Entity m_popupBgEntity = 0;
  ecs::Entity m_popupTextEntity = 0;
  float m_popupTimer = 0.0f;
  float m_popupDuration = 2.0f;
  std::wstring m_startupNotice;

  // --- 状態とコース選択UI ---
  enum class TitleState { IntroVideo, Flyover, MainMenu, CourseSelect };
  TitleState m_state = TitleState::IntroVideo;

  std::unique_ptr<graphics::VideoPlayer> m_videoPlayer;
  std::future<void> m_startupLoadTask;
  bool m_startupLoadCompleted = false;
  float m_flyoverTime = 0.0f;
  float m_postFlyoverTime = 0.0f;
  std::vector<ecs::Entity> m_flyoverTexts;
  std::vector<ecs::Entity> m_flyoverImages;
  std::vector<ecs::Entity> m_flyoverButtons;
  ecs::Entity m_flyoverBall = 0;
  std::vector<ecs::Entity> m_flyoverPages[3];
  std::vector<float> m_flyoverPageY[3];
  ecs::Entity m_flyoverLinks[2] = {};
  std::vector<ecs::Entity> m_flyoverTrail;
  std::vector<ecs::Entity> m_flyoverSparks[3];
  std::vector<ecs::Entity> m_flyoverMotes;
  std::vector<ecs::Entity> m_globeFragments;
  ecs::Entity m_flyoverHalos[3] = {};
  float m_flyoverBallScale = 1.0f;
  void UpdateFlyover(core::GameContext &ctx, float dt);

  struct StartConnectionState {
    std::atomic_bool completed = false;
    std::string title;
  };
  std::shared_ptr<StartConnectionState> m_startConnectionState;
  bool m_startConnectionChecking = false; /**< 通常スタート前の接続確認中かどうか*/
  float m_startConnectionElapsed = 0.0f;  /**< 通常スタート接続確認の経過秒数*/
  bool m_oniMode = false;

  /**
   * @brief スタートアップロード完了時の処理を行います。
   * @param ctx ゲームコンテキスト
*/
  void FinalizeStartupLoad(core::GameContext &ctx);

  /**
   * @brief イントロBGMの再生を停止します。
   * @param ctx ゲームコンテキスト
*/
  void StopIntroAudio(core::GameContext &ctx);

  ecs::Entity m_csBgEntity = 0;
  ecs::Entity m_csTitleEntity = 0;

  ecs::Entity m_startInputBg = 0;
  ecs::Entity m_startInputText = 0;
  ecs::Entity m_startPasteBtn = 0;
  std::wstring m_startString = L"";

  ecs::Entity m_goalInputBg = 0;
  ecs::Entity m_goalInputText = 0;
  ecs::Entity m_goalPasteBtn = 0;
  std::wstring m_goalString = L"";

  int m_focusIndex = 0; // 0:なし, 1:スタート, 2:ゴール

  ecs::Entity m_checkBtn = 0;
  ecs::Entity m_startBtn = 0;
  ecs::Entity m_closeBtn = 0;

  ecs::Entity m_previewBg = 0;
  ecs::Entity m_previewText = 0;

  std::future<std::string> m_checkTask;
  bool m_checking = false;
  bool m_readyToStart = false;

  /**
   * @brief コース選択ダイアログのUI要素を生成します。
   * @param ctx ゲームコンテキスト
*/
  void CreateCourseSelectUI(core::GameContext& ctx);

  /**
   * @brief メインメニューUI要素の可視性を設定します。
   * @param ctx ゲームコンテキスト
   * @param visible 表示フラグ
*/
  void SetMainMenuVisible(core::GameContext& ctx, bool visible);

  /**
   * @brief コース選択UI要素の可視性を設定します。
   * @param ctx ゲームコンテキスト
   * @param visible 表示フラグ
*/
  void SetCourseSelectVisible(core::GameContext& ctx, bool visible);

  /**
   * @brief コース選択ダイアログの更新処理を行います。
   * @param ctx ゲームコンテキスト
*/
  void UpdateCourseSelect(core::GameContext& ctx);

  /**
   * @brief 入力中のスタートとゴールを確認します（「確認」ボタンと同じ処理）。
   * @param ctx ゲームコンテキスト
*/
  void RequestCourseCheck(core::GameContext& ctx);

#ifdef WIKIGOLF_DEBUG_TOOLS
  bool m_debugCourseAutoChecked = false; /**< 計測用の自動コース指定を一度だけ見る */
  bool m_debugCourseAutoStart = false;   /**< 確認が通ったら自動でスタートする */

  /**
   * @brief 計測用に、環境変数のページでコース選択を確認まで進めます。
   * @param ctx ゲームコンテキスト
*/
  void TryDebugCourseAutoStart(core::GameContext& ctx);
#endif
};

} // namespace game::scenes
