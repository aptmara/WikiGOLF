/**
 * @file TitleReflectivePS.hlsl
 * @brief タイトル演出の環境マップ反射・クリアコート対応ピクセルシェーダー
 */

Texture2D g_DiffuseTex : register(t0);
Texture2D g_NormalTex : register(t1);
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
    float3 normal : NORMAL;
    float3 tangent : TANGENT;
    float3 bitangent : BINORMAL;
    float2 texCoord : TEXCOORD1;
    float4 color : COLOR0;
    float4 shadowPosition : TEXCOORD2;
};

float3 FilmicSoftKnee(float3 color) {
    float3 knee = max(color - 0.84f, 0.0f);
    return min(color, 0.84f) + (knee / (1.0f + knee * 1.65f)) * 0.36f;
}

SceneOutput main(PS_INPUT input) {
    float3 albedo = input.color.rgb;
    if (MaterialFlags.x > 0.5f) {
        albedo *= g_DiffuseTex.Sample(g_Sampler, input.texCoord).rgb;
    }

    float nLenSq = dot(input.normal, input.normal);
    float3 N = (nLenSq > 1.0e-6f) ? normalize(input.normal) : float3(0.0f, 1.0f, 0.0f);
    float dimpleAo = 1.0f;
    if (MaterialFlags.y > 0.5f) {
        float tLenSq = dot(input.tangent, input.tangent);
        float bLenSq = dot(input.bitangent, input.bitangent);
        if (tLenSq > 1.0e-6f && bLenSq > 1.0e-6f) {
            float3 T = normalize(input.tangent);
            float3 B = normalize(input.bitangent);
            float3 nSample = g_NormalTex.Sample(g_Sampler, input.texCoord).xyz * 2.0f - 1.0f;
            float dimpleSlope = saturate(length(nSample.xy));
            dimpleAo = 1.0f - dimpleSlope * 0.24f;
            float3 perturbed = normalize(T * nSample.x + B * nSample.y + N * nSample.z);
            N = perturbed;
        }
    }
    albedo *= dimpleAo;

    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);

    float3 skyAmbient = float3(0.58f, 0.65f, 0.76f);
    float3 turfBounce = float3(0.28f, 0.40f, 0.24f);
    float3 ambient = lerp(turfBounce, skyAmbient, N.y * 0.5f + 0.5f);

    float diff = saturate((dot(N, L) + 0.06f) / 1.06f) * shadow;
    float frontFill = saturate(dot(N, normalize(V + float3(0.0f, 0.25f, 0.0f)))) * 0.22f;
    float3 lit = albedo * (ambient * 0.62f + float3(1.0f, 0.98f, 0.94f) * (diff * 0.64f + frontFill));

    float fresnel = 0.04f + 0.44f * pow(1.0f - saturate(dot(N, V)), 3.6f);
    float3 envRefl = g_EnvMap.Sample(g_Sampler, reflect(-V, N)).rgb;
    lit = lerp(lit, envRefl, fresnel * 0.42f);

    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), 128.0f) * 0.48f * shadow;
    float rim = pow(1.0f - saturate(dot(N, V)), 4.0f) * 0.14f;
    lit += float3(1.0f, 0.99f, 0.94f) * spec + float3(1.0f, 0.96f, 0.86f) * rim;

    float birthGlow = saturate(ArticleOverlayUv.x);
    if (birthGlow > 0.001f) {
        float sweepY = saturate(ArticleOverlayUv.y);
        float band = exp(-pow((input.worldPos.y - (2.70f + (sweepY - 0.5f) * 3.4f)) * 2.2f, 2.0f));
        float ndv = saturate(dot(N, V));
        float fresnelBirth = pow(1.0f - ndv, 2.3f);
        lit *= lerp(1.0f, 0.84f, birthGlow * saturate(N.y * 0.7f + 0.3f));
        lit += float3(1.12f, 0.80f, 0.22f) * fresnelBirth * birthGlow * 0.42f;
        lit += float3(0.38f, 0.82f, 1.18f) * band * birthGlow * 0.24f * (1.0f - ndv * 0.50f);
    }

    lit = FilmicSoftKnee(lit);
    return MakeSceneOutput(float4(lit, input.color.a), kCameraOnlyVelocity);
}
