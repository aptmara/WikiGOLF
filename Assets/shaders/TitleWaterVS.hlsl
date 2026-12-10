/**
 * @file TitleWaterVS.hlsl
 * @brief タイトル演出の2点波紋干渉・航跡付き水面頂点シェーダー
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
    float4 ArticleOverlayUv; /**< xy: 第1スキップXZ, z: 第1経過秒, w: 第2経過秒 */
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
    float2 skip2XZ : TEXCOORD3;
};

float EvalSkipWave(float2 wp, float2 center, float age, float speed,
                   float strength) {
    if (age < 0.0f || age >= 6.5f) {
        return 0.0f;
    }
    float2 delta = wp - center;
    float r = length(delta);
    float d1 = r - age * speed;
    float w1 = exp(-d1 * d1 * 1.45f) * cos(d1 * 5.2f) * exp(-age * 0.40f);

    float age2 = max(age - 0.22f, 0.0f);
    float d2 = r - age2 * (speed * 0.88f);
    float w2 = (age > 0.22f)
                   ? exp(-d2 * d2 * 1.65f) * cos(d2 * 4.8f) * exp(-age2 * 0.46f) * 0.65f
                   : 0.0f;
    return (w1 + w2) * strength;
}

float EvalKelvinWake(float2 wp, float2 p1, float2 p2, float age1, float age2) {
    if (age1 < 0.0f || age1 >= 5.5f) {
        return 0.0f;
    }
    float2 seg = p2 - p1;
    float segLen = max(length(seg), 0.001f);
    float2 dir = seg / segLen;
    float2 rel = wp - p1;
    float along = dot(rel, dir);
    float u = saturate(along / segLen);
    float travel = (age2 >= 0.0f) ? 1.0f : saturate(age1 / max(0.64f, 0.01f));
    if (u > travel + 0.02f) {
        return 0.0f;
    }
    float perp = length(rel - dir * clamp(along, 0.0f, segLen));
    float env = exp(-perp * perp * 2.4f) * (1.0f - smoothstep(0.5f, 5.5f, age1));
    return sin(perp * 11.0f - along * 3.8f - LightDir.w * 7.0f) * 0.024f * env;
}

/**
 * @brief タイトル水面頂点シェーダーメインエントリ
 * @param input 頂点入力情報
 * @return 波紋干渉・ケルビン航跡変位後の頂点出力
 */
PS_INPUT main(VS_INPUT input) {
    PS_INPUT output = (PS_INPUT)0;
    float4 worldPos = mul(float4(input.position, 1.0f), World);
    float time = LightDir.w;

    float h = sin(worldPos.x * 1.15f + time * 1.45f) * 0.0065f +
              cos(worldPos.z * 1.35f - time * 1.15f) * 0.0052f +
              sin((worldPos.x * 0.7f - worldPos.z * 0.8f) * 1.85f + time * 2.3f) * 0.0038f +
              cos((worldPos.x * 1.9f + worldPos.z * 1.4f) * 1.25f - time * 3.1f) * 0.0022f;

    float2 skip1XZ = ArticleOverlayUv.xy;
    float2 skip2XZ = MaterialFlags.zw;
    float skip1Age = ArticleOverlayUv.z;
    float skip2Age = ArticleOverlayUv.w;

    h += EvalSkipWave(worldPos.xz, skip1XZ, skip1Age, 6.0f, 0.095f);
    h += EvalSkipWave(worldPos.xz, skip2XZ, skip2Age, 5.6f, 0.088f);
    h += EvalKelvinWake(worldPos.xz, skip1XZ, skip2XZ, skip1Age, skip2Age);

    worldPos.y += h;
    output.worldPos = worldPos.xyz;
    output.position = mul(mul(worldPos, View), Projection);
    output.texCoord = input.texCoord;
    output.shadowPosition = mul(worldPos, ShadowViewProjection);
    output.skip2XZ = skip2XZ;
    return output;
}
