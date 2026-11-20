/**
 * @file TerrainPS.hlsl
 * @brief 地形マルチテクスチャ・プロシージャル表現用ピクセルシェーダー
 */

/**
 * 地表マテリアルの層番号（テクスチャ配列・kTerrainPalette の添字）。
 * C++ 側の TerrainMaterial（src/game/components/WikiComponents.h）の値と同じ並びで、
 * 変えるときは両方をそろえる。
 */
static const float kMaterialLayerFairway = 0.0f;
static const float kMaterialLayerRough = 1.0f;
static const float kMaterialLayerBunker = 2.0f;
static const float kMaterialLayerGreen = 3.0f;

/**
 * @struct PS_INPUT
 * @brief ピクセルシェーダー入力
 */
struct PS_INPUT {
    float4 Pos : SV_POSITION;    /**< 射影座標 */
    float3 WorldPos : POSITION;  /**< ワールド座標 */
    float3 Normal : NORMAL;      /**< ワールド法線 */
    float2 Tex : TEXCOORD0;      /**< UV座標 */
    float4 Color : COLOR0;       /**< 頂点カラー（マテリアルパレット色） */
    float3 Tangent : TANGENT;    /**< ワールド接線 */
    float3 Bitangent : BINORMAL; /**< ワールド従法線 */
    float4 ShadowPos : TEXCOORD4; /**< 光源空間座標 */
};

cbuffer ConstantBuffer : register(b0) {
    matrix World;          /**< ワールド行列 */
    matrix View;           /**< ビュー行列 */
    matrix Projection;     /**< 射影行列 */
    float4 MaterialColor;  /**< マテリアルカラー */
    float4 MaterialFlags;  /**< x: hasTexture, y: hasNormalMap, z: uvScale */
    float4 LightDir;       /**< 光源方向 */
    float4 CameraPos;      /**< カメラワールド座標 */
    matrix ShadowViewProjection; /**< 光源ビュー射影行列 */
    float4 ShadowParams;   /**< x: シャドウ有効 */
    float4 ArticleOverlayUv; /**< 記事テクスチャのUV: u = x*X + 0.5, v = z*Y + Z。X が 0 なら記事なし */
};

Texture2DArray g_AlbedoArray : register(t0); /**< アルベドテクスチャ配列（8層） */
Texture2DArray g_NormalArray : register(t1); /**< ノーマルマップ配列（8層） */
SamplerState g_Sampler : register(s0);       /**< サンプラーステート */
Texture2D g_ArticleOverlay : register(t2);   /**< 地表に乗算で重ねる記事テクスチャ */
SamplerState g_ArticleOverlaySampler : register(s2);

/**
 * @brief 記事オーバーレイの濃淡用ノイズ（以前の BasicPS と同じ式）。
 */
float OverlayHash21(float2 p) {
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float OverlayNoise2d(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float a = OverlayHash21(i);
    float b = OverlayHash21(i + float2(1, 0));
    float c = OverlayHash21(i + float2(0, 1));
    float d = OverlayHash21(i + float2(1, 1));
    float2 u = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float OverlayFbm(float2 p) {
    // 以前は 4 段重ねていたが、3・4 段目は明るさを ±0.4% しか動かさないので省く。
    // 省いた段の平均（0.125×0.5 + 0.0625×0.5）を足し、全体の明るさは前と揃える
    float v = 0.5 * OverlayNoise2d(p);
    v += 0.25 * OverlayNoise2d(p * 2.0 + float2(37.0, 17.0));
    return v + 0.09375;
}

#include "ShadowSampling.hlsli"
#include "GolfCupClip.hlsli"

/**
 * @brief 2Dワールド座標から砂粒・ノイズ用ハッシュ値を算出します。
 * @param p 2D入力座標
 * @return 0～1の乱数値
 */
float SandHash(float2 p) {
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

/**
 * @brief 芝生表面の繊維状プロシージャル陰影を計算します。
 * @param worldXZ ワールドXZ座標
 * @param bladeDirection 芝の配向ベクトル
 * @param density 密度スケール
 * @return 繊維テクスチャ強度 (0～1)
 */
float TurfFibers(float2 worldXZ, float2 bladeDirection, float density) {
    float2 direction = normalize(bladeDirection);
    float2 across = float2(-direction.y, direction.x);
    float2 orientedPosition =
        float2(dot(worldXZ, direction), dot(worldXZ, across));
    float2 gridPosition = orientedPosition * float2(density * 0.36f, density);
    float2 cell = floor(gridPosition);
    float2 local = frac(gridPosition) - 0.5f;
    float seed = SandHash(cell);
    float2 offset =
        float2(SandHash(cell + 17.3f), SandHash(cell + 41.7f)) - 0.5f;
    offset *= 0.42f;
    float2 bladeDelta = local - offset;
    float bladeDistance = length(float2(bladeDelta.x * 0.32f, bladeDelta.y));
    float fiber = 1.0f - smoothstep(0.045f, 0.19f, bladeDistance);
    return fiber * (0.55f + seed * 0.45f);
}

/**
 * @brief 画素より細かい手続き模様を平均値へ寄せる係数を求めます。
 * @details 1画素に模様のセルが何個入るかを、ワールド座標の画面微分から見積もる。
 *          細かすぎる模様はサンプル位置（TAA/DLSSのジッター含む）で毎フレーム
 *          値が変わり、ちらつきや「流れる」ようなモアレになるため、
 *          1セルが約1.5画素を下回るあたりから滑らかに平均値へ置き換える。
 * @param pixelFootprint 1画素が覆うワールド距離[m]
 * @param cellsPerMeter 模様の細かさ（1mあたりのセル数）
 * @return 1=模様をそのまま使う、0=平均値に置き換える
 */
float ProceduralDetailFade(float pixelFootprint, float cellsPerMeter) {
    float cellsPerPixel = pixelFootprint * cellsPerMeter;
    return 1.0f - smoothstep(0.35f, 0.7f, cellsPerPixel);
}

/** @brief TurfFibers の画面全体での平均的な値（細部を消したときの置き換え先） */
static const float kTurfFiberMean = 0.12f;

/** @brief 地形マテリアルパレット色定義（8種） */
static const float3 kTerrainPalette[8] = {
    float3(0.25f, 0.43f, 0.16f),
    float3(0.18f, 0.32f, 0.11f),
    float3(0.90f, 0.85f, 0.70f),
    float3(0.30f, 0.52f, 0.19f),
    float3(0.70f, 0.88f, 0.98f),
    float3(0.20f, 0.45f, 0.85f),
    float3(0.95f, 0.35f, 0.12f),
    float3(0.50f, 0.48f, 0.52f)
};

/**
 * @brief 頂点カラーから近傍2つのテクスチャ層インデックスとブレンド比率を求めます。
 * @param color 入力頂点色
 * @param layerA 第1候補テクスチャ層インデックス
 * @param layerB 第2候補テクスチャ層インデックス
 * @param blend 第2候補のブレンド比率 (0～1)
 */
void FindMaterialBlend(float3 color, out float layerA, out float layerB,
                       out float blend) {
    float nearestDistance = 1e9f;
    float secondDistance = 1e9f;
    int nearestLayer = 0;
    int secondLayer = 0;

    [unroll]
    for (int layer = 0; layer < 8; ++layer) {
        float3 delta = color - kTerrainPalette[layer];
        float distanceSq = dot(delta, delta);
        if (distanceSq < nearestDistance) {
            secondDistance = nearestDistance;
            secondLayer = nearestLayer;
            nearestDistance = distanceSq;
            nearestLayer = layer;
        } else if (distanceSq < secondDistance) {
            secondDistance = distanceSq;
            secondLayer = layer;
        }
    }

    float nearestWeight = rcp(nearestDistance + 0.0001f);
    float secondWeight = rcp(secondDistance + 0.0001f);
    layerA = (float)nearestLayer;
    layerB = (float)secondLayer;
    blend = secondWeight / (nearestWeight + secondWeight);
}

/**
 * @brief 地形ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 陰影・マテリアル合成済みピクセルカラー
 */
float4 ShadeMain(PS_INPUT input) {
    // カップの開口部のくり抜きは、先に深度だけを書くパス（TerrainDepthPS）で済ませてある。
    // ここで discard すると隠れた画素を早期に捨てられなくなるので、行わない。

    // UVスケール適用
    float uvScale = max(MaterialFlags.z, 1.0f);
    float materialLayerA;
    float materialLayerB;
    float materialBlend;
    FindMaterialBlend(input.Color.rgb, materialLayerA, materialLayerB,
                      materialBlend);
    float3 uvwA = float3(input.Tex * uvScale, materialLayerA);
    float3 uvwB = float3(input.Tex * uvScale, materialLayerB);
    float bunkerLayerA = 1.0f - saturate(abs(materialLayerA - kMaterialLayerBunker));
    float bunkerLayerB = 1.0f - saturate(abs(materialLayerB - kMaterialLayerBunker));
    float bunkerWeight = lerp(bunkerLayerA, bunkerLayerB, materialBlend);
    float fairwayWeight = lerp(1.0f - saturate(abs(materialLayerA - kMaterialLayerFairway)),
                               1.0f - saturate(abs(materialLayerB - kMaterialLayerFairway)),
                               materialBlend);
    float roughWeight = lerp(1.0f - saturate(abs(materialLayerA - kMaterialLayerRough)),
                             1.0f - saturate(abs(materialLayerB - kMaterialLayerRough)),
                             materialBlend);
    float greenWeight = lerp(1.0f - saturate(abs(materialLayerA - kMaterialLayerGreen)),
                             1.0f - saturate(abs(materialLayerB - kMaterialLayerGreen)),
                             materialBlend);
    float shortTurfWeight = saturate(fairwayWeight + greenWeight);

    // 頂点色の補間に合わせ、最も近い2種類の地表テクスチャを連続的に混ぜる。
    float4 baseColor = float4(input.Color.rgb, 1.0f);
    
    // テクスチャサンプリング
    if (MaterialFlags.x > 0.5f) {
        float4 texColorA = g_AlbedoArray.Sample(g_Sampler, uvwA);
        float4 texColorB = g_AlbedoArray.Sample(g_Sampler, uvwB);
        float4 texColor = lerp(texColorA, texColorB, materialBlend);
        float textureStrength = lerp(0.45f, 0.0f, shortTurfWeight);
        baseColor.rgb *=
            lerp(float3(1.0f, 1.0f, 1.0f), texColor.rgb, textureStrength);
    }

    // 1画素が覆う地表の広さ。これより細かい手続き模様はエイリアシングするため弱める
    float pixelFootprint = max(length(ddx(input.WorldPos)),
                               length(ddy(input.WorldPos)));

    // 以下の手続き模様は、どれも「地表の種類の重み × 模様」で足される。
    // 重みが 0 の地表では結果に効かないため、計算そのものを飛ばして負荷を下げる
    // （内蔵 GPU では地形の画素処理がフレームの大半を占める）。
    const float kDetailWeightEpsilon = 0.001f;

    // バンカー専用の微細な砂粒と、風でできた複数スケールの波紋。
    float2 sandWorld = input.WorldPos.xz;
    float sandGrainFade = 0.0f;
    float sandGrainFineFade = 0.0f;
    float sandGrain = 0.5f;
    float sandGrainFine = 0.5f;
    [branch]
    if (bunkerWeight > kDetailWeightEpsilon) {
        sandGrainFade = ProceduralDetailFade(pixelFootprint, 145.0f);
        sandGrainFineFade = ProceduralDetailFade(pixelFootprint, 310.0f);
        sandGrain =
            lerp(0.5f, SandHash(floor(sandWorld * 145.0f)), sandGrainFade);
        sandGrainFine =
            lerp(0.5f, SandHash(floor(sandWorld * 310.0f + 17.0f)), sandGrainFineFade);
        float windRippleA = sin(dot(sandWorld, float2(0.94f, 0.34f)) * 18.0f +
                                sin(sandWorld.y * 2.7f) * 0.65f);
        float windRippleB = sin(dot(sandWorld, float2(-0.28f, 0.96f)) * 7.5f +
                                windRippleA * 0.55f);
        float sandShade = 0.91f + sandGrain * 0.13f + sandGrainFine * 0.045f +
                          windRippleA * 0.035f + windRippleB * 0.022f;
        float3 warmSand = baseColor.rgb * sandShade * float3(1.06f, 1.00f, 0.88f);
        baseColor.rgb = lerp(baseColor.rgb, warmSand, bunkerWeight);
    }

    // 中遠距離でも短芝が連続面に見えるよう、刈り方向へ伸びる
    // 複数スケールの微細繊維と、葉が倒れる向きの反転を加える。
    float2 turfWorld = input.WorldPos.xz;
    float fairwayFiber = kTurfFiberMean;
    float fairwayFiberFine = kTurfFiberMean;
    float roughFiber = kTurfFiberMean;
    float roughFiberFine = kTurfFiberMean;
    float greenFiber = kTurfFiberMean;
    float greenFiberFine = kTurfFiberMean;
    // 最も粗い繊維（ラフ 11 本/m）が消える距離では、細かい繊維もすべて消えている。
    // そこから先（遠くの地面・遠景の山並み）は繊維の計算をまとめて飛ばす。
    // 消えた繊維は平均値になるだけなので、絵は変わらない
    [branch]
    if (ProceduralDetailFade(pixelFootprint, 11.0f) > 0.0f) {
    [branch]
    if (fairwayWeight > kDetailWeightEpsilon) {
        fairwayFiber = lerp(kTurfFiberMean,
            TurfFibers(turfWorld, float2(0.0f, 1.0f), 18.0f),
            ProceduralDetailFade(pixelFootprint, 18.0f));
        fairwayFiberFine = lerp(kTurfFiberMean,
            TurfFibers(turfWorld + 9.4f, float2(0.0f, 1.0f), 38.0f),
            ProceduralDetailFade(pixelFootprint, 38.0f));
    }
    [branch]
    if (roughWeight > kDetailWeightEpsilon) {
        roughFiber = lerp(kTurfFiberMean,
            TurfFibers(turfWorld, float2(0.64f, 0.77f), 11.0f),
            ProceduralDetailFade(pixelFootprint, 11.0f));
        roughFiberFine = lerp(kTurfFiberMean,
            TurfFibers(turfWorld + 13.7f, float2(-0.38f, 0.92f), 24.0f),
            ProceduralDetailFade(pixelFootprint, 24.0f));
    }
    [branch]
    if (greenWeight > kDetailWeightEpsilon) {
        greenFiber = lerp(kTurfFiberMean,
            TurfFibers(turfWorld, float2(1.0f, 0.0f), 30.0f),
            ProceduralDetailFade(pixelFootprint, 30.0f));
        greenFiberFine = lerp(kTurfFiberMean,
            TurfFibers(turfWorld + 21.6f, float2(1.0f, 0.0f), 56.0f),
            ProceduralDetailFade(pixelFootprint, 56.0f));
    }
    }

    float fairwayStripeWave = sin(turfWorld.x * (6.28318f / 3.2f));
    float greenStripeWave = sin(turfWorld.y * (6.28318f / 1.8f));
    float fairwayMowDirection = fairwayStripeWave >= 0.0f ? 1.0f : -1.0f;
    float greenMowDirection = greenStripeWave >= 0.0f ? 1.0f : -1.0f;
    float broadVariation =
        (SandHash(floor(turfWorld * 0.72f)) - 0.5f) * 0.035f;
    float3 turfViewDirection = normalize(CameraPos.xyz - input.WorldPos);
    float fairwayOverheadView =
        smoothstep(0.50f, 0.78f, abs(turfViewDirection.y));
    float greenOverheadView = fairwayOverheadView;

    float turfShade =
        fairwayWeight * (fairwayFiber * 0.045f +
                         fairwayFiberFine * 0.032f +
                         fairwayMowDirection * 0.016f + broadVariation -
                         0.028f +
                         fairwayOverheadView *
                             (fairwayFiber * 0.025f +
                              fairwayFiberFine * 0.045f - 0.018f)) +
        roughWeight * (roughFiber * 0.085f + roughFiberFine * 0.045f +
                       broadVariation * 1.4f) +
        greenWeight * (greenFiber * 0.028f + greenFiberFine * 0.020f +
                       greenMowDirection * 0.012f + broadVariation * 0.45f -
                       0.020f +
                       greenOverheadView *
                           (greenFiber * 0.020f +
                            greenFiberFine * 0.040f - 0.015f));
    baseColor.rgb *= 1.0f + turfShade;

    // 3. 法線計算
    float3 N = normalize(input.Normal);
    if (MaterialFlags.y > 0.5f) {
        float3 T = normalize(input.Tangent);
        float3 B = normalize(input.Bitangent);
        float3x3 TBN = float3x3(T, B, N);
        
        float3 mapNA = g_NormalArray.Sample(g_Sampler, uvwA).xyz;
        float3 mapNB = g_NormalArray.Sample(g_Sampler, uvwB).xyz;
        float3 mapN = lerp(mapNA, mapNB, materialBlend);
        mapN = mapN * 2.0f - 1.0f;
        
        // 地形の起伏を覆わない程度に法線マップの細部を加える。
        mapN.xy *= lerp(0.85f, 0.06f, shortTurfWeight);
        N = normalize(mul(mapN, TBN));
    }

    // 刈り跡の明暗を単純な色帯ではなく、葉が寝る向きによる法線差として
    // 作る。視点と光源が変わると順目・逆目の見え方も変化する。
    float3 fairwayMowNormal =
        normalize(N + float3(0.0f, 0.0f, fairwayMowDirection * 0.085f));
    float3 greenMowNormal =
        normalize(N + float3(greenMowDirection * 0.045f, 0.0f, 0.0f));
    N = normalize(lerp(N, fairwayMowNormal, fairwayWeight * 0.82f));
    N = normalize(lerp(N, greenMowNormal, greenWeight * 0.72f));

    [branch]
    if (bunkerWeight > kDetailWeightEpsilon) {
        float sandDx = (SandHash(floor((sandWorld + float2(0.008f, 0.0f)) * 145.0f)) -
                        sandGrain) * sandGrainFade;
        float sandDz = (SandHash(floor((sandWorld + float2(0.0f, 0.008f)) * 145.0f)) -
                        sandGrain) * sandGrainFade;
        N = normalize(N + float3(sandDx, 0.0f, sandDz) * bunkerWeight * 0.18f);
    }

    // 4. ライティング
    float3 L = normalize(-LightDir.xyz); 
    float diff = max(dot(N, L), 0.0f);
    float3 ambient = float3(0.35f, 0.35f, 0.4f);
    float3 lightColor = float3(1.0f, 0.98f, 0.95f);
    float3 V = normalize(CameraPos.xyz - input.WorldPos);
    float3 H = normalize(L + V);
    
    float shadow = SampleShadow(input.ShadowPos, N, LightDir.xyz,
                                ShadowParams.x);
    float3 lighting = ambient + lightColor * diff * shadow;
    
    float dist = distance(CameraPos.xyz, input.WorldPos);

    // 最終カラー。アルファは必ず 1.0 にする
    float4 finalColor = float4(baseColor.rgb * lighting, 1.0f);

    // 細い刈り込み葉が同じ方向へ揃うことで生じる弱い異方性光沢。
    float2 halfXZ = normalize(H.xz + float2(0.0001f, 0.0001f));
    float fairwayAlong = abs(dot(halfXZ, float2(0.0f, 1.0f)));
    float greenAlong = abs(dot(halfXZ, float2(1.0f, 0.0f)));
    float normalHighlight = pow(saturate(dot(N, H)), 24.0f);
    float turfSheen =
        normalHighlight *
        (fairwayWeight * (0.025f + fairwayAlong * 0.045f) +
         greenWeight * (0.035f + greenAlong * 0.060f) +
         roughWeight * 0.012f);
    finalColor.rgb += lightColor * turfSheen;

    // ごく一部の砂粒だけが強く反射し、均一な黄色い面に見えるのを防ぐ。
    [branch]
    if (bunkerWeight > kDetailWeightEpsilon) {
        float viewFacing = saturate(dot(N, V));
        float grainSparkle = pow(saturate(sandGrainFine), 24.0f) *
                             pow(viewFacing, 5.0f) * diff * sandGrainFineFade;
        finalColor.rgb += bunkerWeight * grainSparkle *
                          float3(0.42f, 0.31f, 0.13f);
    }
    
    // 6. フォグ
    // CameraPos.w はマップビュー時に0(フォグ無効)、通常時は1になる
    // (RenderSystem::camPos参照)。俯瞰視点では高高度からの距離が
    // フォグ終了距離をすぐ超え画面が白く覆われてしまうため無効化する。
    float fogStart = 60.0f;
    float fogEnd = 400.0f;
    float fogFactor = saturate((dist - fogStart) / (fogEnd - fogStart)) * CameraPos.w;
    float3 fogColor = float3(0.75f, 0.85f, 0.95f);
    finalColor.rgb = lerp(finalColor.rgb, fogColor, fogFactor);

    // 7. 記事オーバーレイ
    // 以前は同じ形のメッシュを BasicPS で描き、乗算ブレンドで重ねていた。
    // ここで同じ式を掛けることで、地表をもう一度描く分をなくす（見た目は同じ）。
    [branch]
    if (ArticleOverlayUv.x != 0.0f) {
        float2 overlayUv = float2(input.WorldPos.x * ArticleOverlayUv.x + 0.5f,
                                  input.WorldPos.z * ArticleOverlayUv.y + ArticleOverlayUv.z);
        float4 overlayTex = g_ArticleOverlay.Sample(g_ArticleOverlaySampler, overlayUv);
        // BasicPS の clip(alpha - 0.02) と同じく、ほぼ透明な所は重ねない
        if (overlayTex.a >= 0.02f) {
            // BasicPS で頂点アルファ1（グリーン扱い）のときの濃淡
            float overlayShade = (OverlayFbm(input.WorldPos.xz * 0.8f) - 0.5f) * 0.07f;
            float3 overlayColor = saturate(overlayTex.rgb * (1.0f + overlayShade));
            float3 geometricNormal = normalize(input.Normal);
            float overlayDiffuse = max(dot(geometricNormal, -normalize(LightDir.xyz)), 0.0f);
            float overlayLighting = saturate(overlayDiffuse * shadow + 0.3f);
            finalColor.rgb *= overlayColor * overlayLighting;
            finalColor.a = overlayTex.a;
        }
    }

    return finalColor;
}

#include "TemporalVelocity.hlsli"

/**
 * @brief ピクセルシェーダーメインエントリ（カラー + 速度）
 * @details 静止物のため速度は「カメラ移動のみ」とし、解決パスで深度から補完する。
 */
SceneOutput main(PS_INPUT input) {
    SceneOutput output;
    output.color = ShadeMain(input);
    output.velocity = kCameraOnlyVelocity;
    return output;
}
