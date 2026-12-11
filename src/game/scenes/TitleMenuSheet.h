#pragma once
/**
 * @file TitleMenuSheet.h
 * @brief タイトルメニューの「記事ページ」1 枚（改善案 1）と、決定時の白い光（改善案 2）
 *
 * 見た目と動きは改善案の HTML 試作（1280×720 に換算）をそのまま写している。
 *   - 紙: 演出の記事ページと同じクリーム色・金の縁。見出し「ゴルフ」、ミッション行、
 *         リンクの帯 5 本（青い帯・下線・右の三角）、タグ（実績・ランキング・感想・終了）
 *   - 選ぶと、演出でリンクに当たったときと同じ白い輪が 3 重に広がる
 *   - 決定すると、ティーの Wiki 球の位置から白い光が円く広がって画面を覆い、
 *     行き先の一言が出てから切り替わる（球を打つ 3D 側は TitleCinematicDirector）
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
   * @brief 紙と中身を作り、出現の振り付けを refs に登録します。
   * @param tutorialIsNew チュートリアルが未完了なら true（NEW の印を出す）
   */
  void Build(core::GameContext &ctx, const CreateEntityFn &create,
             title_cinematic::TitleCinematicRefs &refs, bool tutorialIsNew);

  /**
   * @brief 選択（ホバー・上下キー）と白い輪、帯の色を更新します。
   * @param interactive false の間は選択を受け付けない（ポップアップ中など）
   * @return Enter / Space で決定した項目の action（なければ空）
   */
  std::string Update(core::GameContext &ctx, float dt, bool interactive);

  /** @brief 紙ごと出し入れします（コース選択の間は隠す）。 */
  void SetVisible(core::GameContext &ctx, bool visible);

  /** @brief リンクを選んで輪を出します（確認用の撮影から使う）。 */
  void SelectLink(core::GameContext &ctx, int index) { Select(ctx, index); }

  /** @brief マウスが紙の上にあるか（紙は傾いているので、傾ける前の紙の上で調べる） */
  bool ContainsPointer(core::GameContext &ctx) const;

  /** @brief 選択と輪を消します（別画面を重ねる前など）。 */
  void ResetHighlight(core::GameContext &ctx);

  /** @brief ミッション行の「ノーヒント ON/OFF」の表示を切り替えます。 */
  void SetNoHint(core::GameContext &ctx, bool on);

  /**
   * @brief 決定時の白い光を始めます。
   */
  void BeginLaunch(core::GameContext &ctx);

  /** @brief 導入の時刻の 0 に当たる、ディレクターの演出時刻（ロゴが右上へ退く頃） */
  static constexpr float kIntroAnchor = 16.67f;  // ロゴが退ききる 16.72 の 0.05 秒前（検索欄はロゴが退いてから出す）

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

  /** @brief メニューを操作できる状態か（導入が終わったか） */
  bool IsReady() const { return m_ready; }

  /**
   * @brief 撮影用: 指定した対象のプレビュー札を出しっぱなしにします。
   * @param index 0 から順にリンク、リンクの数がノーヒント
   */
  void PinPreview(core::GameContext &ctx, int index);

  /** @brief 白い光を進めます。elapsed は決定からの秒数。 */
  void UpdateLaunch(core::GameContext &ctx, float elapsed);

private:
  struct Link {
    ecs::Entity button = ecs::NULL_ENTITY;    ///< 当たり判定（透明な UIButton）
    ecs::Entity edge = ecs::NULL_ENTITY;      ///< 帯の下の青（角丸ごと下に覗かせて下線にする）
    ecs::Entity face = ecs::NULL_ENTITY;      ///< 帯の面
    ecs::Entity label = ecs::NULL_ENTITY;
    ecs::Entity arrow = ecs::NULL_ENTITY;
    ecs::Entity badge = ecs::NULL_ENTITY;     ///< NEW の印（チュートリアルだけ）
    std::string action;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  };
  struct Tag {
    ecs::Entity button = ecs::NULL_ENTITY;
    ecs::Entity face = ecs::NULL_ENTITY;
    std::string action;
  };
  struct Ring {
    ecs::Entity line = ecs::NULL_ENTITY;  ///< 白い線
    ecs::Entity glow = ecs::NULL_ENTITY;  ///< 線のまわりのにじみ
  };

  /** @brief 導入で時刻に合わせて動かす UIText 1 つ分（時刻は導入の秒数） */
  struct Reveal {
    ecs::Entity entity = ecs::NULL_ENTITY;
    float baseX = 0.0f, baseY = 0.0f;
    float start = 0.0f, duration = 0.5f;
    float offsetX = 0.0f, offsetY = 0.0f;
    bool cssEase = false;  ///< true なら CSS の ease で現れる（紙の面）
  };
  /** @brief プレビュー札の中身（見本の LINKS） */
  struct PreviewInfo;

  /** @param atMouse true ならマウスの位置から輪を出す（キーで選んだときはリンクの右寄り） */
  void Select(core::GameContext &ctx, int index, bool atMouse = false);
  void UpdateRings(core::GameContext &ctx, float dt);

  // 導入（検索から紙が開く）
  void SetIntroClock(core::GameContext &ctx, float clock);
  void ApplyIntro(core::GameContext &ctx);
  /** @brief ノーヒントのつまみを、いまの ON/OFF の位置へ置く */
  void PlaceNoHintKnob(core::GameContext &ctx);
  void DrawSearch(graphics::TextRenderer &tr) const;
  /** @brief 見出し「ゴルフ」（検索欄の文字が移ってそのまま見出しになる） */
  void DrawHeading(graphics::TextRenderer &tr) const;
  void DrawLinkShadows(graphics::TextRenderer &tr) const;

  // プレビュー札
  /** @brief 札の対象の数（リンク + ノーヒント） */
  int PreviewCount() const;
  int NoHintTarget() const { return static_cast<int>(m_links.size()); }
  void ShowPreview(int target);
  void HidePreview();
  /** @brief 対象の画面上の外接矩形（傾けた後）。取れなければ false */
  bool TargetScreenBounds(const graphics::TextRenderer &tr, int target, float &left,
                          float &top, float &right, float &bottom) const;
  /** @brief 札の位置と大きさ（札が出ているとき）。arrowY は札の上端から矢印の先までの距離 */
  bool PreviewRect(graphics::TextRenderer &tr, float &x, float &y, float &w, float &h,
                   float &arrowY) const;
  void UpdatePreview(core::GameContext &ctx, float dt, bool interactive,
                     int mouseTarget, std::string &activated);
  void DrawPreview(graphics::TextRenderer &tr) const;
  PreviewInfo MakePreviewInfo(int target) const;

  std::vector<ecs::Entity> m_all;  ///< 出し入れ用に、紙を構成する全 UIText
  std::vector<Link> m_links;
  std::vector<Tag> m_tags;
  ecs::Entity m_noHintButton = ecs::NULL_ENTITY;
  ecs::Entity m_noHintTrack = ecs::NULL_ENTITY;  ///< スイッチの地
  ecs::Entity m_noHintKnob = ecs::NULL_ENTITY;   ///< スイッチのつまみ
  float m_noHintKnobOffX = 0.0f, m_noHintKnobOnX = 0.0f;
  float m_noHintKnobT = 0.0f;      ///< 0 = OFF の位置、1 = ON の位置
  bool m_noHintHovered = false;
  bool m_noHintOn = false;

  // --- 導入 ---
  std::vector<Reveal> m_reveals;
  ecs::Entity m_heading = ecs::NULL_ENTITY;  ///< 見出し「ゴルフ」（検索欄の文字が移ってから現れる）
  ecs::Entity m_searchDraw = ecs::NULL_ENTITY;
  ecs::Entity m_shadowDraw = ecs::NULL_ENTITY;
  ecs::Entity m_headingDraw = ecs::NULL_ENTITY;  ///< 見出し「ゴルフ」を描く
  ecs::Entity m_previewDraw = ecs::NULL_ENTITY;
  float m_introClock = 0.0f;   ///< 導入の秒数（kIntroAnchor が 0）
  bool m_introDone = false;    ///< 紙が開ききったか（飛ばした場合も）
  bool m_ready = false;        ///< 操作できるか
  bool m_menuVisible = true;   ///< SetVisible の状態
  float m_headingCenterY = 0.0f; ///< 見出しの行の中央（紙の左上からの距離）
  float m_headingX = 0.0f;       ///< 見出しの文字の左端（紙の左上からの距離）

  // --- プレビュー札 ---
  struct NoHintRect { float x = 0, y = 0, w = 0, h = 0; };
  NoHintRect m_noHintRect;
  int m_pvShown = -1;          ///< 札を出している対象（-1 は出していない）
  float m_pvAge = 0.0f;        ///< 出してからの秒数（浮き上がりの進み）
  float m_pvLeave = -1.0f;     ///< 外してからの秒数（負なら外れていない）
  bool m_pvOnCard = false;     ///< 前のフレームでマウスが札の上にあったか
  int m_pvLastMouseTarget = -1;
  bool m_pvPinned = false;     ///< 撮影用に出しっぱなし
  int m_pvPinTarget = -1;      ///< 撮影用: 操作できるようになったら出す対象
  /// 毎フレーム作らないための、描画資源の作り置き（デバイスが替わったら ResourceGeneration で作り直す）
  struct DrawCache {
    uint32_t generation = 0xFFFFFFFFu;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> shadowGeo;            ///< リンク下の影（幅 1 の形。横へ伸ばして使う）
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> shadowBrush;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> arrowGold, arrowPaper; ///< 札の矢印（頂点の高さ 0 の位置）
    Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> picMask;   ///< 札の挿絵の上の丸角
    Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> thumbMask; ///< 候補の 52px サムネイルの丸角
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> bodyFade;       ///< 札の本文の最後の行の右の薄れ
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> dots;                   ///< 入力中の点線の下線
  };
  mutable DrawCache m_cache;
  void EnsureCache(graphics::TextRenderer &tr) const;
  mutable bool m_pvLayoutValid = false;   ///< 札の本文の行数を測り済みか（描くときに測る）
  mutable int m_pvLayoutTarget = -1;
  mutable int m_pvTextLines = 0;          ///< 札の本文の行数（折り返しの結果）
  core::GameContext *m_ctx = nullptr;     ///< 描画関数からワールドを読むため

  int m_selected = -1;           ///< 選択中のリンク（-1 は未選択）
  int m_lastHovered = -1;        ///< 前のフレームでマウスが指していたリンク
  std::array<Ring, 3> m_rings{};
  float m_ringAge = -1.0f;       ///< 輪の再生経過秒（負なら停止中）
  float m_ringCx = 0.0f, m_ringCy = 0.0f;

  // 決定時の白い光
  std::array<ecs::Entity, 14> m_flashDiscs{};
  ecs::Entity m_flashCover = ecs::NULL_ENTITY;
};

} // namespace game::scenes
