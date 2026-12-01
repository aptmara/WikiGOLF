/**
 * @file ParticleShapes.hlsli
 * @brief パーティクルの形の番号（ParticlePS / ParticleVS で共有）
 * @details C++ 側の定義は src/game/systems/ParticleShapes.h（game::particle::shape / variant）。
 *          番号を足したり変えたりするときは両方を揃える。
 *          番号は MeshRenderer::customFlags.x（形）と .y（形ごとの値）で渡され、
 *          インスタンスの Flags.z / Flags.w としてシェーダーに届く。
 */

static const float kParticleShapeNone = 0.0;       /**< 柔らかい円（variant が立つと十字の星） */
static const float kParticleShapeSoftCloud = 1.0;  /**< 砂煙・冷気・岩粉・水煙・黒煙 */
static const float kParticleShapeIceShard = 2.0;   /**< 氷片 */
static const float kParticleShapeWaterDrop = 3.0;  /**< 水滴 */
static const float kParticleShapeEmber = 4.0;      /**< 火の粉 */
static const float kParticleShapeGroundRing = 5.0; /**< 接地リング */
static const float kParticleShapeGrassBlade = 6.0; /**< 芝の葉 */
static const float kParticleShapeImpactHalo = 7.0; /**< 打撃の光輪 */
static const float kParticleShapeTrail = 8.0;      /**< 軌跡 */

/** @brief mode が shape の番号かどうか（番号は整数。float の誤差を見て ±0.5 で判定する） */
bool IsParticleShape(float mode, float shape) {
    return abs(mode - shape) < 0.5;
}
