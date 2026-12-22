#pragma once
/**
 * @file MinimapController.h
 * @brief ミニマップの描画更新・全体マップビューのカメラ/UI制御を担当するコントローラー
*/

#include "shotguide/MinimapGuideOverlay.h"
#include "../../ecs/Entity.h"
#include "../../ecs/EntitiesWith.h"
#include "../../ecs/EntityOwner.h"
#include "../components/MeshRenderer.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "../utils/CameraProjection.h"
#include "../systems/MapSys.h"
#include "../utils/MapViewState.h"
#include <DirectXMath.h>
#include <array>
#include <memory>
#include <vector>
#include <string>

namespace core {
class Input;
}
namespace graphics {
class GraphicsDevice;
}
namespace resources {
class ResourceManager;
}
namespace ecs {
class World;
}
namespace game::systems {
class WikiTerrainSystem;
}

namespace game::controllers {

/**
 * @brief ミニマップおよび全体俯瞰マップの制御コントローラー
*/
class MinimapController {
public:
  struct InputPermissions {
    bool openWithM = true;
    bool closeWithM = true;
    bool closeWithEscape = true;
    bool panWithLeftDrag = true;
    bool panWithRightDrag = true;
    bool zoomWithWheel = true;
    bool zoomWithKeys = true;
    bool toggleHelp = true;
    bool recenter = true;
    bool fitCourse = true;
    bool resetZoom = true;
  };

  struct InputActivity {
    uint32_t opened = 0;
    uint32_t closed = 0;
    uint32_t panned = 0;
    uint32_t wheelZoomed = 0;
    uint32_t helpToggled = 0;
  };

  struct Config {
    ecs::Entity cameraEntity;
    ecs::Entity ballEntity;
    float fieldScale = 4.0f;
    /** @brief マップビュー中の座標/距離表示のレイキャストに使う地形システム*/
    game::systems::WikiTerrainSystem *terrain = nullptr;
  };

  /** @brief ミニマップが毎フレーム触る部品です。呼び出しの間だけ使い、持ち続けないこと。*/
  struct Parts {
    explicit Parts(ecs::World &world);

    ecs::EntitiesWith<game::components::UIImage> images;
    ecs::EntitiesWith<game::components::UIText> texts;
    ecs::EntitiesWith<const game::components::Transform> transforms;
    ecs::EntitiesWith<game::components::Skybox> skyboxes;
    game::utils::CameraParts cameras;
    const game::components::GolfGameState *golfState = nullptr;
    const game::components::AimPinState *aimPin = nullptr;
  };

  /** @brief ミニマップを開閉した結果、シーンが行うべきカーソル操作です。*/
  struct MapViewResult {
    /** @brief trueならマウスカーソルを表示して固定を解除する（マップビューを開いたとき）*/
    bool freeCursor = false;
  };

  void Initialize(Config cfg, const graphics::GraphicsDevice &graphics);

  /**
   * @brief ミニマップが生成したEntityと描画資源を破棄します。
   * @param world Entityを破棄するWorldです。
*/
  void Shutdown(ecs::World &world);
  void SetBallEntity(ecs::Entity ballEntity) { m_cfg.ballEntity = ballEntity; }

  /** @brief ミニマップ・マップUIなどのEntityを初期化・登録*/
  void InitializeUI(ecs::World &world);

  // ------------------------------------------------------------------
  // 毎フレーム呼び出し
  // ------------------------------------------------------------------

  /** @brief 右上ミニマップの更新（マーカー等のUI更新と描画リクエストの発行のみ行う）*/
  void UpdateMinimap(const core::Input &input,
                     const graphics::GraphicsDevice &graphics, float dt,
                     float time, const Parts &parts, float fieldWidth,
                     float fieldDepth,
                     const game::guide::ShotGuidePath *guidePath,
                     const game::guide::ShotGuideZone *guideZone);

  /** @brief 右下固定マップ内のスクリーン座標を地表ワールド座標へ変換します。*/
  bool TryGetHudMapWorldPosition(
      ecs::EntitiesWith<const game::components::UIImage> images, int mouseX,
                                 int mouseY, float fieldWidth,
                                 float fieldDepth,
                                 DirectX::XMFLOAT3 &outWorldPosition) const;

  /**
   * @brief レンダーフェーズ内で呼び出し、保留中のミニマップGPU描画を実行する
   * @details BeginFrame後・Skybox/メインメッシュ描画前に呼ばれる想定。マップビュー中はメイン
   *          カメラが俯瞰映像を描画するため、ここではオフスクリーン描画をスキップする。
*/
  void RenderPendingMinimap(
      graphics::GraphicsDevice &graphics, resources::ResourceManager &resource,
      ecs::EntitiesWith<const game::components::Transform,
                        const game::components::MeshRenderer>
          meshes);

  /** @brief 俯瞰マップカメラの更新（マップビュー有効時）*/
  void UpdateMapCamera(float dt,
                       ecs::EntitiesWith<game::components::Transform> cameraTransforms,
                       float fieldWidth, float fieldDepth);

  /** @brief 入力処理（Mキーでトグル、マップビュー時のパン/ズームなど）*/
  MapViewResult ProcessInput(const core::Input &input, float dt, float time,
                             const Parts &parts,
                             game::components::GolfGameState *golfState,
                             int mouseX, int mouseY, float fieldWidth,
                             float fieldDepth, ecs::Entity skyboxEntity,
                             const InputPermissions &permissions);
  /** @brief すべての操作を許可して入力処理を行う（既定引数の {} は Clang でエラーになるため多重定義にしている） */
  MapViewResult ProcessInput(const core::Input &input, float dt, float time,
                             const Parts &parts,
                             game::components::GolfGameState *golfState,
                             int mouseX, int mouseY, float fieldWidth,
                             float fieldDepth, ecs::Entity skyboxEntity) {
    return ProcessInput(input, dt, time, parts, golfState, mouseX, mouseY,
                        fieldWidth, fieldDepth, skyboxEntity,
                        InputPermissions{});
  }

  /** @brief ポインターが旗表示トグル上にあるかを返します。*/
  bool IsPointerOverFlagFilters(int mouseX, int mouseY) const;

  // ------------------------------------------------------------------
  // イベント・状態操作
  // ------------------------------------------------------------------

  /** @brief マップ中心をボール位置に同期*/
  void SyncMapCenterToBall(
      ecs::EntitiesWith<const game::components::Transform> transforms,
      float dt, float fieldWidth, float fieldDepth, bool forceSnap = false);

  /** @brief ページ遷移時などにマップ上のアイコン（リンク穴など）をクリア*/
  void ClearHoleIcons(ecs::World &world);

  /**
   * @brief マップ上のリンク穴アイコンを追加
   * @param refreshFilters false にすると旗表示トグルの更新を省きます。大量に続けて
   *        追加するときは false で追加し、最後に RefreshFlagFilterToggles を呼びます。
   */
  void AddHoleIcon(ecs::World &world, float x, float z,
                   const std::string& linkTarget, bool isTargetHole,
                   bool isPlayableHole = true, int hopsToTarget = -1,
                   bool refreshFilters = true);

  /** @brief 追加済みのアイコンに合わせて旗表示トグルを更新します。*/
  void RefreshFlagFilterToggles(ecs::World &world);

  /**
   * @brief 経路評価後のホールアイコン情報を更新します。
   * @details 物理ホール生成後に距離計算が完了するため、マップ表示も後追いで同期します。
*/
  void UpdateHoleIconEvaluation(const std::string& linkTarget,
                                bool isPlayableHole,
                                int hopsToTarget);

  /** @brief マップビュー状態のトグル*/
  MapViewResult ToggleMapView(const Parts &parts,
                              game::components::GolfGameState *golfState,
                              ecs::Entity skyboxEntity);

  /**
   * @brief トップビュー上に着弾点プレビュー(中心マーカー+ばらつき範囲円)を
   * 表示・更新する。マップビューが無効な間は描画されない。
   * @param landingCenter 着弾(最終静止)予測位置のワールド座標
   * @param dispersionRadius ばらつき範囲の半径(ワールド単位)
   * @param visible 表示するかどうか
*/
  void SetLandingPreview(
      ecs::EntitiesWith<game::components::UIText> texts,
                        const DirectX::XMFLOAT3 &landingCenter,
                        float dispersionRadius, bool visible);

  /** @brief 現在マップビュー状態かどうか*/
  bool IsMapView() const { return m_isMapView; }
  const InputActivity& GetInputActivity() const { return m_inputActivity; }
  void* GetMapSRV() const {
    if (!m_minimapRenderer) {
      return nullptr;
    }
    return m_minimapRenderer->GetSRV();
  }

  /** @brief ミニマップUI全体の表示/非表示切り替え（ロード中は非表示にするため）*/
  void SetVisible(const Parts &parts, bool visible);

  /** @brief 通常HUDミニマップへフェード透明度を適用します。*/
  void SetHudOpacity(const Parts &parts, float opacity);

  /** @brief チュートリアルで許可する操作だけをマップ内ヘルプへ表示します。*/
  void SetTutorialHelpMode(
      ecs::EntitiesWith<game::components::UIText> texts, bool enabled);

  // ------------------------------------------------------------------
  // Getter / Setter
  // ------------------------------------------------------------------

  float GetMapZoom() const { return m_mapZoom; }
  void SetMapZoom(float zoom) { m_mapZoom = zoom; m_targetMapZoom = zoom; }

private:
  /**
   * @brief 入力によるマップビューの終了処理をまとめて行います。
   * @param reason ログに出す終了理由(押されたキー名など)
  */
  MapViewResult CloseMapViewByInput(const Parts &parts,
                                    game::components::GolfGameState *golfState,
                                    ecs::Entity skyboxEntity, const char *reason);

  Config m_cfg;

  // 俯瞰マップビュー
  float m_mapZoom = 1.0f;
  DirectX::XMFLOAT2 m_mapCenter = {0.0f, 0.0f};
  float m_minMapZoom = 0.005f;
  const float m_baseMaxMapZoom = 15.0f;
  float m_maxMapZoom = m_baseMaxMapZoom;
  float m_mapFollowLerp = 8.0f;
  bool m_isMapView = false;
  game::utils::MapViewSkyboxState m_mapViewSkyboxState;

  // マップビューUX強化
  float m_targetMapZoom = 1.0f;
  DirectX::XMFLOAT2 m_mapPanVelocity = {0.0f, 0.0f};
  float m_lastMapClickTime = 0.0f;
  int m_lastMapClickX = 0;
  int m_lastMapClickY = 0;
  float m_mapBoundaryHitTime = 0.0f;
  float m_markerPulseTimer = 0.0f;
  bool m_mapHelpVisible = false;
  float m_mapHelpFadeAlpha = 0.0f; ///< 操作ヘルプパネルのフェード中の不透明度
  InputActivity m_inputActivity;
  bool m_isVisible = true; ///< HUDの表示状態です。ロード中の更新再表示を防ぎます。

  int m_prevMouseX = 0;
  int m_prevMouseY = 0;

  // ミニマップ（右上常時表示）
  std::unique_ptr<game::systems::MapSys> m_minimapRenderer;
  game::systems::MapRenderParams m_pendingMinimapParams; ///< 次回RenderPendingMinimapで使う最新パラメータ
  bool m_minimapRenderPending = false; ///< オフスクリーン描画の要求フラグ

  // 変化駆動レンダリング：前回実際にオフスクリーン描画した時点のパラメータ。
  // 意味のある変化（初回表示・ページ/フィールド変更・中心移動・ズーム/表示範囲変化）
  // がない限り、GPU再描画は要求しない。
  bool m_minimapHasRenderedOnce = false;
  DirectX::XMFLOAT3 m_lastRenderedCenter = {0.0f, 0.0f, 0.0f};
  float m_lastRenderedZoom = -1.0f;
  float m_lastRenderedFieldWidth = -1.0f;
  float m_lastRenderedFieldDepth = -1.0f;
  float m_lastRenderedSpan = -1.0f;
  float m_pendingFieldWidth = 0.0f;  ///< 直近のUpdateMinimap呼び出し時のfieldWidth
  float m_pendingFieldDepth = 0.0f;  ///< 直近のUpdateMinimap呼び出し時のfieldDepth

  // ページ/地形の内容識別（寸法が同一でも新しい記事に地形が再構築された場合に
  // ミニマップを確実に再描画させるため）。GolfGameState::moveCountはページ遷移
  // のたびに単調増加するため、これをそのまま識別子として利用する。
  int m_lastRenderedMoveCount = -1;
  int m_pendingMoveCount = -1;

  ecs::Entity m_minimapEntity = UINT32_MAX;
  ecs::Entity m_minimapMarkerEntity = UINT32_MAX;      ///< 自ボール用内側ドットマーカー（●）
  ecs::Entity m_minimapBallIconEntity = UINT32_MAX;    ///< 自ボール用画像アイコンです。
  ecs::Entity m_minimapPulseMarkerEntity = UINT32_MAX; ///< 自ボール用外側パルスサークル（○）
  ecs::Entity m_aimPinMarkerEntity = UINT32_MAX;       ///< エイムピン(中クリック設置)用マーカー
  game::guide::MinimapGuideOverlay m_guideOverlay; ///< ショット予測（流れる破線・着地点・静止点）
  ecs::Entity m_minimapHelpEntity = UINT32_MAX;
  ecs::Entity m_minimapKeyHintEntity = UINT32_MAX;     ///< マップ切替用Mキー画像
  ecs::Entity m_mapViewportBoundsEntity = UINT32_MAX;  ///< マップビューの表示範囲枠
  ecs::Entity m_holeHoverLabelEntity = UINT32_MAX;

  static constexpr size_t kFlagFilterCount = 6;
  struct FlagFilterToggle {
    ecs::Entity entity = UINT32_MAX;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    size_t filterIndex = 0;
    std::wstring label;
  };
  ecs::Entity m_flagFilterDropdownEntity = UINT32_MAX;
  float m_flagFilterDropdownX = 0.0f;
  float m_flagFilterDropdownY = 0.0f;
  float m_flagFilterDropdownWidth = 0.0f;
  float m_flagFilterDropdownHeight = 0.0f;
  bool m_flagFilterDropdownOpen = false;
  std::vector<FlagFilterToggle> m_flagFilterToggles;
  // ページ移動では維持し、ゲームシーン再生成時だけこの初期値へ戻す。
  std::array<bool, kFlagFilterCount> m_flagFilterEnabled = {
      true, true, false, false, false, false};
  std::array<bool, kFlagFilterCount> m_flagFilterAvailable = {};

  /** @brief 旗の存在数・選択状態をトグル表示へ反映します。*/
  void UpdateFlagFilterToggles(
      ecs::EntitiesWith<game::components::UIText> texts,
      const game::components::GolfGameState *golfState);

  // 着弾点プレビュー(トップビュー専用)
  ecs::Entity m_landingPreviewRangeEntity = UINT32_MAX;  ///< ばらつき範囲円（大きな○）
  ecs::Entity m_landingPreviewCenterEntity = UINT32_MAX; ///< 着弾中心マーカー
  bool m_landingPreviewVisible = false;
  DirectX::XMFLOAT3 m_landingPreviewCenter = {0.0f, 0.0f, 0.0f};
  float m_landingPreviewRadius = 0.0f;

  // マップビュー追加UI
  ecs::Entity m_mapZoomIndicatorBg = UINT32_MAX;
  ecs::Entity m_mapZoomIndicatorText = UINT32_MAX;
  ecs::Entity m_mapCoordText = UINT32_MAX;
  ecs::Entity m_mapDistanceText = UINT32_MAX;
  ecs::Entity m_mapHelpPanelBg = UINT32_MAX;
  ecs::Entity m_mapHelpTitle = UINT32_MAX;
  std::vector<ecs::Entity> m_mapHelpLines;

  float m_mapOpenHintTimer = 0.0f; ///< マップ開始時の操作ヒント表示タイマー
  ecs::Entity m_mapOpenHintBg = UINT32_MAX; ///< 操作ヒント背景UI
  ecs::Entity m_mapOpenHintText = UINT32_MAX; ///< 操作ヒントテキストUI


  struct MapHoleIcon {
    ecs::Entity iconEntity;
    DirectX::XMFLOAT2 worldPos;
    std::string linkTarget;
    bool isTarget;
    bool isPlayable;
    int hopsToTarget;
  };
  std::vector<MapHoleIcon> m_mapHoleIcons;
  ecs::EntityOwner m_entityOwner;
};

} // namespace game::controllers
