/**
 * @file TitleRibbonPS.hlsl
 * @brief タイトル演出の連続3Dリボントレイル・リンク光アーチ用ピクセルシェーダー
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

#include "TemporalVelocity.hlsli"

struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD1;
    float4 color : COLOR0;
    float4 shadowPosition : TEXCOORD2;
};

SceneOutput main(PS_INPUT input) {
    float across = abs(input.texCoord.x * 2.0f - 1.0f);
    float core = exp(-across * across * 9.0f);
    float halo = pow(saturate(1.0f - across), 2.2f);
    float pulse = 0.80f + 0.25f * sin(input.texCoord.y * 22.0f - LightDir.w * 10.0f);
    float3 rgb = lerp(input.color.rgb, float3(1.45f, 1.48f, 1.55f), core * 0.72f) * pulse;
    float nearFade = smoothstep(0.45f, 1.90f, length(input.worldPos - CameraPos.xyz));
    float alpha = saturate((core * 0.90f + halo * 0.50f) * input.color.a) * nearFade;
    return MakeSceneOutput(float4(rgb * alpha, alpha), kCameraOnlyVelocity);
}
