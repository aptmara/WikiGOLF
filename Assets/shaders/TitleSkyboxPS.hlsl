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
    float sunDisc = smoothstep(0.9990f, 0.99985f, dotSun);
    float sunMieTight = pow(dotSun, 72.0f) * 0.36f;
    float sunMieBroad = pow(dotSun, 14.0f) * 0.24f;
    float cloudness = saturate((color.r + color.g + color.b - 1.75f) * 1.4f);

    color.rgb += float3(1.04f, 0.92f, 0.72f) * (sunMieBroad + sunMieTight);
    color.rgb += float3(1.00f, 0.98f, 0.90f) * cloudness * (sunMieBroad * 0.9f + sunMieTight * 0.6f);
    color.rgb += float3(1.12f, 1.06f, 0.92f) * sunDisc * 0.95f;

    float gray = dot(color.rgb, float3(0.299f, 0.587f, 0.114f));
    color.rgb = lerp(float3(gray, gray, gray), color.rgb, Saturation);
    color.rgb *= Brightness;
    color.rgb *= TintColor.rgb;

    return float4(saturate(color.rgb), color.a);
}
