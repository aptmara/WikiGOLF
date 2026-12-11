/**
 * @file TitleWaterPS.hlsl
 * @brief タイトル演出の2点波紋干渉・コースティクス・太陽スパークル付き水面ピクセルシェーダー
 */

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
#include "TitleAtmosphere.hlsli"

/** @brief ピクセルシェーダー入力 */
struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
    float4 shadowPosition : TEXCOORD2;
    float2 skip2XZ : TEXCOORD3;
};

void AccumulateSkipGradient(float2 wp, float2 center, float age, float speed,
                            float strength, inout float2 grad, inout float foam) {
    if (age < 0.0f || age >= 6.5f) {
        return;
    }
    float2 delta = wp - center;
    float r = max(length(delta), 0.001f);
    float2 dir = delta / r;

    float d1 = r - age * speed;
    float env1 = exp(-d1 * d1 * 1.35f) * exp(-age * 0.40f);
    float slope1 = (-2.0f * d1 * 1.35f * cos(d1 * 5.2f) - 5.2f * sin(d1 * 5.2f)) * env1;

    float age2 = max(age - 0.22f, 0.0f);
    float d2 = r - age2 * (speed * 0.88f);
    float env2 = (age > 0.22f) ? exp(-d2 * d2 * 1.55f) * exp(-age2 * 0.46f) * 0.65f : 0.0f;
    float slope2 = (-2.0f * d2 * 1.55f * cos(d2 * 4.8f) - 4.8f * sin(d2 * 4.8f)) * env2;

    grad += dir * ((slope1 + slope2) * 0.062f * strength);
    float crest = max(0.0f, cos(d1 * 5.2f)) * env1 + max(0.0f, cos(d2 * 4.8f)) * env2;
    float splashCore = exp(-r * r * 2.2f) * exp(-age * 2.6f);
    foam += saturate(pow(saturate(crest), 2.8f) * 0.42f + splashCore * 0.32f);
}

float2 WaterHash2(float2 p) {
    float3 p3 = frac(float3(p.x, p.y, p.x) * float3(0.1031f, 0.1030f, 0.0973f));
    p3 += dot(p3, p3.yzx + 33.33f);
    return frac((p3.xx + p3.yz) * p3.zy);
}

float WaterNoise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0f - 2.0f * f);
    float a = frac(sin(dot(i, float2(127.1f, 311.7f))) * 43758.5453f);
    float b = frac(sin(dot(i + float2(1.0f, 0.0f), float2(127.1f, 311.7f))) * 43758.5453f);
    float c = frac(sin(dot(i + float2(0.0f, 1.0f), float2(127.1f, 311.7f))) * 43758.5453f);
    float d = frac(sin(dot(i + float2(1.0f, 1.0f), float2(127.1f, 311.7f))) * 43758.5453f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float2 VoronoiMetrics(float2 p) {
    float2 n = floor(p);
    float2 f = frac(p);
    float d1 = 8.0f;
    float d2 = 8.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y) {
        [unroll]
        for (int x = -1; x <= 1; ++x) {
            float2 g = float2(float(x), float(y));
            float2 o = WaterHash2(n + g);
            float2 r = g + o - f;
            float d = dot(r, r);
            if (d < d1) {
                d2 = d1;
                d1 = d;
            } else if (d < d2) {
                d2 = d;
            }
        }
    }
    return float2(sqrt(d1), sqrt(d2));
}

/**
 * @brief タイトル水面ピクセルシェーダーメインエントリ
 * @param input ピクセル入力情報
 * @return 干渉波紋・コースティクス・反射適用済みカラー
 */
SceneOutput main(PS_INPUT input) {
    float2 centered = (input.texCoord - 0.5f) * 2.0f;
    float edgeR = length(centered);
    float ang = atan2(centered.y, centered.x);
    float organicR = edgeR / (1.0f + 0.08f * sin(ang * 3.0f + 0.6f) +
                              0.05f * cos(ang * 5.0f - 1.1f));
    clip(0.99f - organicR);

    float time = LightDir.w;
    float2 wp = input.worldPos.xz;

    float capWaveX = cos(wp.x * 16.5f - wp.y * 12.2f + time * 5.1f) * 0.0055f +
                     cos(wp.x * 23.0f + wp.y * 19.4f - time * 6.3f) * 0.0038f;
    float capWaveZ = sin(wp.y * 17.8f + wp.x * 11.4f - time * 4.8f) * 0.0052f +
                     sin(wp.y * 24.5f - wp.x * 18.2f + time * 5.9f) * 0.0036f;
    float nX0 = WaterNoise(wp * 3.8f + float2(time * 0.45f, -time * 0.32f));
    float nX1 = WaterNoise((wp + float2(0.08f, 0.0f)) * 3.8f + float2(time * 0.45f, -time * 0.32f));
    float nZ1 = WaterNoise((wp + float2(0.0f, 0.08f)) * 3.8f + float2(time * 0.45f, -time * 0.32f));
    float2 noiseGrad = float2(nX1 - nX0, nZ1 - nX0) * 0.095f;

    float2 grad = float2(
        cos(wp.x * 2.3f + wp.y * 0.9f + time * 1.9f) * 0.022f +
            cos(wp.x * 4.8f - wp.y * 3.1f - time * 2.7f) * 0.015f +
            cos(wp.x * 9.5f + wp.y * 6.4f + time * 3.8f) * 0.009f + capWaveX,
        sin(wp.y * 2.6f - wp.x * 1.1f - time * 1.6f) * 0.020f +
            sin(wp.y * 5.2f + wp.x * 2.7f + time * 2.4f) * 0.013f +
            sin(wp.y * 10.2f - wp.x * 5.8f - time * 3.4f) * 0.008f + capWaveZ) + noiseGrad;

    float foam = 0.0f;
    float2 skip1XZ = ArticleOverlayUv.xy;
    float2 skip2XZ = input.skip2XZ;
    float skip1Age = ArticleOverlayUv.z;
    float skip2Age = ArticleOverlayUv.w;

    AccumulateSkipGradient(wp, skip1XZ, skip1Age, 6.0f, 1.0f, grad, foam);
    AccumulateSkipGradient(wp, skip2XZ, skip2Age, 5.6f, 0.92f, grad, foam);

    float rain = saturate(MaterialColor.r);
    if (rain > 0.001f) {
        float2 grid = wp * 1.8f;
        float2 cell = floor(grid);
        [unroll]
        for (int ry = -1; ry <= 1; ++ry) {
            [unroll]
            for (int rx = -1; rx <= 1; ++rx) {
                float2 id = cell + float2(float(rx), float(ry));
                float2 hash = WaterHash2(id);
                float age = frac(time * 0.85f + hash.x);
                float2 delta = grid - (id + hash);
                float radius = length(delta);
                float wave = radius - age * 0.80f;
                float band = exp(-wave * wave * 85.0f) * (1.0f - age);
                grad += normalize(delta + 0.0001f) * sin(wave * 26.0f) * band * rain * 0.055f;
                foam += band * rain * 0.035f;
            }
        }
    }

    if (skip1Age >= 0.0f && skip1Age < 5.5f) {
        float2 seg = skip2XZ - skip1XZ;
        float segLen = max(length(seg), 0.001f);
        float2 dir = seg / segLen;
        float2 rel = wp - skip1XZ;
        float along = dot(rel, dir);
        float u = saturate(along / segLen);
        float travel = (skip2Age >= 0.0f) ? 1.0f : saturate(skip1Age / 0.64f);
        if (u <= travel + 0.02f) {
            float perp = length(rel - dir * clamp(along, 0.0f, segLen));
            float wakeBubble = 0.45f + 0.95f * WaterNoise(wp * 4.5f - float2(time * 1.8f, time * 1.8f));
            float wakeMask = exp(-perp * perp * 6.5f) *
                             (1.0f - smoothstep(0.6f, 4.5f, skip1Age)) * wakeBubble;
            foam += wakeMask * 0.24f;
        }
    }

    float3 N = normalize(float3(-grad.x, 1.0f, -grad.y));
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float3 L = normalize(-LightDir.xyz);

    float ndv = saturate(dot(N, V));
    float fresnel = 0.04f + 0.94f * pow(1.0f - ndv, 3.6f);
    float3 R = reflect(-V, N);
    float3 rDir = normalize(R);
    float3 envRefl = g_EnvMap.Sample(g_Sampler, R).rgb;

    float2 cloudUv = rDir.xz / max(rDir.y + 0.25f, 0.25f) * 1.4f + time * 0.02f;
    float cloudMask = smoothstep(0.48f, 0.80f, WaterNoise(cloudUv) * 0.65f + WaterNoise(cloudUv * 2.3f) * 0.35f);
    envRefl = lerp(envRefl, float3(0.92f, 0.95f, 1.00f), cloudMask * smoothstep(0.08f, 0.45f, rDir.y) * 0.42f);

    float rSun = saturate(dot(rDir, L));
    envRefl += float3(1.08f, 0.96f, 0.78f) * (pow(rSun, 24.0f) * 0.22f + pow(rSun, 180.0f) * 0.65f);

    float az = atan2(R.z, R.x);
    float pineSpire = pow(saturate(sin(az * 21.0f + 0.4f) * 0.5f + 0.5f), 2.4f) * 0.085f +
                      pow(saturate(cos(az * 37.0f - 0.9f) * 0.5f + 0.5f), 3.0f) * 0.055f;
    float ridgeH = 0.14f + 0.05f * sin(az * 3.0f + 0.7f) + 0.03f * sin(az * 9.0f - 1.2f) + pineSpire;
    float hillMask = 1.0f - smoothstep(ridgeH - 0.03f, ridgeH + 0.03f, R.y);
    float3 hillRefl = lerp(float3(0.05f, 0.14f, 0.07f),
                           float3(0.11f, 0.26f, 0.11f), saturate(R.y * 4.5f + 0.15f));
    envRefl = lerp(envRefl, hillRefl, hillMask * 0.78f);

    float pDot0 = saturate(dot(rDir, normalize(float3(-0.4f, 2.95f, -30.6f) - input.worldPos)));
    float pDot1 = saturate(dot(rDir, normalize(float3(2.6f, 3.45f, -19.8f) - input.worldPos)));
    float pageRefl = pow(pDot0, 22.0f) + pow(pDot1, 22.0f);
    envRefl += float3(0.95f, 0.97f, 1.02f) * pageRefl * 0.28f;

    float depth = pow(saturate(1.0f - organicR), 1.30f) * 1.65f;
    float2 bedXZ = wp + N.xz * (depth * 0.42f);
    float2 pebbleM = VoronoiMetrics(bedXZ * 6.5f);
    float pebbleShape = smoothstep(0.02f, 0.16f, pebbleM.y - pebbleM.x);
    float bedVar = WaterNoise(bedXZ * 1.8f);
    float pebbleVar = WaterNoise(floor(bedXZ * 6.5f) * 1.37f);
    float3 sandCol = lerp(float3(0.56f, 0.48f, 0.36f), float3(0.40f, 0.35f, 0.27f), bedVar);
    float3 pebbleCol = lerp(float3(0.32f, 0.30f, 0.26f), float3(0.52f, 0.49f, 0.44f), pebbleVar);
    float3 shallowBed = lerp(sandCol, pebbleCol, pebbleShape * 0.62f);
    float3 deepBed = float3(0.07f, 0.14f, 0.11f);
    float3 bedAlbedo = lerp(shallowBed, deepBed, smoothstep(0.15f, 1.20f, depth));

    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);
    float2 warp = float2(
        WaterNoise(bedXZ * 1.15f + float2(time * 0.22f, -time * 0.19f)),
        WaterNoise(bedXZ * 1.35f + float2(-time * 0.24f, time * 0.21f))) * 0.24f;
    float2 cP1 = bedXZ * 1.75f + warp + float2(time * 0.36f, -time * 0.28f);
    float2 cP2 = bedXZ * 2.55f - warp * 0.85f + float2(-time * 0.31f, time * 0.42f);
    float2 shift = float2(0.018f, -0.018f);

    float2 m1R = VoronoiMetrics(cP1 + shift);
    float2 m2R = VoronoiMetrics(cP2 - shift);
    float2 m1G = VoronoiMetrics(cP1);
    float2 m2G = VoronoiMetrics(cP2);
    float2 m1B = VoronoiMetrics(cP1 - shift);
    float2 m2B = VoronoiMetrics(cP2 + shift);

    float3 causRaw = float3(
        exp(-(m1R.y - m1R.x) * 9.5f) * 0.65f + exp(-(m2R.y - m2R.x) * 9.5f) * 0.50f,
        exp(-(m1G.y - m1G.x) * 9.5f) * 0.65f + exp(-(m2G.y - m2G.x) * 9.5f) * 0.50f,
        exp(-(m1B.y - m1B.x) * 9.5f) * 0.65f + exp(-(m2B.y - m2B.x) * 9.5f) * 0.50f);
    float causMask = exp(-depth * 2.10f) * smoothstep(0.02f, 0.14f, depth) * shadow * 0.48f;
    float3 bedColor = bedAlbedo * (0.64f + 0.42f * shadow) +
                      causRaw * float3(0.42f, 0.68f, 0.72f) * causMask;

    float3 transmittance = exp(-depth * float3(2.40f, 1.35f, 1.10f));
    float3 deepScatter = float3(0.015f, 0.068f, 0.095f) * (0.76f + 0.34f * shadow);
    float3 waterBase = lerp(deepScatter, bedColor, transmittance);

    float waveCrest = saturate(length(grad) * 3.8f);
    waterBase += float3(0.06f, 0.26f, 0.22f) * pow(saturate(dot(V, -L)), 3.0f) * waveCrest * shadow;

    float3 H = normalize(L + V);
    float specSharp = pow(saturate(dot(N, H)), 420.0f) * 2.40f * shadow;
    float specBroad = pow(saturate(dot(N, H)), 56.0f) * 0.18f * shadow;
    float sparkleA = sin(wp.x * 13.5f + wp.y * 8.2f + time * 4.4f);
    float sparkleB = sin(wp.x * 9.8f - wp.y * 14.3f - time * 3.7f);
    float sparklePattern = pow(saturate(sparkleA * sparkleB * 0.5f + 0.5f), 14.0f);
    float diamondSparkle = sparklePattern * pow(saturate(dot(N, H)), 90.0f) * shadow * 2.2f;

    float shoreNoise = WaterNoise(wp * 5.2f + float2(time * 0.35f, -time * 0.25f));
    float shoreBand = smoothstep(0.82f, 0.94f, organicR) * (1.0f - smoothstep(0.95f, 1.0f, organicR));
    float shoreFoam = shoreBand * smoothstep(0.46f, 0.82f, shoreNoise) * 0.42f;
    float3 foamCol = float3(0.90f, 0.96f, 0.99f) * saturate(foam + shoreFoam);

    float grazing = pow(1.0f - ndv, 5.0f);
    float3 color = lerp(waterBase, envRefl * 1.04f, fresnel) +
                   float3(1.0f, 0.98f, 0.90f) * (specSharp + specBroad + diamondSparkle) +
                   foamCol + float3(0.08f, 0.14f, 0.14f) * grazing * shadow;
    color = ApplyTitleAtmosphere(color, input.worldPos, CameraPos, LightDir.xyz);
    float edgeAlpha = 1.0f - smoothstep(0.84f, 0.99f, organicR);
    float alpha = saturate(lerp(0.86f, 0.97f, fresnel) * edgeAlpha * MaterialColor.a);

    return MakeSceneOutput(float4(min(color, 1.8f), alpha), kCameraOnlyVelocity);
}
