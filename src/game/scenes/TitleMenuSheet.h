#pragma once
/**
 * @file TitleMenuSheet.h
 * @brief タイトルメニューの表示状態、選択したリンク、画面切り替えの経過時間を管理する。
 */
#include "../../ecs/Entity.h"
#include <DirectXMath.h>
#include <d2d1_1.h>
#include <wrl/client.h>
#include <array>
#include <functional>
#include <string>
#include <vector>

namespace core {
struct GameContext;
}

namespace graphics {
class TextRenderer;
}

namespace game::scenes {

namespace title_cinematic {
struct TitleCinematicRefs;
}

class TitleMenuSheet {
public:
  using CreateEntityFn = std::function<ecs::Entity()>;

  /** @brief 決定後、シーンを切り替えるまでの秒数（白い光が画面を覆い切るところ） */
  static constexpr float kLaunchChangeTime = 1.06f;

  /**
   * @brief リンク、ボタン、検索欄、プレビューのエンティティと表示時刻を設定する。
   * @param tutorialIsNew チュートリアルが未完了なら true（NEW の印を出す）
   */
  void Build(core::GameContext &ctx, const CreateEntityFn &create,
             title_cinematic::TitleCinematicRefs &refs, bool tutorialIsNew);

  /**
   * @brief 選択（ホバー・上下キー）と白い輪、帯の色を更新します。
   * @param interactive false の間は選択を受け付けない（ポップアップ中など）
   * @return キー入力またはプレビューのクリックで決定した項目のアクション名。未決定なら空文字列。
   */
  std::string Update(core::GameContext &ctx, float dt, bool interactive);

  /** @brief 紙ごと出し入れします（コース選択の間は隠す）。 */
  void SetVisible(core::GameContext &ctx, bool visible);

  /** @brief リンクを選んで輪を出します（確認用の撮影から使う）。 */
  void SelectLink(core::GameContext &ctx, int index) { Select(ctx, index); }

  /** @brief マウスが傾斜を補正した紙面またはプレビューの範囲内なら true を返す。 */
  bool ContainsPointer(core::GameContext &ctx) const;

  /** @brief 選択と輪を消します（別画面を重ねる前など）。 */
  void ResetHighlight(core::GameContext &ctx);

  /** @brief 見出し右端の「ノーヒント ON/OFF」の表示を切り替えます。 */
  void SetNoHint(core::GameContext &ctx, bool on);

  /**
   * @brief 決定時の白い光を始めます。
   */
  void BeginLaunch(core::GameContext &ctx);

  /** @brief 導入の時刻の 0 に当たる、ディレクターの演出時刻（ロゴが右上へ退く頃） */
  static constexpr float kIntroAnchor = 16.67f;

  /**
   * @brief 導入の時刻を、ディレクターの時刻に合わせます（演出の最中に毎フレーム呼ぶ）。
   * @param clock kIntroAnchor を 0 とした秒数
   * @param skipped 演出を飛ばされたなら true（紙が開ききった状態へ飛ぶ）
   */
  void SyncIntro(core::GameContext &ctx, float clock, bool skipped);

  /**
   * @brief 演出のあと、導入の時刻を dt 進めます。クリックかキーがあれば飛ばします。
   * @return このフレームで飛ばしたとき true（そのクリック・キーはメニュー操作にしない）
   */
  bool AdvanceIntro(core::GameContext &ctx, float dt);

  /** @brief 導入を飛ばして、紙が開ききった状態にします。 */
  void SkipIntro(core::GameContext &ctx);

  /** @brief メニューの入力受付時刻に達したか、導入をスキップした場合に true を返す。 */
  bool IsReady() const { return m_ready; }

  /**
   * @brief 撮影用: 指定した対象のプレビュー札を出しっぱなしにします。
   * @param index 0 から順にリンク、リンクの数がノーヒント
   */
  void PinPreview(core::GameContext &ctx, int index);

  /** @brief 白い光を進めます。elapsed は決定からの秒数。 */
  void UpdateLaunch(core::GameContext &ctx, float elapsed);

private:
  void CreateSelectionRings(core::GameContext &ctx, const CreateEntityFn &create);
  void RegisterDrawCallbacks(core::GameContext &ctx, const CreateEntityFn &create);
  void CreateLaunchOverlay(core::GameContext &ctx, const CreateEntityFn &create);

  /** @brief ポインター直下のリンク番号を返す。該当するリンクがなければ -1。 */
  int HoveredLink(core::GameContext &ctx) const;
  /** @brief 上下キーで選択を移動し、決定時に選択中のアクション名を返す。 */
  std::string HandleNavigation(core::GameContext &ctx, int hovered);
  void UpdateButtonColors(core::GameContext &ctx, bool interactive);
  void UpdateNoHintSwitch(core::GameContext &ctx, float dt, bool interactive);

  struct Link {
    ecs::Entity button = ecs::NULL_ENTITY; ///< 当たり判定（透明な UIButton）
    ecs::Entity edge = ecs::NULL_ENTITY;   ///< 帯の下の青（角丸ごと下に覗かせて下線にする）
    ecs::Entity face = ecs::NULL_ENTITY;   ///< 帯の面
    ecs::Entity label = ecs::NULL_ENTITY;
    ecs::Entity arrow = ecs::NULL_ENTITY;
    ecs::Entity badge = ecs::NULL_ENTITY; ///< NEW の印（チュートリアルだけ）
    std::string action;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  };
  struct Tag {
    ecs::Entity button = ecs::NULL_ENTITY;
    ecs::Entity face = ecs::NULL_ENTITY;
    std::string action;
  };
  struct Ring {
    ecs::Entity line = ecs::NULL_ENTITY; ///< 白い線
    ecs::Entity glow = ecs::NULL_ENTITY; ///< 線のまわりのにじみ
  };

  /** @brief 導入で時刻に合わせて動かす UIText 1 つ分（時刻は導入の秒数） */
  struct Reveal {
    ecs::Entity entity = ecs::NULL_ENTITY;
    float baseX = 0.0f, baseY = 0.0f;
    float start = 0.0f, duration = 0.5f;
    float offsetX = 0.0f, offsetY = 0.0f;
    bool fadeOnly = false; ///< true の場合は座標を固定し、透明度のみ更新する。
  };
  /** @brief 選択したリンクの見出し、本文、補足文。 */
  struct PreviewInfo;

  /** @param atMouse true ならマウスの位置から輪を出す（キーで選んだときはリンクの右寄り） */
  void Select(core::GameContext &ctx, int index, bool atMouse = false);
  void UpdateRings(core::GameContext &ctx, float dt);

  void SetIntroClock(core::GameContext &ctx, float clock);
  void ApplyIntro(core::GameContext &ctx);
  /** @brief ノーヒントのつまみを、いまの ON/OFF の位置へ置く */
  void PlaceNoHintKnob(core::GameContext &ctx);
  void DrawSearch(graphics::TextRenderer &tr) const;
  /** @brief 見出し「ゴルフ」（検索欄の文字が移ってそのまま見出しになる） */
  void DrawHeading(graphics::TextRenderer &tr) const;
  void DrawLinkShadows(graphics::TextRenderer &tr) const;

  /** @brief 札の対象の数（リンク + ノーヒント） */
  int PreviewCount() const;
  int NoHintTarget() const { return static_cast<int>(m_links.size()); }
  void ShowPreview(int target);
  void HidePreview();
  /** @brief 対象の画面上の外接矩形（傾けた後）。取れなければ false */
  bool TargetScreenBounds(const graphics::TextRenderer &tr, int target, float &left, float &top,
                          float &right, float &bottom) const;
  /** @brief 札の位置と大きさ（札が出ているとき）。arrowY は札の上端から矢印の先までの距離 */
  bool PreviewRect(graphics::TextRenderer &tr, float &x, float &y, float &w, float &h,
                   float &arrowY) const;
  void UpdatePreview(core::GameContext &ctx, float dt, bool interactive, int mouseTarget,
                     std::string &activated);
  void DrawPreview(graphics::TextRenderer &tr) const;
  PreviewInfo MakePreviewInfo(int target) const;

  std::vector<Link> m_links;
  std::vector<Tag> m_tags;
  ecs::Entity m_noHintButton = ecs::NULL_ENTITY;
  ecs::Entity m_noHintTrack = ecs::NULL_ENTITY; ///< スイッチの地
  ecs::Entity m_noHintKnob = ecs::NULL_ENTITY;  ///< スイッチのつまみ
  float m_noHintKnobOffX = 0.0f, m_noHintKnobOnX = 0.0f;
  float m_noHintKnobT = 0.0f; ///< 0 = OFF の位置、1 = ON の位置
  bool m_noHintHovered = false;
  bool m_noHintOn = false;

  std::vector<Reveal> m_reveals;
  ecs::Entity m_searchDraw = ecs::NULL_ENTITY;
  ecs::Entity m_shadowDraw = ecs::NULL_ENTITY;
  ecs::Entity m_headingDraw = ecs::NULL_ENTITY; ///< 見出し「ゴルフ」を描く
  ecs::Entity m_previewDraw = ecs::NULL_ENTITY;
  float m_introClock = 0.0f;     ///< 導入の秒数（kIntroAnchor が 0）
  bool m_introDone = false;      ///< 紙が開ききったか（飛ばした場合も）
  bool m_ready = false;          ///< 操作できるか
  bool m_menuVisible = true;     ///< SetVisible の状態
  float m_headingCenterY = 0.0f; ///< 見出しの行の中央（紙の左上からの距離）
  float m_headingX = 0.0f;       ///< 見出しの文字の左端（紙の左上からの距離）

  struct NoHintRect {
    float x = 0, y = 0, w = 0, h = 0;
  };
  NoHintRect m_noHintRect;
  int m_previewTarget = -1;         ///< 札を出している対象（-1 は出していない）
  float m_previewElapsed = 0.0f;    ///< 出してからの秒数（浮き上がりの進み）
  float m_previewLeaveTime = -1.0f; ///< 外してからの秒数（負なら外れていない）
  bool m_previewOnCard = false;     ///< 前のフレームでマウスが札の上にあったか
  int m_previewLastMouseTarget = -1;
  bool m_previewPinned = false; ///< 撮影用に出しっぱなし
  int m_previewPinTarget = -1;  ///< 撮影用: 操作できるようになったら出す対象
  /// 描画デバイスの世代ごとに保持するジオメトリとブラシ。
  struct DrawCache {
    uint32_t generation = 0xFFFFFFFFu;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry>
        shadowGeo; ///< リンク下の影（幅 1 の形。横へ伸ばして使う）
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> shadowBrush;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> arrowGold,
        arrowPaper; ///< 札の矢印（頂点の高さ 0 の位置）
    Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> picMask; ///< 札の挿絵の上の丸角
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> bodyFade;     ///< 札の本文の最後の行の右の薄れ
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> dots;                 ///< 入力中の点線の下線
  };
  mutable DrawCache m_cache;
  void EnsureCache(graphics::TextRenderer &tr) const;
  mutable bool m_previewLayoutValid = false; ///< 札の本文の行数を測り済みか（描くときに測る）
  mutable int m_previewLayoutTarget = -1;
  mutable int m_previewTextLines = 0; ///< 札の本文の行数（折り返しの結果）
  core::GameContext *m_ctx = nullptr; ///< 描画関数からワールドを読むため

  int m_selected = -1;    ///< 選択中のリンク（-1 は未選択）
  int m_lastHovered = -1; ///< 前のフレームでマウスが指していたリンク
  std::array<Ring, 3> m_rings{};
  float m_ringAge = -1.0f; ///< 輪の再生経過秒（負なら停止中）
  float m_ringCx = 0.0f, m_ringCy = 0.0f;

  std::array<ecs::Entity, 14> m_flashDiscs{};
  ecs::Entity m_flashCover = ecs::NULL_ENTITY;
};

} // namespace game::scenes
