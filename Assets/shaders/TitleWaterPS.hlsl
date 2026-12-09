/**
 * @file TitleWaterPS.hlsl
 * @brief タイトル演出の2点波紋干渉・コースティクス・太陽スパークル付き水面ピクセルシェーダー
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

/** @brief ピクセルシェーダー入力 */
struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
    float4 shadowPosition : TEXCOORD2;
    float2 skip2XZ : TEXCOORD3;
};

void AccumulateSkipGradient(float2 wp, float2 center, float age, float speed,
                            float strength, inout float2 grad, inout float foam) {
    if (age < 0.0f || age >= 6.5f) {
        return;
    }
    float2 delta = wp - center;
    float r = max(length(delta), 0.001f);
    float2 dir = delta / r;

    float d1 = r - age * speed;
    float env1 = exp(-d1 * d1 * 1.35f) * exp(-age * 0.40f);
    float slope1 = (-2.0f * d1 * 1.35f * cos(d1 * 5.2f) - 5.2f * sin(d1 * 5.2f)) * env1;

    float age2 = max(age - 0.22f, 0.0f);
    float d2 = r - age2 * (speed * 0.88f);
    float env2 = (age > 0.22f) ? exp(-d2 * d2 * 1.55f) * exp(-age2 * 0.46f) * 0.65f : 0.0f;
    float slope2 = (-2.0f * d2 * 1.55f * cos(d2 * 4.8f) - 4.8f * sin(d2 * 4.8f)) * env2;

    grad += dir * ((slope1 + slope2) * 0.062f * strength);
    float crest = max(0.0f, cos(d1 * 5.2f)) * env1 + max(0.0f, cos(d2 * 4.8f)) * env2;
    foam += saturate(crest * 0.58f);
}

/**
 * @brief タイトル水面ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 干渉波紋・コースティクス・反射適用済みカラー
 */
SceneOutput main(PS_INPUT input) {
    float2 centered = (input.texCoord - 0.5f) * 2.0f;
    float edgeR = length(centered);
    float ang = atan2(centered.y, centered.x);
    float organicR = edgeR / (1.0f + 0.08f * sin(ang * 3.0f + 0.6f) +
                              0.05f * cos(ang * 5.0f - 1.1f));
    clip(1.03f - organicR);

    float time = LightDir.w;
    float2 wp = input.worldPos.xz;

    float2 grad = float2(
        cos(wp.x * 2.3f + wp.y * 0.9f + time * 1.9f) * 0.055f +
            cos(wp.x * 4.8f - wp.y * 3.1f - time * 2.7f) * 0.032f +
            cos(wp.x * 9.5f + wp.y * 6.4f + time * 3.8f) * 0.015f,
        sin(wp.y * 2.6f - wp.x * 1.1f - time * 1.6f) * 0.052f +
            sin(wp.y * 5.2f + wp.x * 2.7f + time * 2.4f) * 0.028f +
            sin(wp.y * 10.2f - wp.x * 5.8f - time * 3.4f) * 0.014f);

    float foam = 0.0f;
    float2 skip1XZ = ArticleOverlayUv.xy;
    float2 skip2XZ = input.skip2XZ;
    float skip1Age = ArticleOverlayUv.z;
    float skip2Age = ArticleOverlayUv.w;

    AccumulateSkipGradient(wp, skip1XZ, skip1Age, 6.0f, 1.0f, grad, foam);
    AccumulateSkipGradient(wp, skip2XZ, skip2Age, 5.6f, 0.92f, grad, foam);

    if (skip1Age >= 0.0f && skip1Age < 5.5f) {
        float2 seg = skip2XZ - skip1XZ;
        float segLen = max(length(seg), 0.001f);
        float2 dir = seg / segLen;
        float2 rel = wp - skip1XZ;
        float along = dot(rel, dir);
        float u = saturate(along / segLen);
        float travel = (skip2Age >= 0.0f) ? 1.0f : saturate(skip1Age / 0.64f);
        if (u <= travel + 0.02f) {
            float perp = length(rel - dir * clamp(along, 0.0f, segLen));
            float wakeMask = exp(-perp * perp * 6.5f) *
                             (1.0f - smoothstep(0.6f, 4.5f, skip1Age));
            foam += wakeMask * 0.36f;
        }
    }

    float3 N = normalize(float3(-grad.x, 1.0f, -grad.y));
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float3 L = normalize(-LightDir.xyz);

    float fresnel = 0.06f + 0.90f * pow(1.0f - saturate(dot(N, V)), 4.2f);
    float3 R = reflect(-V, N);
    float3 envRefl = g_EnvMap.Sample(g_Sampler, R).rgb;

    float shallowFactor = smoothstep(0.25f, 0.92f, organicR);
    float3 deepCol = float3(0.03f, 0.21f, 0.36f);
    float3 shallowCol = float3(0.14f, 0.50f, 0.58f);
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float causticWave = sin(wp.x * 2.4f + time * 1.7f) *
                        cos(wp.y * 2.6f - time * 1.4f) * 0.5f + 0.5f;
    float caustic = pow(saturate(causticWave), 3.0f) *
                    (0.18f + 0.32f * shallowFactor) * shadow;
    float3 waterBase = lerp(deepCol, shallowCol, shallowFactor) *
                       (0.70f + 0.36f * shadow) +
                       float3(0.22f, 0.68f, 0.72f) * caustic;

    float3 H = normalize(L + V);
    float specSharp = pow(saturate(dot(N, H)), 220.0f) * 1.75f * shadow;
    float specBroad = pow(saturate(dot(N, H)), 42.0f) * 0.28f * shadow;
    float shoreFoam = smoothstep(0.76f, 0.93f, organicR) *
                      (1.0f - smoothstep(0.93f, 1.0f, organicR)) * 0.16f;
    float3 foamCol = float3(0.92f, 0.97f, 1.0f) * saturate(foam + shoreFoam);

    float3 color = lerp(waterBase, envRefl * 1.08f, fresnel) +
                   float3(1.0f, 0.98f, 0.90f) * (specSharp + specBroad) +
                   foamCol;
    float edgeAlpha = 1.0f - smoothstep(0.74f, 1.0f, organicR);
    float alpha = saturate(lerp(0.84f, 0.96f, fresnel) * edgeAlpha * MaterialColor.a);

    return MakeSceneOutput(float4(min(color, 1.8f), alpha), kCameraOnlyVelocity);
}
