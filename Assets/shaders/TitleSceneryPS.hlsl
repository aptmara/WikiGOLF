/**
 * @file TitleSceneryPS.hlsl
 * @brief タイトル演出の樹木・カップ縁などコース景観用ピクセルシェーダー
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

#include "ShadowSampling.hlsli"
#include "TemporalVelocity.hlsli"

/** @brief ピクセルシェーダー入力（TitleReflectiveVS と一致） */
struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 normal : NORMAL;
    float3 tangent : TANGENT;
    float3 bitangent : BINORMAL;
    float2 texCoord : TEXCOORD1;
    float4 color : COLOR0;
    float4 shadowPosition : TEXCOORD2;
};

float SceneryHash(float2 p) {
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float SceneryNoise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float a = SceneryHash(i);
    float b = SceneryHash(i + float2(1.0f, 0.0f));
    float c = SceneryHash(i + float2(0.0f, 1.0f));
    float d = SceneryHash(i + float2(1.0f, 1.0f));
    float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

/**
 * @brief コース景観ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @param isFront 表面フラグ
 * @return 半球光・木葉SSS・大気遠近フォグを適用したピクセルカラー
 */
SceneOutput main(PS_INPUT input, bool isFront : SV_IsFrontFace) {
    float3 N = normalize(input.normal);
    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.worldPos);

    float3 albedo = saturate(input.color.rgb);
    bool flagZ = (MaterialFlags.z > 0.5f);
    bool flagW = (MaterialFlags.w > 0.5f);
    bool isPetal = (flagZ && flagW);
    bool isFoliage = (flagZ && !flagW);
    bool isPolished = (!flagZ && flagW);
    if (isPetal && !isFront) {
        N = -N;
    }
    float leafMask = 0.0f;
    float canopyAo = 1.0f;
    if (isFoliage) {
        leafMask = smoothstep(0.02f, 0.08f, albedo.g - max(albedo.r, albedo.b));
        float nMacro = SceneryNoise(input.worldPos.xz * 0.85f + input.worldPos.y * 0.35f);
        float nMid = SceneryNoise(input.worldPos.xz * 2.15f - input.worldPos.y * 1.45f);
        float nMicro = SceneryNoise(input.worldPos.xz * 5.20f + input.worldPos.y * 3.10f);
        float leafVar = 0.78f + nMacro * 0.22f + (nMid - 0.5f) * 0.16f + (nMicro - 0.5f) * 0.14f;
        albedo *= lerp(1.0f, leafVar, leafMask);

        float barkWeight = (1.0f - leafMask) * smoothstep(0.02f, 0.10f, albedo.r - albedo.b);
        float barkGrain = SceneryNoise(float2((input.worldPos.x + input.worldPos.z) * 7.5f,
                                              input.worldPos.y * 1.4f));
        albedo *= lerp(1.0f, 0.84f + barkGrain * 0.28f, barkWeight);

        N = normalize(N + float3((nMid - 0.5f) * 0.42f, (nMicro - 0.5f) * 0.32f,
                                 (nMacro - 0.5f) * 0.42f) * leafMask);
        canopyAo = lerp(1.0f, lerp(0.68f, 1.0f, saturate(N.y * 0.5f + 0.5f)), leafMask);
    }

    float hemi = N.y * 0.5f + 0.5f;
    float3 ambient = isPetal
        ? float3(0.56f, 0.52f, 0.58f)
        : lerp(float3(0.15f, 0.24f, 0.13f),
               float3(0.36f, 0.48f, 0.54f), hemi) * canopyAo;

    float wrapDiff = isPetal
        ? saturate(abs(dot(N, L)) * 0.55f + 0.45f)
        : saturate((dot(N, L) + 0.28f) / 1.28f);
    float shadowVis = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float shadow = isPetal ? lerp(0.82f, 1.0f, shadowVis) : lerp(0.52f, 1.0f, shadowVis);
    float2 cloudUv = input.worldPos.xz * 0.024f + float2(LightDir.w * 0.014f, LightDir.w * 0.007f);
    float cloudGobo = SceneryNoise(cloudUv) * 0.65f + SceneryNoise(cloudUv * 2.1f) * 0.35f;
    float cloudShadow = lerp(0.87f, 1.05f, smoothstep(0.30f, 0.74f, cloudGobo));

    float3 lightColor = float3(1.14f, 1.00f, 0.78f);
    float3 lit = albedo * (ambient + lightColor * wrapDiff * 0.74f * shadow * cloudShadow);

    if (isFoliage) {
        float backSSS = pow(saturate(dot(V, -L)), 2.8f) * (0.28f + 0.16f * leafMask) *
                        hemi * cloudShadow;
        lit += albedo * float3(0.58f, 0.72f, 0.20f) * backSSS * (1.9f + 1.1f * leafMask);
        float wetness = saturate((1.0f - input.color.a) * 5.0f);
        float3 wetHalf = normalize(L + V);
        float wetGlint = pow(saturate(dot(N, wetHalf)), 85.0f) * wetness * leafMask * shadow;
        lit = lerp(lit, lit * 0.84f, wetness * leafMask);
        lit += float3(0.82f, 0.92f, 1.0f) * wetGlint * 0.35f;
    }
    if (isPetal) {
        float petalSSS = pow(saturate(dot(V, -L)), 2.2f) * 0.34f * cloudShadow;
        lit += albedo * float3(1.08f, 0.92f, 0.95f) * petalSSS;
    }
    if (isPolished) {
        float3 H = normalize(L + V);
        float spec = pow(saturate(dot(N, H)), 42.0f) * 0.28f * shadow * cloudShadow;
        lit += float3(1.08f, 1.02f, 0.88f) * spec;
    }

    float rim = pow(1.0f - saturate(dot(N, V)), 3.2f) * saturate(N.y) * 0.18f * shadow * cloudShadow;
    float3 rimColor = isPetal
        ? float3(1.05f, 0.94f, 0.96f)
        : (isPolished ? float3(1.00f, 0.95f, 0.84f)
                      : lerp(float3(0.75f, 0.90f, 0.65f), float3(1.04f, 0.96f, 0.62f), leafMask));
    lit += rimColor * rim;

    float dist = distance(CameraPos.xyz, input.worldPos);
    float fog = smoothstep(22.0f, 108.0f, dist) * 0.50f * CameraPos.w;
    float sunScatter = pow(saturate(dot(-V, L)), 5.0f);
    float3 fogColor = lerp(float3(0.66f, 0.84f, 0.97f),
                           float3(0.76f, 0.90f, 0.98f),
                           smoothstep(42.0f, 95.0f, dist)) +
                      float3(0.46f, 0.31f, 0.12f) * sunScatter;
    lit = lerp(lit, fogColor, fog);

    return MakeSceneOutput(float4(min(lit, 1.25f), input.color.a), kCameraOnlyVelocity);
}
