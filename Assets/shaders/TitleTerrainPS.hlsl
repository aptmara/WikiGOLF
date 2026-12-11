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
Texture2D g_GrassNormal : register(t1);
SamplerState g_Sampler : register(s0);

#include "ShadowSampling.hlsli"
#include "TemporalVelocity.hlsli"
#include "TitleAtmosphere.hlsli"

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

/**
 * @brief タイトル用コース地形ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 陰影・刈り目・大気遠近を適用したピクセルカラー
 */
SceneOutput main(PS_INPUT input) {
    float bunkerW = smoothstep(0.32f, 0.58f, input.Color.r) *
                    smoothstep(0.04f, 0.14f, input.Color.r - input.Color.b);
    float waterW = smoothstep(0.42f, 0.72f, input.Color.b) *
                   smoothstep(0.10f, 0.40f, input.Color.b - input.Color.r);
    float grassW = saturate(1.0f - bunkerW - waterW);

    float2 worldXZ = input.WorldPos.xz;
    float2 detailUv = worldXZ * 0.58f;
    float3 grassTexture = g_GrassTex.Sample(g_Sampler, detailUv).rgb;
    float texLuma = dot(grassTexture, float3(0.299f, 0.587f, 0.114f));
    float texContrast = lerp(0.91f, 1.10f, saturate(texLuma * 2.2f));
    float broadNoise = TerrainNoise(worldXZ * 0.22f);
    float fineNoise = TerrainNoise(worldXZ * 1.65f);
    float microNoise = TerrainNoise(worldXZ * 5.8f);

    float uCourse = smoothstep(-40.0f, -8.0f, worldXZ.y);
    float pathX = lerp(-2.2f, 0.0f, uCourse) + 1.8f * sin(worldXZ.y * 0.12f);
    float fairwayMask = (1.0f - smoothstep(3.6f, 6.2f, abs(worldXZ.x - pathX))) *
                        smoothstep(-43.0f, -38.0f, worldXZ.y) *
                        (1.0f - smoothstep(4.0f, 10.0f, worldXZ.y));
    float stripe = sin(worldXZ.x * 1.85f + sin(worldXZ.y * 0.08f) * 1.4f);
    float hillCrest = saturate(input.WorldPos.y * 0.11f);
    float gentleSlope = smoothstep(0.74f, 0.95f, input.Normal.y);
    float bgPathX = lerp(0.5f, -5.8f, smoothstep(9.0f, 22.0f, worldXZ.y)) +
                    1.4f * sin(worldXZ.y * 0.18f);
    float bgFairwayMask = (1.0f - smoothstep(3.0f, 5.2f, abs(worldXZ.x - bgPathX))) *
                          smoothstep(7.0f, 11.0f, worldXZ.y) *
                          (1.0f - smoothstep(29.0f, 33.0f, worldXZ.y)) *
                          gentleSlope;
    fairwayMask = saturate(max(fairwayMask, bgFairwayMask * 0.85f));
    float bgWingMask = max(smoothstep(2.0f, 10.0f, worldXZ.y),
                           smoothstep(9.0f, 18.0f, abs(worldXZ.x)) *
                               (1.0f - smoothstep(20.0f, 36.0f, abs(worldXZ.x)))) *
                       gentleSlope * (1.0f - fairwayMask);
    float bgStripe = sin((worldXZ.x * 0.95f + worldXZ.y * 0.35f) * 0.72f +
                         sin(worldXZ.y * 0.06f) * 1.3f);

    float3 roughAlbedo = float3(0.20f, 0.39f, 0.12f) *
                         (0.90f + broadNoise * 0.14f + (fineNoise - 0.5f) * 0.10f +
                          (microNoise - 0.5f) * 0.10f + hillCrest * 0.10f) *
                         (1.0f + bgStripe * 0.058f * bgWingMask);
    float3 fairwayAlbedo = float3(0.25f, 0.46f, 0.15f) *
                           (1.0f + stripe * 0.078f + (fineNoise - 0.5f) * 0.06f +
                            (microNoise - 0.5f) * 0.05f);
    float3 grassAlbedo = lerp(roughAlbedo, fairwayAlbedo, fairwayMask) * texContrast;
    float nearDetail = 1.0f - smoothstep(14.0f, 48.0f, distance(CameraPos.xyz, input.WorldPos));
    float3 naturalGrass = grassTexture * float3(1.10f, 1.12f, 1.25f);
    grassAlbedo = lerp(grassAlbedo, naturalGrass, nearDetail * (0.34f - 0.14f * fairwayMask));

    float teeBoxMask = smoothstep(2.5f, 1.7f, distance(worldXZ, float2(-2.2f, -39.5f)));
    float g0 = smoothstep(2.0f, 1.35f, distance(worldXZ, float2(-5.2f, -48.5f)));
    float g1 = smoothstep(2.0f, 1.35f, distance(worldXZ, float2(-5.6f, -25.0f)));
    float g2 = smoothstep(2.0f, 1.35f, distance(worldXZ, float2(8.5f, -15.5f)));
    float manicuredMask = saturate(max(teeBoxMask, max(g0, max(g1, g2))));
    float greenStripe = sin(worldXZ.x * 4.5f) * 0.035f;
    float3 manicuredAlbedo =
        float3(0.29f, 0.53f, 0.17f) *
        (1.0f + greenStripe + (fineNoise - 0.5f) * 0.04f) * texContrast;
    grassAlbedo = lerp(grassAlbedo, manicuredAlbedo, manicuredMask);

    float2 dGreen = (worldXZ - float2(-5.8f, 21.6f)) / float2(4.8f, 3.3f);
    float gAng = atan2(dGreen.y, dGreen.x);
    float nDist = length(dGreen) / (1.0f + 0.14f * sin(gAng * 2.0f - 0.6f));
    float distGreenMask = smoothstep(1.06f, 0.84f, nDist);
    float distCollarMask = smoothstep(1.36f, 1.10f, nDist) * (1.0f - distGreenMask);
    float valleyStripe = (sin(worldXZ.x * 2.6f) * 0.55f +
                          sin((worldXZ.x * 0.707f + worldXZ.y * 0.707f) * 2.6f) * 0.45f) *
                         0.072f;
    float3 distGreenAlbedo = float3(0.26f, 0.49f, 0.16f) *
                             (1.0f + valleyStripe + (fineNoise - 0.5f) * 0.04f) * texContrast;
    float3 distCollarAlbedo = float3(0.20f, 0.40f, 0.13f) *
                              (1.0f + (fineNoise - 0.5f) * 0.05f) * texContrast;
    grassAlbedo = lerp(grassAlbedo, distCollarAlbedo, distCollarMask);
    grassAlbedo = lerp(grassAlbedo, distGreenAlbedo, distGreenMask);

    float sandRipple = sin(dot(worldXZ, float2(0.85f, 0.52f)) * 9.5f +
                           TerrainNoise(worldXZ * 1.4f) * 1.8f);
    float sandGrain = TerrainHash(floor(worldXZ * 48.0f));
    float bunkerLipAo = lerp(0.84f, 1.0f, smoothstep(0.35f, 0.82f, bunkerW));
    float3 bunkerAlbedo = float3(0.90f, 0.84f, 0.68f) *
                          (0.95f + sandRipple * 0.03f + (sandGrain - 0.5f) * 0.06f) *
                          bunkerLipAo;
    float wetSand = smoothstep(0.02f, 0.38f, waterW);
    bunkerAlbedo = lerp(bunkerAlbedo, bunkerAlbedo * float3(0.68f, 0.65f, 0.60f), wetSand);
    float3 waterAlbedo = float3(0.07f, 0.24f, 0.32f);

    float2 pond = (worldXZ - float2(1.8f, -26.5f)) / float2(7.2f, 5.4f);
    float pondAngle = atan2(pond.y, pond.x);
    float pondShape = 1.0f + 0.11f * sin(pondAngle * 3.0f + 0.6f) +
                      0.06f * cos(pondAngle * 5.0f - 1.1f);
    float shoreDistance = length(pond) / pondShape;
    float shore = smoothstep(0.84f, 0.98f, shoreDistance) *
                  (1.0f - smoothstep(1.06f, 1.28f, shoreDistance));
    float bankNoise = TerrainNoise(worldXZ * 1.4f) * 0.55f +
                      TerrainNoise(worldXZ * 4.7f) * 0.45f;
    float3 dampSoil = lerp(float3(0.18f, 0.17f, 0.12f),
                           float3(0.35f, 0.31f, 0.22f), bankNoise);
    grassAlbedo = lerp(grassAlbedo, dampSoil, shore * 0.48f);
    bunkerAlbedo = lerp(bunkerAlbedo, dampSoil * 1.30f, shore * 0.62f);

    float bunkerRimShadow = 1.0f - 0.14f * smoothstep(0.01f, 0.14f, bunkerW) *
                            (1.0f - smoothstep(0.18f, 0.42f, bunkerW));
    grassAlbedo *= bunkerRimShadow;

    float wetness = saturate(MaterialFlags.w);
    float3 albedo = grassAlbedo * grassW + bunkerAlbedo * bunkerW + waterAlbedo * waterW;
    albedo *= lerp(1.0f, 0.78f, wetness * (grassW + bunkerW));

    float3 N = normalize(input.Normal);
    if (MaterialFlags.y > 0.5f && grassW > 0.01f) {
        float3 n = g_GrassNormal.Sample(g_Sampler, detailUv).xyz * 2.0f - 1.0f;
        float3 T = normalize(input.Tangent - N * dot(input.Tangent, N));
        float3 B = normalize(cross(N, T));
        float3 detailNormal = normalize(T * n.x + B * n.y + N * max(n.z, 0.2f));
        N = normalize(lerp(N, detailNormal, nearDetail * grassW * 0.28f));
    }
    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.WorldPos);

    float hemi = N.y * 0.5f + 0.5f;
    float3 ambient = lerp(float3(0.14f, 0.24f, 0.20f),
                          float3(0.30f, 0.40f, 0.46f), hemi);
    float diff = saturate((dot(N, L) + 0.20f) / 1.20f);
    float shadowVis = SampleShadow(input.ShadowPos, N, LightDir.xyz, ShadowParams.x);
    float shadow = lerp(0.56f, 1.0f, shadowVis);
    float2 cloudUv = worldXZ * 0.024f + float2(LightDir.w * 0.014f, LightDir.w * 0.007f);
    float cloudGobo = TerrainNoise(cloudUv) * 0.65f + TerrainNoise(cloudUv * 2.1f) * 0.35f;
    float cloudShadow = lerp(0.87f, 1.05f, smoothstep(0.30f, 0.74f, cloudGobo));

    float contactShade = lerp(0.88f, 1.0f, smoothstep(0.35f, 0.95f, N.y));
    float3 lit = albedo * (ambient * contactShade + float3(1.12f, 1.00f, 0.80f) * diff * 0.72f * shadow * cloudShadow);

    float3 H = normalize(L + V);
    float fairwaySheen = pow(saturate(dot(N, H)), 20.0f) *
                         (0.035f + 0.025f * abs(stripe)) * fairwayMask * grassW * cloudShadow;
    float sandSparkle = pow(saturate(sandGrain), 18.0f) *
                        pow(saturate(dot(N, V)), 4.0f) * 0.22f * bunkerW * shadow * cloudShadow;
    float rim = pow(1.0f - saturate(dot(N, V)), 3.2f) * saturate(N.y) * shadow * cloudShadow;
    float wetSpecular = pow(saturate(dot(N, H)), 72.0f) * wetness *
                        (grassW * 0.14f + bunkerW * 0.22f) * shadow * cloudShadow;
    lit += float3(0.82f, 0.90f, 1.0f) * wetSpecular;
    lit += float3(1.08f, 0.98f, 0.78f) * (fairwaySheen + sandSparkle);
    lit += float3(0.42f, 0.48f, 0.18f) * rim * (1.0f - bunkerW) * 0.20f;

    lit = ApplyTitleAtmosphere(lit, input.WorldPos, CameraPos, LightDir.xyz);

    return MakeSceneOutput(float4(lit, 1.0f), kCameraOnlyVelocity);
}
