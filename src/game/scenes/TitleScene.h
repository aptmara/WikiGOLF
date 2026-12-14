#pragma once
/**
 * @file TitleScene.h
 * @brief タイトル画面シーン（WIKI GOLF 3Dスタイル）
*/

#ifdef WIKIGOLF_DEBUG_TOOLS
#include "../devtools/DebugTitleInspector.h"
#endif
#include "../../core/Scene.h"
#include "../../ecs/Entity.h"
#include "../../graphics/TextStyle.h"
#include "title_cinematic/TitleGlobeSpin.h"
#include "title_cinematic/TitleCinematicTerrain.h"
#include <DirectXMath.h>
#include <array>
#include <atomic>
#include <vector>
#include <string>
#include <utility>
#include <future>
#include <memory>
#include "../../graphics/VideoPlayer.h"

namespace game::scenes {

namespace title_cinematic {
class TitleCinematicDirector;
class TitleMenuTouch;
class TitleMenuRobot;
}
class TitleMenuSheet;

/** @brief ロゴ、コース上の導入、メニュー、コース選択の状態を管理する。 */
class TitleScene : public core::Scene {
public:
  enum class Entry { Opening, ReturnToMenu };
  TitleScene();
  explicit TitleScene(Entry entry);
  ~TitleScene() override;
  /** @param startupNotice メニュー表示時にポップアップで知らせる文章 */
  explicit TitleScene(std::wstring startupNotice);

  const char *GetName() const override { return "TitleScene"; }

  void OnEnter(core::GameContext &ctx) override;
  void OnUpdate(core::GameContext &ctx) override;
  void Render(core::GameContext &ctx) override;
  void RenderOffscreen(core::GameContext &ctx) override;
  void OnExit(core::GameContext &ctx) override;

private:
#ifdef WIKIGOLF_DEBUG_TOOLS
  friend class game::debug::DebugTitleInspector;
  game::debug::DebugTitleInspector m_titleInspector;
#endif
  static constexpr const char *kIntroAudioLabel = "title_intro_video_audio";
  static constexpr const char *kFlyoverAudioLabel = "title_flyover_wind";

  ecs::Entity m_cameraEntity  = 0; /**< カメラ*/
  ecs::Entity m_skyboxEntity  = 0; /**< スカイボックス*/
  ecs::Entity m_floorEntity = ecs::NULL_ENTITY; /**< ゴルフコース地面*/
  ecs::Entity m_globeEntity   = 0; /**< パズル地球儀*/
  ecs::Entity m_teeLoEntity   = 0; /**< ティー台・支柱（下）*/
  ecs::Entity m_teeHiEntity   = 0; /**< ティー台・カップ（上）*/
  ecs::Entity m_flagEntity    = 0; /**< 旗*/
  ecs::Entity m_shadowFocusEntity = 0; /**< シャドウマップ注視点*/


  float m_time = 0.0f;

  ecs::Entity m_popupBgEntity = 0;
  ecs::Entity m_popupTextEntity = 0;
  float m_popupTimer = 0.0f;
  float m_popupDuration = 2.0f;
  std::wstring m_startupNotice;

  enum class TitleState { IntroVideo, Flyover, MainMenu, CourseSelect };
  Entry m_entry = Entry::Opening;
  TitleState m_state = TitleState::IntroVideo;

  std::unique_ptr<graphics::VideoPlayer> m_videoPlayer;
  float m_introFadeTime = 0.0f;
  bool m_firstFlyoverFrame = false;
  struct StartupData {
    title_cinematic::TitleTerrainLayout layout;
    systems::TerrainData terrain;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sky;
    std::shared_ptr<title_cinematic::TitleMenuRobot> robot;
  };
  std::future<StartupData> m_startupLoadTask;
  size_t m_nextStartupMesh = 0;
  void LoadNextStartupMesh(core::GameContext &ctx);
  float m_postFlyoverTime = 0.0f;
  std::unique_ptr<title_cinematic::TitleCinematicDirector> m_cinematicDirector;
  void UpdateFlyover(core::GameContext &ctx, float dt);

  struct StartConnectionState {
    std::atomic_bool completed = false;
    std::string title;
  };
  std::shared_ptr<StartConnectionState> m_startConnectionState;
  bool m_startConnectionChecking = false; /**< 通常スタート前の接続確認中かどうか*/
  float m_startConnectionElapsed = 0.0f;  /**< 通常スタート接続確認の経過秒数*/
  bool m_oniMode = false;
  /** @brief メニューの「記事ページ」（リンクの帯・白い輪・決定時の白い光）*/
  std::unique_ptr<TitleMenuSheet> m_menuSheet;
  /** @brief メニュー中にマウスで芝と木に触れる遊び（メニューに入ったときに作る） */
  std::unique_ptr<title_cinematic::TitleMenuTouch> m_menuTouch;
  /** @brief 導入で使うモデルとメニューのロボットを保持する。 */
  std::shared_ptr<title_cinematic::TitleMenuRobot> m_menuRobot;
  /** @brief マウスで回せる地球儀の向き（メニューに入ったときに導入の終わりの向きを引き継ぐ） */
  title_cinematic::TitleGlobeSpin m_globeSpin;
  /**
   * @brief 地球儀の回転と、芝と木に触れる遊びを 1 フレーム進めます。
   * @param pointerActive マウスで地球儀・芝・木に触れてよいとき true
   * @param grabAllowed 地球儀をつかんでいる間は紙の上へ出ても回し続けてよいとき true
   */
  void UpdateMenuTouch(core::GameContext &ctx, bool pointerActive, bool grabAllowed = false);
#ifdef WIKIGOLF_DEBUG_TOOLS
  /** @brief 撮影用（WIKIGOLF_TITLE_DEBUG_GLOBE）に、地球儀をなでるマウス位置を返します。 */
  bool DebugGlobePointer(core::GameContext &ctx, float &outX, float &outY) const;

#endif
  enum class PendingLaunch { None, NewGame, Daily, Tutorial };
  PendingLaunch m_pendingLaunch = PendingLaunch::None;
  float m_launchElapsed = 0.0f;

  /** @brief メニューの action を実行します（クリックと Enter キーの共通処理）。*/
  void HandleMenuAction(core::GameContext &ctx, const std::string &action,
                        bool &startDailyChallenge, bool &startTutorial,
                        bool &exitGame);

  /** @brief 打ち出し演出を経たあとの、実際のシーン切り替えを行います。*/
  void ExecuteLaunch(core::GameContext &ctx, PendingLaunch launch);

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
  bool m_debugLaunchChecked = false;     /**< WIKIGOLF_TITLE_DEBUG_LAUNCH を読み済みか */

  /**
   * @brief 計測用に、環境変数のページでコース選択を確認まで進めます。
   * @param ctx ゲームコンテキスト
*/
  void TryDebugCourseAutoStart(core::GameContext& ctx);
#endif
};

} // namespace game::scenes
