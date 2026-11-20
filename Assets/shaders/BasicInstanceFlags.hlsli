/**
 * @file BasicInstanceFlags.hlsli
 * @brief Basic シェーダーのインスタンス Flags.w に入るフラグ（BasicVS で使用）
 * @details C++ 側の定義は src/game/systems/RenderSystem.cpp の kBasicFlagCupClip / kBasicFlagDitherFade。
 *          Flags.w は「立っているフラグの値の合計」を float で渡す。
 *          値を変えるときは両方を揃える。
 */

static const float kBasicFlagCupClip = 1.0;     /**< カップ開口部のくり抜き */
static const float kBasicFlagDitherFade = 2.0;  /**< ドット状ディザーフェード */
