#pragma once
#include "../systems/DailyChallengeRules.h"
#include "../utils/ArticleRoute.h"
/**
 * @file WikiComponents.h
 * @brief WikiPinball固有のコンポーネント定義
*/

#include "../systems/TerrainGenerator.h"
#include "../systems/WikiClient.h"
#include "../systems/WikiShortestPath.h"
#include "../utils/GolfCupPhysics.h"
#include <DirectXMath.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace game::scenes {
struct PageDataAsyncResult;
} // namespace game::scenes

namespace game::components {

// ... (existing structs)

/**
 * @brief 地形コライダー
 * ハイトマップデータを保持し、詳細な衝突判定に使用する。
*/
struct TerrainCollider {
  std::shared_ptr<game::systems::TerrainData> data;
};

/**
 * @brief Wikiの見出し（障害物）コンポーネント
 * リンク先記事への遷移に使用
*/
struct Heading {
  int maxHealth = 3;       ///< 最大耐久値
  int currentHealth = 3;   ///< 現在の耐久値
  std::string textSnippet; ///< 表示するテキスト内容
  std::string fullText;    ///< 完全なテキスト
  std::string linkTarget;  ///< リンク先記事タイトル（空の場合はリンクではない）
  uint32_t textEntityId = 0; ///< 対応するテキストUIのEntity ID
  bool isDestroyed = false;  ///< 破壊済みフラグ
};

/**
 * @brief 壁タグコンポーネント
*/
struct Wall {};

/**
 * @brief 地形オブジェクトタグ（フロア、装飾など）
 * シーン遷移時に手動削除するために使用
*/
struct TerrainObject {};

/**
 * @brief カメラとボールの間に入ったら薄くする物体
 * @details 同じ group の部品(木の幹と葉など)はまとめて同じだけ薄くします。
 * 描画はロボットと同じドット状ディザーフェードを使います。
*/
struct CameraOcclusionFade {
  uint32_t group = 0;     ///< まとめて薄くする部品の組番号
  float baseAlpha = 1.0f; ///< フェード前の本来の不透明度
  float fadeAlpha = 1.0f; ///< 遮蔽による現在の描画率
};

/**
 * @brief バリア接触エフェクト（波紋）
*/
struct RippleEffect {
  float timer = 0.0f;
  float duration = 0.5f;
  float maxScale = 5.0f;
  float initialAlpha = 0.5f;
};

/**
 * @brief ゲーム状態をシステム間で共有するためのグローバルデータ
*/
struct WikiGameState {
  uint32_t scoreEntity = 0;  ///< スコア表示UIエンティティ
  uint32_t infoEntity = 0;   ///< 情報表示UIエンティティ
  uint32_t headerEntity = 0; ///< ヘッダー表示UIエンティティ
  uint32_t introEntity = 0;  ///< 記事概要表示UIエンティティ
  int score = 0;             ///< 現在のスコア
  int headingsUnlocked = 0;  ///< アンロック済み見出し数
  std::string currentPage;   ///< 現在の記事タイトル
  std::string currentIntro;  ///< 現在の記事概要
  std::string targetPage;    ///< 目的の記事タイトル
  std::string pendingLink;   ///< 遷移待ちリンク（↑キーで遷移）
  int moveCount = 0;         ///< 遷移回数
  int lives = 3;             ///< 残機
  bool gameCleared = false;  ///< クリアフラグ
};

/**
 * @brief WikiGolf初期化用グローバルデータ
 * LoadingSceneで非同期ロードしたデータをWikiGolfSceneへ渡すために使用
*/
struct WikiGlobalData {
  std::unique_ptr<game::systems::WikiShortestPath> pathSystem;
  std::string startPage;
  std::string targetPage;
  int targetPageId = -1;
  /**
   * @brief ラウンドパーの元になる、最短経路でプレイする記事のコース奥行の合計(m)。
   * @details ゴール記事はプレイしないので含めない。負なら不明。
  */
  float parCourseLength = -1.0f;
  /** @brief 最短経路でプレイする記事数(ゴール記事を除く。0=不明)。*/
  int parArticleCount = 0;
  /** @brief スタートからゴールまでの最短リンク数(-1=不明)。*/
  int shortestHops = -1;
  bool isUserOverride = false;
  bool isDailyChallenge = false;
  bool isOniMode = false;
  std::uint32_t dailyChallengeSeed = 0;

  // 固定の記事データ (チュートリアルのように通信せずに始める場合に使用)
  bool hasCachedData = false;
  std::vector<game::WikiLink> cachedLinks;
  std::string cachedExtract;

  /** @brief LoadingSceneで取得まで済ませた開始記事（HTML・画像を含む。無ければ空）。*/
  std::shared_ptr<game::scenes::PageDataAsyncResult> preloadedStartPage;

  // 目的記事の代表サムネイル（LoadingSceneでデコード済み、ゴール看板表示用）
  std::vector<uint8_t> targetThumbnailPixelsBGRA;
  uint32_t targetThumbnailWidth = 0;
  uint32_t targetThumbnailHeight = 0;
};

/**
 * @brief ゴールホールコンポーネント
*/
struct GoalHole {
  bool isOpen = false;    ///< 開放状態
  std::string targetPage; ///< 遷移先のページ名
};

/**
 * @brief ピンボールのボール識別用タグ
*/
struct PinballBall {
  bool active = true; ///< アクティブ状態
};

/**
 * @brief フリッパーコンポーネント
*/
struct Flipper {
  enum Side { Left, Right };
  Side side;                 ///< 左右の識別
  float maxAngle = 45.0f;    ///< 最大回転角 (度)
  float currentParam = 0.0f; ///< 現在の動作パラメータ (0.0 - 1.0)
  float turnSpeed = 10.0f;   ///< 回転速度
};

/**
 * @brief 3Dワールド座標に追従するUIラベル
*/
struct World3DLabel {
  DirectX::XMFLOAT3 worldPos = {0, 0, 0}; ///< ワールド座標
  uint32_t uiTextEntity = 0;              ///< 紐づくUITextエンティティ
  float offsetY = 0.0f;                   ///< Y軸オフセット
  bool visible = true;                    ///< 表示フラグ
};

/**
 * @brief 地形マテリアル種別
*/
enum class TerrainMaterial : uint8_t {
  Fairway = 0,
  Rough = 1,
  Bunker = 2,
  Green = 3,
  Ice = 4,   ///< 極地テーマ用（低摩擦）
  Water = 5, ///< 海洋テーマ用（停止時OB）
  Lava = 6,  ///< 火山テーマ用（OB扱い）
  Stone = 7, ///< 中世/遺跡テーマ用（高反発）
  None = 255
};

/**
 * @brief 地形マテリアルを、マテリアルマップ（uint8_t）に格納する番号へ変換します。
 * @param material 変換する地形マテリアル
 * @return マテリアルマップの番号
*/
constexpr uint8_t ToMaterialId(TerrainMaterial material) {
  return static_cast<uint8_t>(material);
}

/**
 * @brief 停止したボールをOB扱いにする地形か判定します。
 * @param material 判定対象の地形マテリアル
 * @return OB扱いする場合はtrue
*/
inline bool IsOutOfBoundsTerrainMaterial(TerrainMaterial material) {
  return material == TerrainMaterial::Water || material == TerrainMaterial::Lava;
}

/**
 * @brief ゴルフゲーム状態
*/
struct GolfGameState {
  // UI エンティティ (従来)
  uint32_t ballEntity = 0;        ///< ボールエンティティ

  // === 提案1: ブラウザ風HUD ===

  // === 提案2: 風カード ===

  // === 提案5: ショットパネル ===

  std::string currentPage; ///< 現在の記事
  std::string targetPage;  ///< 目的記事
  int targetPageId = -1;   ///< 目的記事ID

  // 経路履歴
  std::vector<std::string> pathHistory; ///< 訪問した記事の履歴
  std::vector<game::utils::ArticleVisit> visitedRoute;
  bool returningToPreviousPage = false;

  float fieldWidth = 80.0f;  ///< フィールド幅（最小80）
  float fieldDepth = 120.0f; ///< フィールド奥行（最小120）

  // 風システム
  DirectX::XMFLOAT2 windDirection = {1.0f, 0.0f}; ///< 風向き（正規化）
  float windSpeed = 0.0f;                         ///< 風速（m/s）

  int shotCount = 0;        ///< この記事での打数(記事を移ると0に戻る)
  int totalShotCount = 0;   ///< ラウンド通算の打数(OB罰打込み)
  int par = 5;              ///< この記事からゴールまでのリンク数+1(経路案内用)
  /**
   * @brief ラウンドパー。ラウンド開始時に1回だけ決め、途中で変えない。
   * @details 最短経路でプレイする記事のコース長 ÷ (ドライバー飛距離×0.8)。
   *          0なら不明(経路やリンクグラフが無い)。
  */
  int roundPar = 0;
  int shortestHops = -1;    ///< スタートからゴールまでの最短リンク数(-1=不明)
  int moveCount = 0;        ///< 遷移回数
  float elapsedTimeSeconds = 0.0f; ///< デイリーチャレンジの経過時間
  bool isDailyChallenge = false; ///< デイリーチャレンジ中か
  std::uint32_t dailySeed = 0;   ///< デイリーの日付seed(0=デイリーでない/不明)
  /** @brief デイリーをランキングに載せない理由(None ならランキングへ送る)。*/
  game::systems::DailyPracticeReason dailyPracticeReason =
      game::systems::DailyPracticeReason::None;
  bool isFreePlay = false;  ///< 自由入力（スタート/ゴール記事を手動指定）で開始したか
  bool isOniMode = false;   ///< リンク距離の視覚的な手掛かりを隠すか
  bool gameCleared = false; ///< クリアフラグ
  bool canShoot = true;     ///< ショット可能か

  // 環境状態（エフェクト用）
  TerrainMaterial currentMaterial = TerrainMaterial::Fairway;
  float currentBallSpeed = 0.0f;
  bool isBallGrounded = false;
  float rollingFrictionScale = 1.0f; ///< クラブごとの摩擦スケール

  /**
   * @brief マップビュー(俯瞰トップビュー)中かどうか。
   * RenderSystemが距離フォグを無効化するために参照する。
*/
  bool isMapView = false;

  // OB（アウトオブバウンズ）
  bool isOB = false;                              ///< OBフラグ
  DirectX::XMFLOAT3 lastShotPosition = {0, 0, 0}; ///< 最後のショット位置

  // 結果画面UI
  uint32_t resultBgEntity = 0;       ///< 結果画面背景
  uint32_t resultFrameEntity = 0;    ///< 結果パネル
  uint32_t resultTitleEntity = 0;    ///< 結果タイトル
  uint32_t resultSubtitleEntity = 0; ///< ターゲット/ステージ情報
  uint32_t resultBadgeEntity = 0;    ///< 評価バッジ
  uint32_t resultTextEntity = 0;     ///< 結果テキスト
  uint32_t resultHintEntity = 0;     ///< 操作ヒント
  uint32_t retryButtonEntity = 0;    ///< おあいこボタン
  uint32_t guideBgEntity = 0;        ///< （互換用、未使用）
  uint32_t guideEntity = 0;          ///< （互換用、未使用）
  uint32_t shotButtonEntity = 0;     ///< SHOTボタン（背景・当たり判定用）
  uint32_t shotButtonTextEntity = 0; ///< SHOTテキスト

  std::vector<uint32_t> holes; ///< ホールエンティティリスト
};

/**
 * @brief ショット判定結果
*/
enum class ShotJudgement {
  None,    ///< 未判定
  Special, ///< 完璧 (誤差 < 2%)
  Great,   ///< 優秀 (誤差 < 5%)
  Nice,    ///< 良好 (誤差 < 15%)
  Miss     ///< ミス (それ以外)
};

/**
 * @brief ショット状態（タイミング式パワーゲージ）
*/
struct ShotState {
  /** @brief ショットフェーズ*/
  enum class Phase {
    Idle,           ///< 待機中（クリックでパワー開始）
    PowerCharging,  ///< パワーゲージ往復中
    ImpactTiming,   ///< インパクト待ち
    Executing,      ///< ショット実行中
    ShowResult,     ///< 判定結果表示中
    RestoringCamera ///< カメラ復帰フェード中
  };

  Phase phase = Phase::Idle;

  // パワーゲージ（0.0〜1.0を往復）
  float powerGaugePos = 0.0f;   ///< ゲージ現在位置
  float powerGaugeDir = 1.0f;   ///< ゲージ移動方向（1.0 or -1.0）
  float powerGaugeSpeed = 1.0f; ///< ゲージ速度（従来比2/3）

  // インパクトゲージ（0.0〜1.0、0.5が中央）
  float impactGaugePos = 0.0f;
  float impactGaugeDir = 1.0f;
  float impactGaugeSpeed = 1.0f; ///< 通常時はパワーゲージと同じ速度

  // 確定値
  float confirmedPower = 0.0f;  ///< 確定パワー（0.0〜1.0）
  float confirmedImpact = 0.5f; ///< 確定インパクト（0.5が完璧）

  /**
   * @brief インパクトゲージの「パーフェクト」中心位置 (0.0〜1.0)。
   * @details パワー確定時の位置(confirmedPower)をそのまま採用する。エイムピン
   *          設置時は、パワーゲージを狙い通りの高さで止められるほど、この中心が
   *          インパクトゲージの扱いやすい位置に来る＝精度と飛距離操作が連動する。
*/
  float impactPerfectCenter = 0.5f;

  // 判定結果
  ShotJudgement judgement = ShotJudgement::None;
  float resultDisplayTime = 0.0f; ///< 結果表示残り時間
  float stopCandidateTime = 0.0f; ///< 低速かつ接地している連続時間

  // ショットパラメータ
  float maxPower = 35.0f; ///< 最大パワー（速度）

  // スピン入力（将来用）
  DirectX::XMFLOAT2 spinInput = {0.0f, 0.0f};

  /**
   * @brief Idleフェーズでの左クリック判定用（視点回転ドラッグとの区別）。
   * @details 左ボタンは押した瞬間ではなく、動かさずに離した時だけ
   *          「クリック」としてパワーチャージを開始する。押下中にしきい値
   *          以上動いた場合は視点回転ドラッグとみなしチャージを開始しない。
*/
  bool aimClickTracking = false;
  int aimClickPressX = 0;
  int aimClickPressY = 0;

  /**
   * @brief インパクト確定後、クラブが最下点に達するまでのスイング中か。
   * @details フェーズはImpactTimingのまま据え置き(HUD表示を維持)、この間は入力と
   *          ゲージ進行を止める。最下点到達でExecuteShotによりExecutingへ進む。
  */
  bool swingCommitted = false;

  /** @brief 状態のリセット*/
  void Reset() {
    phase = Phase::Idle;
    powerGaugePos = 0.0f;
    powerGaugeDir = 1.0f;
    impactGaugePos = 0.0f;
    impactGaugeDir = 1.0f;
    confirmedPower = 0.0f;
    confirmedImpact = 0.5f;
    impactPerfectCenter = 0.5f;
    judgement = ShotJudgement::None;
    resultDisplayTime = 0.0f;
    stopCandidateTime = 0.0f;
    aimClickTracking = false;
    swingCommitted = false;
  }
};

/**
 * @brief プレイヤーが中クリックで指定した狙い所（エイムピン）
 * @details マップビューまたは三人称視点での中クリックで設置される。設置される
 *          たびに、ボールとの高低差を織り込んだ実効飛距離(playsLikeDistance)に
 *          最も近いクラブへClubControllerが自動的に切り替える。
 *          ショットが実行されると無効化され、次のショットでは再設置が必要になる。
*/
struct AimPinState {
  bool active = false;                        ///< ピンが設置済みか
  DirectX::XMFLOAT3 worldPosition{0, 0, 0};   ///< ピンのワールド座標
  float distanceFromBall = 0.0f;              ///< 設置時点のボールからの水平距離
  /** @brief ボールから見たピンの高低差（正=打ち上げ、負=打ち下ろし）*/
  float heightFromBall = 0.0f;
  /**
   * @brief 現在のクラブでピンへ届かせるのに必要なパワーゲージ比率。
   * @details 高低差と風を織り込んだ弾道シミュレーションから逆算した値で、
   *          パワーバーのピン位置表示はこの比率の高さに出す。クラブを
   *          切り替えると必要な比率も変わるため、その都度計算し直す。
  */
  float requiredPowerRatio = 0.0f;
  /** @brief 高低差込みの実効飛距離（平坦換算）。クラブ自動選択の基準。*/
  float playsLikeDistance = 0.0f;
  /** @brief 現在のクラブのフルスイングで届くか*/
  bool reachable = false;
};

/**
 * @brief ゴルフホール（リンク用）
*/
inline constexpr float kGolfHoleSuctionStrength = 0.0f;
inline constexpr float kGolfHoleSuctionRangeMultiplier = 1.1f;

/**
 * @details エンティティの Transform::position は「カップ縁の中心」（地表の見た目の
 *          高さ）を表す。カップの深さ・当たり判定は GolfCupPhysics.h を参照。
*/
struct GolfHole {
  std::string linkTarget;    ///< リンク先記事
  float radius = game::physics::kGolfCupRadius; ///< カップ開口部の見た目半径
  float pinRadius = 0.0f;    ///< 旗竿の見た目半径（0ならピン判定なし）
  float pinHeight = 0.0f;    ///< 縁から上の旗竿の高さ
  bool isTarget = false;     ///< 目的記事へのリンクか
  float gravity = kGolfHoleSuctionStrength; ///< 通常時は吸引しない
  int hopsToTarget = -1;     ///< ターゲットまでのリンク数 (-1=未計算)
  uint32_t labelEntity = 0;  ///< ★ラベルUIエンティティ
  uint32_t pillarEntity = 0; ///< 光柱エンティティ
  uint32_t flagPoleEntity = 0;  ///< プロシージャル旗のポールエンティティ
  uint32_t flagClothEntity = 0; ///< プロシージャル旗布エンティティ
  std::vector<uint32_t> flagEntities; ///< 旗を構成する全エンティティ
  std::vector<uint32_t> particleEntities; ///< 旗周辺の常時粒子エンティティ
  uint32_t signboardEntity = 0; ///< リンク先記事サムネイル看板（ビルボード）
};

/**
 * @brief 常にカメラの方向へヨー回転するビルボード用タグ
*/
struct Billboard {};

/**
 * @brief ホールの旗モデル用タグ
*/
struct HoleFlag {
  enum class Kind {
    Cloth,    ///< なびく旗布
    Particle, ///< 旗周辺の常時粒子
    Accent    ///< 色だけ追従する旗装飾
  };

  uint32_t holeEntity = 0; ///< 紐づくホールエンティティ
  Kind kind = Kind::Cloth; ///< 旗関連エンティティ種別
  float phase = 0.0f;      ///< なびき位相
  float amplitude = 1.0f;  ///< なびき振幅
  float colorFactor = 1.0f; ///< 評価色へ追従する際の明度倍率
  float baseAlpha = 1.0f;   ///< フェード前の本来の不透明度
  float fadeAlpha = 1.0f;   ///< カメラ近接・遮蔽による現在の描画率
  float yawOffset = 0.0f;  ///< 旗ごとの初期向き補正
  DirectX::XMFLOAT3 basePosition = {0, 0, 0}; ///< 旗布の基準位置
  DirectX::XMFLOAT3 baseScale = {1, 1, 1};    ///< 旗布の基準スケール
};

/**
 * @brief バーゲージの表示用途です。*/
enum class UIBarGaugeMode {
  Power, ///< 距離を決める段階（確定前の青線を伸ばす）
  Impact ///< 確定した距離の先端に判定帯を出す段階
};

/**
 * @brief 打撃用のヤード定規ゲージ（D2D描画）
 * @details 確定した距離の線を残し、その先端に判定帯を重ねることで、
 *          パワーとインパクトを1本の定規上の連続した動作として見せる。
*/
struct UIBarGauge {
  float value = 0.0f; ///< パワー比率 (0.0 - 1.0)
  UIBarGaugeMode mode = UIBarGaugeMode::Power; ///< 現在の段階

  float x = 0.0f;
  float y = 0.0f;
  float width = 200.0f;
  float height = 20.0f;
  bool isVisible = true;
  float opacity = 1.0f;  ///< 全体の不透明度倍率（結果表示後のフェード用）
  float entrance = 1.0f; ///< 登場の進行度 (0.0 - 1.0)

  float markerValue = 0.0f; ///< 針の位置 (0.0 - 1.0)

  bool showAimPinMarker = false; ///< 照準ピンの必要パワー位置を表示するか
  float aimPinValue = 0.0f;      ///< 照準ピン位置 (0.0 - 1.0)
  DirectX::XMFLOAT4 aimPinMarkerColor = {1.0f, 0.76f, 0.16f, 1.0f};

  // インパクトゾーン（ゴルフゲーム特化）
  bool showImpactZones = false;
  float zoneGrow = 1.0f;         ///< 判定帯が先端から伸びる進行度 (0.0 - 1.0)
  float impactCenter = 0.5f;     ///< インパクト中心 (0.0-1.0)
  float impactWidthSpecial = 0.03f; ///< Specialゾーン幅 (全体に対する割合)
  float impactWidthGreat = 0.1f; ///< Greatゾーン幅 (全体に対する割合)
  float impactWidthNice = 0.3f;  ///< Niceゾーン幅

  float rulerMaxYards = 0.0f; ///< 定規の右端が示す距離（クラブの基準飛距離）
  std::wstring tabLabel;      ///< 左タブの文字（クラブ名）
  std::wstring hintLabel;     ///< 右タブの文字（操作説明）
  int chipYards = 0;          ///< 距離札に出すヤード数
  float chipAnchor = 0.0f;    ///< 距離札の水平位置 (0.0 - 1.0)

  // 打撃の反応。経過時間だけで描画が決まるようにして、状態を持たせない
  bool resultActive = false; ///< インパクト確定後の結果表示中か
  ShotJudgement judgement = ShotJudgement::None; ///< 結果表示中の判定
  float resultElapsed = 0.0f; ///< インパクト確定からの経過秒数
  float confirmElapsed = 99.0f; ///< パワー確定からの経過秒数
};

} // namespace game::components
