/**
 * @file TitleTerrainPS.hlsl
 * @brief タイトル演出専用の明るいゴルフコース地形ピクセルシェーダー
 */

cbuffer ConstantBuffer : register(b0) {
    matrix World;
    matrix View;
    matrix Projection;
    float4 MaterialColor;
    float4 MaterialFlags;
    float4 LightDir;
    float4 CameraPos;
    matrix ShadowViewProjection;
    float4 ShadowParams;
    float4 ArticleOverlayUv;
};

Texture2D g_GrassTex : register(t0);
SamplerState g_Sampler : register(s0);

#include "ShadowSampling.hlsli"
#include "TemporalVelocity.hlsli"

/** @brief ピクセルシェーダー入力（TerrainVS と一致） */
struct PS_INPUT {
    float4 Pos : SV_POSITION;
    float3 WorldPos : POSITION;
    float3 Normal : NORMAL;
    float2 Tex : TEXCOORD0;
    float4 Color : COLOR0;
    float3 Tangent : TANGENT;
    float3 Bitangent : BINORMAL;
    float4 ShadowPos : TEXCOORD4;
};

static const float3 kTitlePalette[3] = {
    float3(0.18f, 0.32f, 0.11f),
    float3(0.90f, 0.85f, 0.70f),
    float3(0.20f, 0.45f, 0.85f)
};

float TerrainHash(float2 p) {
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float TerrainNoise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float a = TerrainHash(i);
    float b = TerrainHash(i + float2(1.0f, 0.0f));
    float c = TerrainHash(i + float2(0.0f, 1.0f));
    float d = TerrainHash(i + float2(1.0f, 1.0f));
    float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

void FindTitleMaterialBlend(float3 color, out int layerA, out int layerB,
                            out float blend) {
    float nearestDistance = 1e9f;
    float secondDistance = 1e9f;
    layerA = 0;
    layerB = 0;

    [unroll]
    for (int layer = 0; layer < 3; ++layer) {
        float3 delta = color - kTitlePalette[layer];
        float distanceSq = dot(delta, delta);
        if (distanceSq < nearestDistance) {
            secondDistance = nearestDistance;
            layerB = layerA;
            nearestDistance = distanceSq;
            layerA = layer;
        } else if (distanceSq < secondDistance) {
            secondDistance = distanceSq;
            layerB = layer;
        }
    }

    float nearestWeight = rcp(nearestDistance + 0.0001f);
    float secondWeight = rcp(secondDistance + 0.0001f);
    blend = secondWeight / (nearestWeight + secondWeight);
}

/**
 * @brief タイトル用コース地形ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 陰影・刈り目・大気遠近を適用したピクセルカラー
 */
SceneOutput main(PS_INPUT input) {
    int layerA = 0;
    int layerB = 0;
    float materialBlend = 0.0f;
    FindTitleMaterialBlend(input.Color.rgb, layerA, layerB, materialBlend);

    float bunkerW = lerp(layerA == 1 ? 1.0f : 0.0f, layerB == 1 ? 1.0f : 0.0f, materialBlend);
    float waterW = lerp(layerA == 2 ? 1.0f : 0.0f, layerB == 2 ? 1.0f : 0.0f, materialBlend);
    float grassW = saturate(1.0f - bunkerW - waterW);

    float uvScale = max(MaterialFlags.z, 1.0f);
    float texContrast = 1.0f;
    if (MaterialFlags.x > 0.5f) {
        float3 texCol = g_GrassTex.Sample(g_Sampler, input.Tex * uvScale).rgb;
        float texLuma = dot(texCol, float3(0.299f, 0.587f, 0.114f));
        texContrast = lerp(0.88f, 1.12f, saturate(texLuma * 1.45f));
    }

    float2 worldXZ = input.WorldPos.xz;
    float broadNoise = TerrainNoise(worldXZ * 0.22f);
    float fineNoise = TerrainNoise(worldXZ * 1.65f);

    float uCourse = smoothstep(-40.0f, -8.0f, worldXZ.y);
    float pathX = lerp(-2.2f, 0.0f, uCourse) + 1.8f * sin(worldXZ.y * 0.12f);
    float fairwayMask = (1.0f - smoothstep(3.6f, 6.2f, abs(worldXZ.x - pathX))) *
                        smoothstep(-43.0f, -38.0f, worldXZ.y) *
                        (1.0f - smoothstep(4.0f, 10.0f, worldXZ.y));
    float stripe = sin(worldXZ.x * 1.85f + sin(worldXZ.y * 0.08f) * 1.4f);

    float3 roughAlbedo = float3(0.24f, 0.43f, 0.14f) *
                         (0.93f + broadNoise * 0.12f + (fineNoise - 0.5f) * 0.08f);
    float3 fairwayAlbedo = float3(0.27f, 0.48f, 0.16f) *
                           (1.0f + stripe * 0.045f + (fineNoise - 0.5f) * 0.06f);
    float3 grassAlbedo = lerp(roughAlbedo, fairwayAlbedo, fairwayMask) * texContrast;

    float sandRipple = sin(dot(worldXZ, float2(0.85f, 0.52f)) * 9.5f +
                           TerrainNoise(worldXZ * 1.4f) * 1.8f);
    float sandGrain = TerrainHash(floor(worldXZ * 48.0f));
    float3 bunkerAlbedo = float3(0.90f, 0.84f, 0.68f) *
                          (0.95f + sandRipple * 0.03f + (sandGrain - 0.5f) * 0.06f);
    float3 waterAlbedo = float3(0.07f, 0.24f, 0.32f);

    float3 albedo = grassAlbedo * grassW + bunkerAlbedo * bunkerW + waterAlbedo * waterW;

    float3 N = normalize(input.Normal);
    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.WorldPos);

    float hemi = N.y * 0.5f + 0.5f;
    float3 ambient = lerp(float3(0.18f, 0.26f, 0.16f),
                          float3(0.32f, 0.40f, 0.38f), hemi);
    float diff = saturate((dot(N, L) + 0.20f) / 1.20f);
    float shadowVis = SampleShadow(input.ShadowPos, N, LightDir.xyz, ShadowParams.x);
    float shadow = lerp(0.56f, 1.0f, shadowVis);

    float3 lit = albedo * (ambient + float3(1.02f, 0.98f, 0.88f) * diff * 0.72f * shadow);

    float3 H = normalize(L + V);
    float fairwaySheen = pow(saturate(dot(N, H)), 20.0f) *
                         (0.035f + 0.025f * abs(stripe)) * fairwayMask * grassW;
    float sandSparkle = pow(saturate(sandGrain), 18.0f) *
                        pow(saturate(dot(N, V)), 4.0f) * 0.22f * bunkerW * shadow;
    float rim = pow(1.0f - saturate(dot(N, V)), 3.2f) * saturate(N.y) * shadow;
    lit += float3(1.02f, 0.98f, 0.86f) * (fairwaySheen + sandSparkle);
    lit += float3(0.36f, 0.46f, 0.20f) * rim * (1.0f - bunkerW) * 0.20f;

    float dist = distance(CameraPos.xyz, input.WorldPos);
    float fog = smoothstep(24.0f, 118.0f, dist) * 0.44f * CameraPos.w;
    lit = lerp(lit, float3(0.66f, 0.84f, 0.97f), fog);

    return MakeSceneOutput(float4(lit, 1.0f), kCameraOnlyVelocity);
}
