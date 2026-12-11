/**
 * @file TitleSkyboxPS.hlsl
 * @brief タイトル演出専用の大気散乱・太陽グロー付きスカイボックスシェーダー
 */

TextureCube skyboxTexture : register(t0);
SamplerState skyboxSampler : register(s0);

cbuffer SkyboxConstants : register(b0) {
    matrix View;
    matrix Projection;
    float4 TintColor;
    float Brightness;
    float Saturation;
    float Time;
    float Padding;
    float3 SunDirection;
    float Padding2;
};

/** @brief ピクセルシェーダー入力 */
struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 texCoord : TEXCOORD;
};

float SkyHash(float2 p) {
    p = frac(p * float2(127.1f, 311.7f));
    p += dot(p, p + 34.17f);
    return frac(p.x * p.y);
}

float SkyNoise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float a = SkyHash(i);
    float b = SkyHash(i + float2(1.0f, 0.0f));
    float c = SkyHash(i + float2(0.0f, 1.0f));
    float d = SkyHash(i + float2(1.0f, 1.0f));
    float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float SkyFbm3(float2 p) {
    float v = SkyNoise(p) * 0.54f;
    v += SkyNoise(p * 2.07f + float2(3.7f, 1.9f)) * 0.30f;
    v += SkyNoise(p * 4.21f - float2(2.3f, 5.1f)) * 0.16f;
    return v;
}

/**
 * @brief タイトル用スカイボックスピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 大気散乱と自然な太陽円盤を適用した空色
 */
float4 main(PS_INPUT input) : SV_TARGET {
    float angle = Time * 0.008f;
    float s, c;
    sincos(angle, s, c);

    float3 rotatedTexCoord = input.texCoord;
    rotatedTexCoord.x = input.texCoord.x * c - input.texCoord.z * s;
    rotatedTexCoord.z = input.texCoord.x * s + input.texCoord.z * c;

    float4 color = skyboxTexture.Sample(skyboxSampler, rotatedTexCoord);

    float3 viewDir = normalize(input.texCoord);
    float upness = saturate(viewDir.y);
    color.rgb = lerp(color.rgb,
                     color.rgb * float3(0.88f, 0.96f, 1.08f),
                     pow(upness, 1.6f) * 0.35f);

    float horizonBand = pow(1.0f - abs(viewDir.y), 4.5f);
    color.rgb = lerp(color.rgb, float3(0.82f, 0.93f, 1.00f), horizonBand * 0.42f);

    float3 sunDir = normalize(SunDirection);
    float dotSun = saturate(dot(viewDir, sunDir));
    float sunCore = smoothstep(0.99968f, 0.99996f, dotSun);
    float sunCorona = pow(dotSun, 520.0f) * 0.32f;
    float sunMieTight = pow(dotSun, 42.0f) * 0.20f;
    float sunMieBroad = pow(dotSun, 7.0f) * 0.14f;
    float cloudness = saturate((color.r + color.g + color.b - 1.75f) * 1.4f);

    float3 sunRight = normalize(cross(float3(0.0f, 1.0f, 0.0f), sunDir));
    float3 sunUp = cross(sunDir, sunRight);
    float rayAng = atan2(dot(viewDir, sunUp), dot(viewDir, sunRight));
    float rayNoise = sin(rayAng * 7.0f + Time * 0.09f) * 0.42f +
                     sin(rayAng * 13.0f - Time * 0.13f + 1.4f) * 0.34f +
                     cos(rayAng * 23.0f + Time * 0.07f - 0.8f) * 0.24f;
    float rayMask = smoothstep(0.10f, 0.88f, rayNoise * 0.5f + 0.5f) *
                    pow(dotSun, 12.0f) * (1.0f - sunCore * 0.85f);
    float3 haloRgb = float3(
        exp(-pow((dotSun - 0.9292f) / 0.0055f, 2.0f)),
        exp(-pow((dotSun - 0.9272f) / 0.0058f, 2.0f)),
        exp(-pow((dotSun - 0.9250f) / 0.0062f, 2.0f))) *
        0.036f * smoothstep(-0.02f, 0.16f, viewDir.y);

    if (viewDir.y > 0.04f) {
        float2 skyUV = viewDir.xz / (viewDir.y + 0.24f);
        float2 drift = float2(Time * 0.012f, Time * 0.005f);
        float c0 = SkyNoise(skyUV * 1.35f + drift);
        float c1 = SkyNoise(skyUV * 2.95f - drift * 1.4f + float2(4.2f, 1.7f));
        float cirrus = c0 * 0.65f + c1 * 0.35f;
        float cirrusMask = smoothstep(0.56f, 0.86f, cirrus) *
                           smoothstep(0.04f, 0.28f, viewDir.y) *
                           (1.0f - smoothstep(0.58f, 0.92f, viewDir.y));
        float3 cirrusCol = lerp(float3(0.95f, 0.98f, 1.02f),
                                float3(1.06f, 0.98f, 0.84f), pow(dotSun, 4.0f));
        color.rgb = lerp(color.rgb, cirrusCol, cirrusMask * 0.22f);
    }

    if (viewDir.y > 0.010f && viewDir.y < 0.34f) {
        float2 dirXZ = normalize(viewDir.xz + float2(1.0e-5f, 1.0e-5f));
        float2 cumUv = float2(dirXZ.x * 3.1f + Time * 0.008f,
                              dirXZ.y * 3.1f - Time * 0.004f) +
                       float2(viewDir.y * 3.2f, -viewDir.y * 2.8f);
        float cBase = SkyFbm3(cumUv * 1.15f);
        float cDetail = SkyFbm3(cumUv * 2.55f + float2(7.1f, 3.4f));
        float shape = cBase * 0.68f + cDetail * 0.32f;
        float vertBand = smoothstep(0.015f, 0.075f, viewDir.y) *
                         (1.0f - smoothstep(0.12f, 0.32f, viewDir.y));
        float cumAlpha = smoothstep(0.46f, 0.72f, shape * (0.62f + 0.52f * vertBand)) *
                         vertBand * 0.56f;

        float2 sunOffsetUV = float2(sunDir.x * 0.09f, 0.14f);
        float cLit = SkyFbm3((cumUv + sunOffsetUV) * 1.15f) * 0.68f +
                     SkyFbm3((cumUv + sunOffsetUV) * 2.55f + float2(7.1f, 3.4f)) * 0.32f;
        float shade = saturate(0.52f + (shape - cLit) * 2.6f + (viewDir.y - 0.04f) * 2.2f);

        float3 cumBottomCol = float3(0.74f, 0.84f, 0.95f);
        float3 cumTopCol = float3(1.02f, 1.00f, 0.96f);
        float3 cumCol = lerp(cumBottomCol, cumTopCol, shade);
        float silverLining = pow(dotSun, 8.0f) * (1.0f - cumAlpha * 0.55f) * 0.38f;
        cumCol += float3(1.10f, 1.02f, 0.88f) * silverLining;
        color.rgb = lerp(color.rgb, cumCol, cumAlpha);
    }

    float horizonWarm = pow(1.0f - abs(viewDir.y), 6.0f) * pow(dotSun, 2.5f) * 0.22f;
    color.rgb += float3(1.08f, 0.90f, 0.66f) * horizonWarm;
    color.rgb += float3(1.05f, 0.93f, 0.72f) * (sunMieBroad + sunMieTight);
    color.rgb += float3(1.08f, 0.94f, 0.70f) * (rayMask * 0.055f + sunCorona);
    color.rgb += haloRgb;
    color.rgb += float3(1.00f, 0.98f, 0.90f) * cloudness * (sunMieBroad * 0.9f + sunMieTight * 0.6f);
    color.rgb += float3(1.16f, 1.10f, 0.96f) * sunCore;

    float gray = dot(color.rgb, float3(0.299f, 0.587f, 0.114f));
    color.rgb = lerp(float3(gray, gray, gray), color.rgb, Saturation);
    color.rgb *= Brightness;
    color.rgb *= TintColor.rgb;

    return float4(saturate(color.rgb), color.a);
}
