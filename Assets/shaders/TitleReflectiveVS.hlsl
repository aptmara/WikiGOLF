/**
 * @file TitleReflectiveVS.hlsl
 * @brief タイトル演出の環境マップ反射・法線マップ対応頂点シェーダー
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
    float3 normal : NORMAL;
    float3 tangent : TANGENT;
    float3 bitangent : BINORMAL;
    float2 texCoord : TEXCOORD1;
    float4 color : COLOR0;
    float4 shadowPosition : TEXCOORD2;
};

PS_INPUT main(VS_INPUT input) {
    PS_INPUT output = (PS_INPUT)0;
    float4 worldPos = mul(float4(input.position, 1.0f), World);
    float3x3 world3x3 = (float3x3)World;

    output.worldPos = worldPos.xyz;
    output.position = mul(mul(worldPos, View), Projection);
    output.normal = mul(input.normal, world3x3);
    output.tangent = mul(input.tangent, world3x3);
    output.bitangent = mul(input.bitangent, world3x3);
    output.texCoord = input.texCoord;

    float4 vcolor = (input.color.a <= 0.0001f && all(input.color.rgb == 0))
                        ? float4(1.0f, 1.0f, 1.0f, 1.0f)
                        : input.color;
    output.color = vcolor * MaterialColor;
    output.shadowPosition = mul(worldPos, ShadowViewProjection);
    return output;
}
