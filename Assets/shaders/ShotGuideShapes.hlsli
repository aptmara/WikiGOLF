/**
 * @file ShotGuideShapes.hlsli
 * @brief ショット予測表示の描き分け番号（ShotGuideVS / ShotGuidePS で共有）
 * @details C++ 側の定義は src/game/utils/ShotGuideStyle.h の game::guide::shape。
 *          番号を足したり変えたりするときは両方を揃える。
 *          比較は整数の番号に対して「番号 ± 0.5」を境目にして行う。
 */

static const float kShapeRibbonFlight = 1.0; /**< 飛行区間の帯（流れる光） */
static const float kShapeRibbonRoll = 2.0;   /**< 転がり区間の帯（点線） */
static const float kShapeOrb = 3.0;          /**< 光の玉（カメラを向く） */
static const float kShapeDisc = 7.0;         /**< 淡い面（止まりそうな範囲の内側） */
static const float kShapeRipple = 8.0;       /**< 広がる波紋 */
static const float kShapeAimArrow = 9.0;     /**< 足元の流れる矢羽根 */
static const float kShapeBezel = 10.0;       /**< 足元の方位目盛り */
static const float kShapeBeam = 11.0;        /**< 立ちのぼる光の柱 */
