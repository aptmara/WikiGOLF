/**
 * @file TitleWaterVS.hlsl
 * @brief タイトル演出の波紋付き水面用頂点シェーダー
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
    float4 ArticleOverlayUv; /**< x: スキップX, y: スキップZ, z: 経過秒(<0で未発生), w: 波紋強度 */
};

struct VS_INPUT {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD0;
    float4 color : COLOR0;
    float3 tangent : TANGENT;
    float3 bitangent : BINORMAL;
};

struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
    float4 shadowPosition : TEXCOORD2;
};

PS_INPUT main(VS_INPUT input) {
    PS_INPUT output = (PS_INPUT)0;
    float4 worldPos = mul(float4(input.position, 1.0f), World);
    float time = LightDir.w;

    float h = sin(worldPos.x * 1.15f + time * 1.45f) * 0.011f +
              cos(worldPos.z * 1.35f - time * 1.15f) * 0.009f +
              sin((worldPos.x * 0.7f - worldPos.z * 0.8f) * 1.6f + time * 2.1f) * 0.005f;

    float skipAge = ArticleOverlayUv.z;
    if (skipAge >= 0.0f && skipAge < 6.5f) {
        float2 delta = worldPos.xz - ArticleOverlayUv.xy;
        float r = length(delta);
        float front1 = skipAge * 6.2f;
        float d1 = r - front1;
        float w1 = exp(-d1 * d1 * 1.4f) * cos(d1 * 5.2f) * exp(-skipAge * 0.42f);

        float age2 = max(skipAge - 0.22f, 0.0f);
        float front2 = age2 * 5.4f;
        float d2 = r - front2;
        float w2 = (skipAge > 0.22f)
                       ? exp(-d2 * d2 * 1.6f) * cos(d2 * 4.8f) * exp(-age2 * 0.48f) * 0.65f
                       : 0.0f;

        h += (w1 + w2) * 0.085f * ArticleOverlayUv.w;
    }

    worldPos.y += h;
    output.worldPos = worldPos.xyz;
    output.position = mul(mul(worldPos, View), Projection);
    output.texCoord = input.texCoord;
    output.shadowPosition = mul(worldPos, ShadowViewProjection);
    return output;
}
