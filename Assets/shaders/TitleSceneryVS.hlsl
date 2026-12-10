/**
 * @file TitleSceneryVS.hlsl
 * @brief タイトル演出の樹木・草花向け風揺れ対応頂点シェーダー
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
    float3 worldNormal = mul(input.normal, world3x3);

    float4 vcolor = (input.color.a <= 0.0001f && all(input.color.rgb == 0))
                        ? float4(1.0f, 1.0f, 1.0f, 1.0f)
                        : input.color;

    if (MaterialFlags.z > 0.5f && MaterialFlags.w < 0.5f) {
        float time = LightDir.w;
        float3 rootWorld = mul(float4(0.0f, 0.0f, 0.0f, 1.0f), World).xyz;
        float rootPhase = dot(rootWorld.xz, float2(0.47f, 0.73f));
        float2 windDir = normalize(float2(0.93f, 0.37f));
        float2 crossDir = float2(-windDir.y, windDir.x);
        float macroGust = 0.45f +
                          0.55f * sin(dot(rootWorld.xz, windDir) * 0.085f - time * 1.65f) +
                          0.25f * sin(dot(rootWorld.xz, float2(-0.5f, 0.86f)) * 0.14f - time * 2.45f);
        float shockBend = 0.0f;

        if (MaterialFlags.z < 1.5f) {
            float hNorm = saturate(max(input.position.y, 0.0f) / 5.5f);
            float bend = pow(hNorm, 1.45f);
            shockBend = pow(hNorm, 1.35f) * 1.25f;
            float primaryWave = sin(time * 1.55f + rootPhase) * 0.65f +
                                0.35f * sin(time * 2.45f + rootPhase * 1.7f);
            float tierWave = sin(time * 3.1f + rootPhase + input.position.y * 1.1f);
            float radialReach = length(input.position.xz);
            float2 swayXZ =
                windDir * ((0.42f * macroGust + 0.14f * primaryWave) * bend +
                           0.11f * tierWave * saturate(radialReach * 0.6f) * hNorm) +
                crossDir * (0.15f * sin(time * 1.85f + rootPhase * 2.1f) * bend);

            float leafMask = smoothstep(0.02f, 0.08f, vcolor.g - max(vcolor.r, vcolor.b));
            float flutter =
                sin(time * 6.2f + dot(worldPos.xyz, float3(2.9f, 3.7f, 3.3f)) + rootPhase) * 0.6f +
                cos(time * 7.4f - worldPos.x * 4.1f + worldPos.z * 3.5f) * 0.4f;
            float nLen = max(length(worldNormal), 1.0e-4f);
            float3 safeN = worldNormal / nLen;
            float3 leafDelta = safeN * (0.042f * flutter * leafMask) +
                               float3(windDir.x, 0.28f, windDir.y) *
                                   (0.055f * flutter * leafMask * macroGust);
            worldPos.xz += swayXZ + leafDelta.xz;
            worldPos.y += leafDelta.y - dot(swayXZ, swayXZ) * 0.04f;
            worldNormal = safeN + float3(swayXZ.x * 0.55f, 0.14f * flutter * leafMask,
                                         swayXZ.y * 0.55f);
        } else {
            float bend = pow(saturate(max(input.position.y, 0.0f) * 1.25f), 1.65f);
            shockBend = bend * 0.65f;
            float quickWave =
                sin(time * 3.20f + rootPhase + input.position.y * 2.2f) * 0.65f +
                sin(time * 5.20f + dot(worldPos.xz, float2(3.1f, 2.7f))) * 0.35f;
            float2 swayXZ =
                windDir * (0.20f * macroGust * (0.55f + 0.45f * quickWave) * bend) +
                crossDir * (0.075f * sin(time * 3.6f + rootPhase * 1.9f) * bend);
            worldPos.xz += swayXZ;
            worldPos.y -= dot(swayXZ, swayXZ) * 0.15f;
            worldNormal = worldNormal + float3(swayXZ.x * 0.6f, 0.0f, swayXZ.y * 0.6f);
        }

        if (ArticleOverlayUv.w > 1.0e-4f) {
            float2 rel = rootWorld.xz - ArticleOverlayUv.xy;
            float dist = length(rel);
            float2 radialDir = (dist > 1.0e-3f) ? (rel / dist) : float2(0.0f, 1.0f);
            float ringR = ArticleOverlayUv.z;
            float dRing = dist - ringR;
            float ringPush = exp(-(dRing * dRing) / (2.0f * 4.5f * 4.5f));
            float behind = max(ringR - dist, 0.0f);
            float rebound = -sin(behind * 0.42f) * exp(-behind * 0.14f) * 0.40f *
                            smoothstep(0.0f, 1.8f, behind);
            float waveForce = (ringPush + rebound) * ArticleOverlayUv.w;
            float2 shockSway = radialDir * (waveForce * shockBend);
            worldPos.xz += shockSway;
            worldPos.y -= dot(shockSway, shockSway) * 0.08f;
            float wnLen = max(length(worldNormal), 1.0e-4f);
            worldNormal = (worldNormal / wnLen) +
                          float3(shockSway.x * 0.65f, 0.0f, shockSway.y * 0.65f);
        }
    }

    output.worldPos = worldPos.xyz;
    output.position = mul(mul(worldPos, View), Projection);
    output.normal = worldNormal;
    output.tangent = mul(input.tangent, world3x3);
    output.bitangent = mul(input.bitangent, world3x3);
    output.texCoord = input.texCoord;
    output.color = vcolor * MaterialColor;
    output.shadowPosition = mul(worldPos, ShadowViewProjection);
    return output;
}
