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

/**
 * @brief コース景観ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 半球光・木葉SSS・大気遠近フォグを適用したピクセルカラー
 */
SceneOutput main(PS_INPUT input) {
    float3 N = normalize(input.normal);
    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.worldPos);

    float3 albedo = saturate(input.color.rgb);
    bool isFoliage = (MaterialFlags.z > 0.5f);
    if (isFoliage) {
        float leafVar = 0.94f + 0.12f * sin(input.worldPos.x * 1.9f + input.worldPos.z * 1.5f) *
                                       cos(input.worldPos.y * 2.4f);
        albedo *= leafVar;
    }

    float hemi = N.y * 0.5f + 0.5f;
    float3 ambient = lerp(float3(0.16f, 0.25f, 0.14f),
                          float3(0.36f, 0.48f, 0.54f), hemi);

    float wrapDiff = saturate((dot(N, L) + 0.28f) / 1.28f);
    float shadowVis = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float shadow = lerp(0.54f, 1.0f, shadowVis);

    float3 lightColor = float3(1.06f, 0.99f, 0.87f);
    float3 lit = albedo * (ambient + lightColor * wrapDiff * 0.72f * shadow);

    if (isFoliage) {
        float backSSS = pow(saturate(dot(V, -L)), 3.0f) * 0.24f * hemi;
        lit += albedo * float3(0.45f, 0.58f, 0.18f) * backSSS * 2.2f;
    }

    float rim = pow(1.0f - saturate(dot(N, V)), 3.2f) * saturate(N.y) * 0.16f * shadow;
    lit += float3(0.75f, 0.90f, 0.65f) * rim;

    float dist = distance(CameraPos.xyz, input.worldPos);
    float fog = smoothstep(24.0f, 118.0f, dist) * 0.44f * CameraPos.w;
    lit = lerp(lit, float3(0.66f, 0.84f, 0.97f), fog);

    return MakeSceneOutput(float4(min(lit, 1.25f), input.color.a), kCameraOnlyVelocity);
}
