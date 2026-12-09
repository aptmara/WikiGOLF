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

SceneOutput main(PS_INPUT input) {
    float3 albedo = input.color.rgb;
    if (MaterialFlags.x > 0.5f) {
        albedo *= g_DiffuseTex.Sample(g_Sampler, input.texCoord).rgb;
    }

    float nLenSq = dot(input.normal, input.normal);
    float3 N = (nLenSq > 1.0e-6f) ? normalize(input.normal) : float3(0.0f, 1.0f, 0.0f);
    if (MaterialFlags.y > 0.5f) {
        float tLenSq = dot(input.tangent, input.tangent);
        float bLenSq = dot(input.bitangent, input.bitangent);
        if (tLenSq > 1.0e-6f && bLenSq > 1.0e-6f) {
            float3 T = normalize(input.tangent);
            float3 B = normalize(input.bitangent);
            float3 nSample = g_NormalTex.Sample(g_Sampler, input.texCoord).xyz * 2.0f - 1.0f;
            float3 perturbed = normalize(T * nSample.x + B * nSample.y + N * nSample.z);
            N = perturbed;
        }
    }

    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);

    float3 skyAmbient = float3(0.58f, 0.66f, 0.78f);
    float3 turfBounce = float3(0.28f, 0.38f, 0.22f);
    float3 ambient = lerp(turfBounce, skyAmbient, N.y * 0.5f + 0.5f);

    float diff = saturate((dot(N, L) + 0.15f) / 1.15f) * shadow;
    float3 lit = albedo * (ambient * 0.68f + float3(1.0f, 0.98f, 0.94f) * diff * 0.68f);

    float fresnel = 0.04f + 0.44f * pow(1.0f - saturate(dot(N, V)), 3.6f);
    float3 envRefl = g_EnvMap.Sample(g_Sampler, reflect(-V, N)).rgb;
    lit = lerp(lit, envRefl, fresnel * 0.52f);

    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), 110.0f) * 0.58f * shadow;
    float rim = pow(1.0f - saturate(dot(N, V)), 3.8f) * 0.18f;
    lit += float3(1.0f, 0.99f, 0.94f) * spec + float3(1.0f, 0.96f, 0.86f) * rim;

    return MakeSceneOutput(float4(min(lit, 1.18f), input.color.a), kCameraOnlyVelocity);
}
