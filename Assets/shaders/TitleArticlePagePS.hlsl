/**
 * @file TitleArticlePagePS.hlsl
 * @brief タイトル演出の動的3D記事ページ用ピクセルシェーダー
 */

Texture2D g_PageTex : register(t0);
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
    float4 ArticleOverlayUv; /**< x: リンク発光, y: リンクU, z: リンクV, w: モーフ度 */
};

#include "ShadowSampling.hlsli"
#include "TemporalVelocity.hlsli"

struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD1;
    float4 color : COLOR0;
    float4 shadowPosition : TEXCOORD2;
};

float PaperGrain(float2 uv) {
    float2 p = floor(uv * 900.0f);
    return frac(sin(dot(p, float2(12.9898f, 78.233f))) * 43758.5453f);
}

SceneOutput main(PS_INPUT input, bool isFront : SV_IsFrontFace) {
    float2 uv = saturate(input.texCoord);
    float3 texFront = g_PageTex.Sample(g_Sampler, uv).rgb;
    float3 texBack = lerp(float3(0.95f, 0.94f, 0.89f), texFront, 0.16f);
    float3 baseTex = isFront ? texFront : texBack;

    float grain = (PaperGrain(uv) - 0.5f) * 0.025f;
    float3 albedo = saturate(baseTex * input.color.rgb + grain);

    float borderX = min(uv.x, 1.0f - uv.x);
    float borderY = min(uv.y, 1.0f - uv.y);
    float border = 1.0f - smoothstep(0.012f, 0.018f, min(borderX, borderY));
    albedo = lerp(albedo, float3(0.86f, 0.72f, 0.30f), border * 0.85f);

    float3 geomN = normalize(input.normal);
    float3 N = isFront ? geomN : -geomN;
    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.worldPos);

    float diff = max(dot(N, L), 0.0f);
    float backDiff = max(dot(-N, L), 0.0f);
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float3 ambient = float3(0.46f, 0.48f, 0.52f);
    float3 lightColor = float3(1.0f, 0.98f, 0.94f);
    float3 translucency = float3(1.0f, 0.96f, 0.88f) * (backDiff * 0.28f * shadow);

    float fresnel = pow(1.0f - saturate(dot(N, V)), 3.2f);
    float3 R = reflect(-V, N);
    float3 envColor = g_EnvMap.Sample(g_Sampler, R).rgb;

    float3 lit = albedo * (ambient + lightColor * (diff * 0.68f * shadow) + translucency);
    lit += envColor * fresnel * 0.18f;

    float linkGlow = max(ArticleOverlayUv.x, 0.0f);
    if (linkGlow > 0.001f) {
        float2 delta = (uv - ArticleOverlayUv.yz) * float2(1.0f, 1.25f);
        float d = length(delta);
        float core = exp(-d * d * 24.0f);
        float ring = exp(-pow((d - 0.14f - linkGlow * 0.06f) / 0.035f, 2.0f));
        float3 portalColor = lerp(float3(0.25f, 0.68f, 1.35f),
                                  float3(1.25f, 1.05f, 0.48f), saturate(linkGlow * 0.6f));
        lit += portalColor * (core * 0.65f + ring * 0.95f) * min(linkGlow, 1.8f);
    }

    float morph = saturate(ArticleOverlayUv.w);
    if (morph > 0.001f) {
        float lonLine = 1.0f - smoothstep(0.0f, 0.045f, abs(frac(uv.x * 12.0f) - 0.5f));
        float latLine = 1.0f - smoothstep(0.0f, 0.055f, abs(frac(uv.y * 6.0f) - 0.5f));
        float grid = max(lonLine, latLine);
        float3 morphGlow = lerp(float3(0.32f, 0.78f, 1.35f),
                                float3(1.25f, 1.05f, 0.45f), 0.55f);
        lit = lerp(lit, albedo * 0.85f + float3(0.88f, 0.93f, 0.98f) * 0.15f, morph * 0.45f);
        lit += morphGlow * (grid * 0.90f + fresnel * 0.85f) * morph;
    }

    return MakeSceneOutput(float4(min(lit, 2.0f), input.color.a), kCameraOnlyVelocity);
}
