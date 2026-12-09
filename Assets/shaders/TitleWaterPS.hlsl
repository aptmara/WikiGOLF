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
    float splashCore = exp(-r * r * 2.2f) * exp(-age * 2.6f);
    foam += saturate(pow(saturate(crest), 2.8f) * 0.42f + splashCore * 0.32f);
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
    clip(0.99f - organicR);

    float time = LightDir.w;
    float2 wp = input.worldPos.xz;

    float2 grad = float2(
        cos(wp.x * 2.3f + wp.y * 0.9f + time * 1.9f) * 0.022f +
            cos(wp.x * 4.8f - wp.y * 3.1f - time * 2.7f) * 0.015f +
            cos(wp.x * 9.5f + wp.y * 6.4f + time * 3.8f) * 0.009f,
        sin(wp.y * 2.6f - wp.x * 1.1f - time * 1.6f) * 0.020f +
            sin(wp.y * 5.2f + wp.x * 2.7f + time * 2.4f) * 0.013f +
            sin(wp.y * 10.2f - wp.x * 5.8f - time * 3.4f) * 0.008f);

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
            foam += wakeMask * 0.24f;
        }
    }

    float3 N = normalize(float3(-grad.x, 1.0f, -grad.y));
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float3 L = normalize(-LightDir.xyz);

    float fresnel = 0.08f + 0.88f * pow(1.0f - saturate(dot(N, V)), 3.8f);
    float3 R = reflect(-V, N);
    float3 rDir = normalize(R);
    float3 envRefl = g_EnvMap.Sample(g_Sampler, R).rgb;

    float rSun = saturate(dot(rDir, L));
    envRefl += float3(1.08f, 0.96f, 0.78f) * (pow(rSun, 24.0f) * 0.22f + pow(rSun, 180.0f) * 0.65f);

    float az = atan2(R.z, R.x);
    float ridgeH = 0.14f + 0.05f * sin(az * 3.0f + 0.7f) + 0.03f * sin(az * 9.0f - 1.2f);
    float hillMask = 1.0f - smoothstep(ridgeH - 0.04f, ridgeH + 0.04f, R.y);
    float3 hillRefl = lerp(float3(0.09f, 0.24f, 0.10f),
                           float3(0.18f, 0.39f, 0.14f), saturate(R.y * 5.0f + 0.2f));
    envRefl = lerp(envRefl, hillRefl, hillMask * 0.68f);

    float pDot0 = saturate(dot(rDir, normalize(float3(-0.4f, 2.95f, -30.6f) - input.worldPos)));
    float pDot1 = saturate(dot(rDir, normalize(float3(2.6f, 3.45f, -19.8f) - input.worldPos)));
    float pageRefl = pow(pDot0, 22.0f) + pow(pDot1, 22.0f);
    envRefl += float3(0.95f, 0.97f, 1.02f) * pageRefl * 0.28f;

    float shallowFactor = smoothstep(0.25f, 0.92f, organicR);
    float3 deepCol = float3(0.02f, 0.16f, 0.28f);
    float3 shallowCol = float3(0.12f, 0.44f, 0.48f);
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float2 cUv1 = wp * 1.45f + float2(time * 0.42f, -time * 0.31f);
    float2 cUv2 = wp * 2.15f + float2(-time * 0.36f, time * 0.48f);
    float net1 = 1.0f - abs(sin(cUv1.x + sin(cUv1.y * 1.3f) * 0.65f));
    float net2 = 1.0f - abs(cos(cUv2.y + sin(cUv2.x * 1.25f) * 0.60f));
    float caustic = (pow(saturate(net1 * net2), 4.0f) * 0.85f +
                     pow(saturate(net1), 6.0f) * 0.25f) *
                    (0.24f + 0.46f * shallowFactor) * shadow;
    float bedTex = sin(wp.x * 5.2f) * cos(wp.y * 4.8f) * 0.5f + 0.5f;
    float3 bedTint = lerp(shallowCol, shallowCol * (0.86f + 0.24f * bedTex),
                          shallowFactor * 0.65f);
    float3 waterBase = lerp(deepCol, bedTint, shallowFactor) *
                       (0.70f + 0.36f * shadow) +
                       float3(0.22f, 0.72f, 0.78f) * caustic;

    float3 H = normalize(L + V);
    float specSharp = pow(saturate(dot(N, H)), 320.0f) * 2.15f * shadow;
    float specBroad = pow(saturate(dot(N, H)), 48.0f) * 0.20f * shadow;
    float sparkleA = sin(wp.x * 13.5f + wp.y * 8.2f + time * 4.4f);
    float sparkleB = sin(wp.x * 9.8f - wp.y * 14.3f - time * 3.7f);
    float sparklePattern = pow(saturate(sparkleA * sparkleB * 0.5f + 0.5f), 14.0f);
    float diamondSparkle = sparklePattern * pow(saturate(dot(N, H)), 90.0f) * shadow * 2.4f;
    float shoreWave = 0.13f + 0.07f * sin(ang * 14.0f + time * 1.4f);
    float shoreFoam = smoothstep(0.76f, 0.93f, organicR) *
                      (1.0f - smoothstep(0.93f, 1.0f, organicR)) * shoreWave;
    float3 foamCol = float3(0.86f, 0.97f, 1.0f) * saturate(foam + shoreFoam);

    float3 color = lerp(waterBase, envRefl * 1.08f, fresnel) +
                   float3(1.0f, 0.98f, 0.90f) * (specSharp + specBroad + diamondSparkle) +
                   foamCol;
    float edgeAlpha = 1.0f - smoothstep(0.68f, 0.98f, organicR);
    float alpha = saturate(lerp(0.84f, 0.96f, fresnel) * edgeAlpha * MaterialColor.a);

    return MakeSceneOutput(float4(min(color, 1.8f), alpha), kCameraOnlyVelocity);
}
