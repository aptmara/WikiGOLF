/**
 * @file GrassFieldPS.hlsl
 * @brief 手続き的に生やした芝の葉の照明（両面の拡散光、透過光、弱い光沢、フォグ）
 */

#include "GrassFieldCommon.hlsli"
#include "ShadowSampling.hlsli"
#include "TemporalVelocity.hlsli"

struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;          // a: 根本からの高さの割合
    float3 worldPos : TEXCOORD1;
    float materialClass : TEXCOORD3;
    float4 shadowPosition : TEXCOORD4;
    float4 prevClip : TEXCOORD5;
};

/**
 * @brief 芝の影（比較サンプラーの 2x2 補間を1回だけ読む）
 * @details 葉は細く数が多いので、ShadowSampling.hlsli の 3x3 のぼかしは使わない。
 */
float SampleGrassShadow(float4 shadowPosition, float3 normal) {
    if (GrassShadowParams.x < 0.5f || shadowPosition.w <= 0.0f) {
        return 1.0f;
    }
    float3 projected = shadowPosition.xyz / shadowPosition.w;
    float2 uv = projected.xy * float2(0.5f, -0.5f) + 0.5f;
    if (projected.z <= 0.0f || projected.z >= 1.0f || any(uv < 0.0f) || any(uv > 1.0f)) {
        return 1.0f;
    }
    float normalLight = saturate(dot(normal, normalize(-GrassLight.xyz)));
    float bias = lerp(0.0018f, 0.00045f, normalLight);
    float visibility = g_ShadowMap.SampleCmpLevelZero(g_ShadowSampler, uv, projected.z - bias);
    return lerp(0.38f, 1.0f, visibility);
}

float GrassTitleHash(float2 p) {
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float GrassTitleNoise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float a = GrassTitleHash(i);
    float b = GrassTitleHash(i + float2(1.0f, 0.0f));
    float c = GrassTitleHash(i + float2(0.0f, 1.0f));
    float d = GrassTitleHash(i + float2(1.0f, 1.0f));
    float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

[earlydepthstencil]
SceneOutput main(PS_INPUT input) {
    float tipWeight = saturate(input.color.a);

    float3 N = normalize(input.normal);
    float3 L = normalize(-GrassLight.xyz);
    float3 V = normalize(GrassCamera.xyz - input.worldPos);

    // 葉は薄いので、表裏どちらから光を受けても暗くしない
    float nl = dot(N, L);
    float diffuse = abs(nl);
    float wrap = saturate(abs(nl) * 0.65f + 0.35f);

    // 太陽を透かして葉先が明るくなる
    float backlight = pow(saturate(dot(-L, V)), 3.0f) * tipWeight * 0.38f *
                      lerp(0.45f, 1.0f, input.materialClass);

    // 根本は周りの葉に遮られて暗い
    float rootOcclusion = lerp(0.72f, 0.54f, input.materialClass);
    float ao = lerp(rootOcclusion, 1.0f, tipWeight * tipWeight);
    if (GrassTitleGust.w > 0.001f) {
        ao = lerp(lerp(0.48f, 0.34f, input.materialClass), 1.0f, pow(tipWeight, 1.45f));
    }

    float3 ambient = float3(0.27f, 0.31f, 0.24f) * ao;
    float3 lightColor = float3(1.0f, 0.97f, 0.88f);
    float shadow = SampleGrassShadow(input.shadowPosition, N);
    float cloudShadow = 1.0f;
    float wakeShimmer = 0.0f;
    if (GrassTitleGust.w > 0.001f) {
        ambient = lerp(float3(0.18f, 0.30f, 0.24f), float3(0.32f, 0.45f, 0.50f), tipWeight) * ao;
        lightColor = float3(1.10f, 0.98f, 0.78f);
        shadow = lerp(0.56f, 1.0f, saturate((shadow - 0.38f) / 0.62f));
        float2 cloudUv = input.worldPos.xz * 0.024f + float2(GrassLight.w * 0.014f, GrassLight.w * 0.007f);
        float cloudGobo = GrassTitleNoise(cloudUv) * 0.65f + GrassTitleNoise(cloudUv * 2.1f) * 0.35f;
        cloudShadow = lerp(0.87f, 1.05f, smoothstep(0.30f, 0.74f, cloudGobo));
        if (GrassTitleGust.z > 0.10f) {
            float gustDist = distance(input.worldPos.xz, GrassTitleGust.xy);
            float wakeEnv = exp(-pow((gustDist - 2.6f) / 2.2f, 2.0f));
            wakeShimmer = wakeEnv * saturate(GrassTitleGust.z) * tipWeight;
        }
    }
    float3 lit = ambient + lightColor * lerp(wrap, diffuse, 0.58f) * ao * shadow * cloudShadow;

    float3 baseColor = input.color.rgb;
    float3 finalColor = baseColor * lit + lightColor * backlight * baseColor;
    if (GrassTitleGust.w > 0.001f) {
        finalColor += float3(1.02f, 1.05f, 0.60f) *
                      (backlight * 1.65f + tipWeight * 0.11f + wakeShimmer * 0.28f) * baseColor;
        float2 valleyXZ = input.worldPos.xz;
        float valleyMask = smoothstep(6.0f, 9.5f, valleyXZ.y) *
                           (1.0f - smoothstep(29.0f, 34.0f, valleyXZ.y)) *
                           (1.0f - smoothstep(10.5f, 14.5f, abs(valleyXZ.x)));
        float valleyStripe = (sin(valleyXZ.x * 2.6f) * 0.55f +
                              sin((valleyXZ.x * 0.707f + valleyXZ.y * 0.707f) * 2.6f) * 0.45f) *
                             0.078f;
        finalColor *= (1.0f + valleyStripe * valleyMask);
        float dewDistMask = (1.0f - smoothstep(5.5f, 16.0f, distance(GrassCamera.xyz, input.worldPos)));
        if (dewDistMask > 0.01f && tipWeight > 0.65f) {
            float dewCell = GrassTitleHash(floor(input.worldPos.xz * 18.0f));
            float dewTwinkle = 0.55f + 0.45f * sin(GrassLight.w * 5.2f + dewCell * 37.0f);
            float dewSpec = pow(saturate(dewCell), 22.0f) * smoothstep(0.65f, 0.98f, tipWeight) *
                            dewDistMask * dewTwinkle * (0.55f + wakeShimmer * 1.45f) * shadow * cloudShadow;
            finalColor += float3(1.18f, 1.16f, 0.98f) * dewSpec * 0.85f;
        }
    }

    float3 H = normalize(L + V);
    float leafSheen = pow(saturate(abs(dot(N, H))), 32.0f) *
                      lerp(0.20f, 0.10f, input.materialClass) * (0.72f + tipWeight * 0.28f);
    finalColor += lightColor * leafSheen * baseColor;

    // 地形と同じフォグ（GrassCamera.w はマップビュー中 0）
    float dist = distance(GrassCamera.xyz, input.worldPos);
    if (GrassTitleGust.w > 0.001f) {
        float titleFog = smoothstep(22.0f, 108.0f, dist) * 0.50f * GrassCamera.w;
        float sunScatter = pow(saturate(dot(-V, L)), 5.0f);
        float3 titleFogColor = lerp(float3(0.66f, 0.84f, 0.97f),
                                    float3(0.76f, 0.90f, 0.98f),
                                    smoothstep(42.0f, 95.0f, dist)) +
                               float3(0.46f, 0.31f, 0.12f) * sunScatter;
        finalColor = lerp(finalColor, titleFogColor, titleFog);
    } else {
        float fogFactor = saturate((dist - 60.0f) / (400.0f - 60.0f)) * GrassCamera.w;
        finalColor = lerp(finalColor, float3(0.75f, 0.85f, 0.95f), fogFactor);
    }

    return MakeSceneOutput(float4(finalColor, 1.0f),
                           EncodeVelocity(input.position, input.prevClip));
}
