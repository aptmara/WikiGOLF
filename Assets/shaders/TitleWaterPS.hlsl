/**
 * @file TitleWaterPS.hlsl
 * @brief タイトル演出の波紋・環境マップ反射付き水面ピクセルシェーダー
 */

TextureCube g_EnvMap : register(t13);
SamplerState g_Sampler : register(s0);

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

struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
    float4 shadowPosition : TEXCOORD2;
};

SceneOutput main(PS_INPUT input) {
    float2 centered = (input.texCoord - 0.5f) * 2.0f;
    float edgeR = length(centered);
    clip(1.02f - edgeR);

    float time = LightDir.w;
    float2 wp = input.worldPos.xz;

    float2 grad = float2(
        cos(wp.x * 2.3f + wp.y * 0.9f + time * 1.9f) * 0.055f +
            cos(wp.x * 4.8f - wp.y * 3.1f - time * 2.7f) * 0.032f,
        sin(wp.y * 2.6f - wp.x * 1.1f - time * 1.6f) * 0.052f +
            sin(wp.y * 5.2f + wp.x * 2.7f + time * 2.4f) * 0.028f);

    float foam = 0.0f;
    float skipAge = ArticleOverlayUv.z;
    if (skipAge >= 0.0f && skipAge < 6.5f) {
        float2 delta = wp - ArticleOverlayUv.xy;
        float r = max(length(delta), 0.001f);
        float2 dir = delta / r;

        float d1 = r - skipAge * 6.2f;
        float env1 = exp(-d1 * d1 * 1.3f) * exp(-skipAge * 0.42f);
        float slope1 = (-2.0f * d1 * 1.3f * cos(d1 * 5.2f) - 5.2f * sin(d1 * 5.2f)) * env1;

        float age2 = max(skipAge - 0.22f, 0.0f);
        float d2 = r - age2 * 5.4f;
        float env2 = (skipAge > 0.22f) ? exp(-d2 * d2 * 1.5f) * exp(-age2 * 0.48f) * 0.65f : 0.0f;
        float slope2 = (-2.0f * d2 * 1.5f * cos(d2 * 4.8f) - 4.8f * sin(d2 * 4.8f)) * env2;

        grad += dir * ((slope1 + slope2) * 0.055f * ArticleOverlayUv.w);
        float crest = max(0.0f, cos(d1 * 5.2f)) * env1 + max(0.0f, cos(d2 * 4.8f)) * env2;
        foam += saturate(crest * 0.55f);
    }

    float3 N = normalize(float3(-grad.x, 1.0f, -grad.y));
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float3 L = normalize(-LightDir.xyz);

    float fresnel = 0.06f + 0.90f * pow(1.0f - saturate(dot(N, V)), 4.2f);
    float3 R = reflect(-V, N);
    float3 envRefl = g_EnvMap.Sample(g_Sampler, R).rgb;

    float shallowFactor = smoothstep(0.25f, 0.92f, edgeR);
    float3 deepCol = float3(0.03f, 0.20f, 0.34f);
    float3 shallowCol = float3(0.12f, 0.48f, 0.56f);
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float3 waterBase = lerp(deepCol, shallowCol, shallowFactor) * (0.68f + 0.38f * shadow);

    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), 160.0f) * 1.45f * shadow;
    float shoreFoam = smoothstep(0.76f, 0.94f, edgeR) * (1.0f - smoothstep(0.94f, 1.0f, edgeR)) * 0.16f;
    float3 foamCol = float3(0.90f, 0.96f, 1.0f) * saturate(foam + shoreFoam);

    float3 color = lerp(waterBase, envRefl * 1.08f, fresnel) + float3(1.0f, 0.98f, 0.90f) * spec + foamCol;
    float edgeAlpha = 1.0f - smoothstep(0.76f, 1.0f, edgeR);
    float alpha = saturate(lerp(0.84f, 0.96f, fresnel) * edgeAlpha * MaterialColor.a);

    return MakeSceneOutput(float4(min(color, 1.8f), alpha), kCameraOnlyVelocity);
}
