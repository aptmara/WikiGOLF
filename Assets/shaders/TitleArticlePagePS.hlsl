/**
 * @file TitleArticlePagePS.hlsl
 * @brief タイトル演出の動的3D記事ページ・クリアポータル・パズル紙片用ピクセルシェーダー
 */

Texture2D g_PageTex : register(t0);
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
    float4 ArticleOverlayUv; /**< 本体: (発光, U, V, モーフ), 紙片: (uMin, vMin, uSpan, vSpan) */
};

#include "ShadowSampling.hlsli"
#include "TemporalVelocity.hlsli"

/** @brief ピクセルシェーダー入力 */
struct PS_INPUT {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD1;
    float4 color : COLOR0;
    float4 shadowPosition : TEXCOORD2;
};

float PaperGrain(float2 uv) {
    float2 p = floor(uv * 900.0f);
    return frac(sin(dot(p, float2(12.9898f, 78.233f))) * 43758.5453f);
}

float JigsawHash(float2 p) {
    return frac(sin(dot(p, float2(127.1f, 311.7f))) * 43758.5453f);
}

float JigsawEdgeDir(float2 edgeId) {
    return JigsawHash(edgeId) < 0.5f ? -1.0f : 1.0f;
}

float JigsawKnob(float t) {
    float s = sin(t * 3.14159265f);
    float d = (t - 0.5f) / 0.21f;
    return s * s * exp(-d * d) * 0.23f;
}

void EvalJigsawGrid(float2 uv, out float2 pieceId, out float seamDist) {
    float2 p = uv * float2(6.0f, 8.0f);
    float2 cell0 = floor(p);
    float2 f = frac(p);

    float tabL = (cell0.x > 0.5f) ? JigsawEdgeDir(cell0) * JigsawKnob(f.y) : 0.0f;
    float tabR = (cell0.x < 4.5f)
                     ? JigsawEdgeDir(cell0 + float2(1.0f, 0.0f)) * JigsawKnob(f.y)
                     : 0.0f;
    float tabB = (cell0.y > 0.5f)
                     ? JigsawEdgeDir(cell0 + float2(37.0f, 19.0f)) * JigsawKnob(f.x)
                     : 0.0f;
    float tabT = (cell0.y < 6.5f)
                     ? JigsawEdgeDir(cell0 + float2(37.0f, 20.0f)) * JigsawKnob(f.x)
                     : 0.0f;

    float dxL = f.x - tabL;
    float dxR = (1.0f - f.x) + tabR;
    float dyB = f.y - tabB;
    float dyT = (1.0f - f.y) + tabT;

    pieceId = cell0;
    if (dxL < 0.0f) {
        pieceId.x -= 1.0f;
    } else if (dxR < 0.0f) {
        pieceId.x += 1.0f;
    } else if (dyB < 0.0f) {
        pieceId.y -= 1.0f;
    } else if (dyT < 0.0f) {
        pieceId.y += 1.0f;
    }

    seamDist = min(min(abs(dxL), abs(dxR)), min(abs(dyB), abs(dyT)));
}

/**
 * @brief 3D記事ページ本体およびパズル紙片を描画します。
 * @param input ピクセル入力情報
 * @param isFront 表面フラグ
 * @return シェーディング済みカラーとカメラ速度
 */
SceneOutput main(PS_INPUT input, bool isFront : SV_IsFrontFace) {
    float2 uv = saturate(input.texCoord);
    float3 geomN = normalize(input.normal);
    float3 N = isFront ? geomN : -geomN;
    float3 L = normalize(-LightDir.xyz);
    float3 V = normalize(CameraPos.xyz - input.worldPos);
    float fresnel = pow(1.0f - saturate(dot(N, V)), 3.2f);
    float3 envColor = g_EnvMap.Sample(g_Sampler, reflect(-V, N)).rgb;
    float shadow = SampleShadow(input.shadowPosition, N, LightDir.xyz, ShadowParams.x);

    float hemi = N.y * 0.5f + 0.5f;
    float3 ambient = lerp(float3(0.36f, 0.40f, 0.46f),
                          float3(0.50f, 0.52f, 0.55f), hemi);
    float3 lightColor = float3(1.0f, 0.98f, 0.94f);
    float wrapDiff = saturate((dot(N, L) + 0.22f) / 1.22f);
    float backSSS = saturate((dot(-N, L) + 0.15f) / 1.15f) * 0.16f;
    float3 H = normalize(L + V);
    float paperSpec = pow(saturate(dot(N, H)), 36.0f) * 0.14f * shadow;

    if (MaterialFlags.z > 0.5f) {
        float2 p = uv * 2.0f - 1.0f;
        float tornSdf = max(abs(p.x), abs(p.y)) - 0.88f +
                        0.07f * sin(p.y * 9.0f + ArticleOverlayUv.x * 23.0f) +
                        0.05f * cos(p.x * 11.0f + ArticleOverlayUv.y * 19.0f);
        float box = max(abs(p.x), abs(p.y)) - 0.64f;
        float tabR = length(p - float2(0.70f, 0.0f)) - 0.22f;
        float tabT = length(p - float2(0.0f, 0.70f)) - 0.22f;
        float slotL = -(length(p - float2(-0.64f, 0.0f)) - 0.19f);
        float slotB = -(length(p - float2(0.0f, -0.64f)) - 0.19f);
        float puzzleSdf = max(min(box, min(tabR, tabT)), max(slotL, slotB));
        float puzzleMorph = saturate(MaterialFlags.w);
        float sdf = lerp(tornSdf, puzzleSdf, puzzleMorph);
        clip(-sdf);

        float2 sampleUv = saturate(ArticleOverlayUv.xy + uv * ArticleOverlayUv.zw);
        float3 texFront = g_PageTex.Sample(g_Sampler, sampleUv).rgb;
        float3 texBack = lerp(float3(0.95f, 0.94f, 0.89f), texFront, 0.18f);
        float3 baseTex = isFront ? texFront : texBack;
        float grain = (PaperGrain(sampleUv) - 0.5f) * 0.020f;
        float3 albedo = saturate(baseTex * input.color.rgb + grain);

        float3 lit = albedo * (ambient + lightColor * (wrapDiff * 0.52f * shadow + backSSS)) +
                     float3(1.0f, 0.98f, 0.92f) * paperSpec;
        lit += envColor * fresnel * 0.18f;

        float edgeGlow = 1.0f - smoothstep(0.0f, 0.12f, -sdf);
        float3 edgeTint = lerp(float3(0.32f, 0.78f, 1.32f),
                               float3(1.18f, 0.96f, 0.42f), puzzleMorph);
        lit += edgeTint * edgeGlow * (0.48f + puzzleMorph * 0.35f);

        return MakeSceneOutput(float4(min(lit, 1.45f), input.color.a), kCameraOnlyVelocity);
    }

    float3 texFront = g_PageTex.Sample(g_Sampler, uv).rgb;
    float3 texBack = lerp(float3(0.95f, 0.94f, 0.89f), texFront, 0.18f);
    float3 baseTex = isFront ? texFront : texBack;

    float grain = (PaperGrain(uv) - 0.5f) * 0.022f;
    float3 albedo = saturate(baseTex * input.color.rgb + grain);

    float borderX = min(uv.x, 1.0f - uv.x);
    float borderY = min(uv.y, 1.0f - uv.y);
    float border = 1.0f - smoothstep(0.012f, 0.018f, min(borderX, borderY));
    albedo = lerp(albedo, float3(0.88f, 0.74f, 0.32f), border * 0.88f);

    float faceWeight = isFront ? 1.0f : 0.42f;
    float3 lit = albedo * (ambient + lightColor * (wrapDiff * 0.54f * shadow + backSSS)) +
                 float3(1.0f, 0.98f, 0.92f) * (paperSpec * faceWeight);
    lit += envColor * (fresnel * 0.14f * faceWeight + border * 0.36f);

    float linkGlow = max(ArticleOverlayUv.x, 0.0f);
    if (linkGlow > 0.001f) {
        float2 delta = (uv - ArticleOverlayUv.yz) * float2(1.0f, 1.25f);
        float d = length(delta);
        float ring1 = exp(-pow((d - (0.085f + linkGlow * 0.14f)) / 0.022f, 2.0f));
        float ring2 = exp(-pow((d - (0.042f + linkGlow * 0.065f)) / 0.015f, 2.0f)) * 0.65f;
        float softAura = exp(-d * d * 20.0f) * 0.14f;
        float3 portalColor = lerp(float3(0.22f, 0.74f, 1.35f),
                                  float3(1.24f, 0.96f, 0.38f),
                                  saturate(ring2 + linkGlow * 0.45f));
        lit += portalColor * (softAura + ring1 * 0.95f + ring2 * 0.85f) * min(linkGlow, 1.5f);
    }

    float emergeGlow = saturate(MaterialFlags.w);
    if (emergeGlow > 0.001f) {
        float edgeBand = 1.0f - smoothstep(0.0f, 0.14f, min(uv.y, 1.0f - uv.y));
        float scanBand = exp(-pow((uv.y - (1.0f - emergeGlow)) / 0.12f, 2.0f));
        float3 summonCol = lerp(float3(0.28f, 0.78f, 1.32f),
                                float3(1.22f, 0.98f, 0.42f), edgeBand);
        lit += summonCol * (edgeBand * 0.78f + scanBand * 0.62f) * emergeGlow;
    }

    float morph = saturate(ArticleOverlayUv.w);
    float reveal = saturate(input.color.a);
    float2 jigsawId = 0.0f;
    float jigsawSeamDist = 1.0f;
    if (morph > 0.001f || reveal < 0.999f) {
        EvalJigsawGrid(uv, jigsawId, jigsawSeamDist);
    }

    if (morph > 0.001f) {
        float grid = 1.0f - smoothstep(0.012f, 0.034f, jigsawSeamDist);
        float3 morphGlow = lerp(float3(0.32f, 0.78f, 1.32f),
                                float3(1.22f, 0.96f, 0.38f), 0.62f);
        lit = lerp(lit, albedo * 0.90f + float3(0.92f, 0.96f, 1.0f) * 0.10f, morph * 0.24f);
        lit += morphGlow * (grid * 0.62f + fresnel * 0.34f * faceWeight) * morph;
    }
    lit += float3(1.18f, 0.96f, 0.42f) * border *
           (0.12f + morph * 0.28f + min(linkGlow, 1.2f) * 0.22f) * faceWeight;

    if (reveal < 0.999f) {
        float pieceRand = JigsawHash(jigsawId);
        float tileOrder = lerp(pieceRand, 1.0f - uv.y * 0.45f - abs(uv.x - 0.5f) * 0.45f, 0.52f);
        float cutoff = 1.0f - reveal;
        float delta = tileOrder - cutoff;
        clip(delta);
        float dissolveNear =
            (1.0f - smoothstep(0.0f, 0.085f, delta)) * smoothstep(0.0f, 0.06f, 1.0f - reveal);
        float edgeMask = 1.0f - smoothstep(0.0f, 0.14f, jigsawSeamDist);
        float edgeBurn = dissolveNear * edgeMask;
        float bodyShimmer = dissolveNear * 0.18f;
        float3 edgeTint = lerp(float3(1.22f, 0.90f, 0.30f), float3(0.28f, 0.82f, 1.24f),
                               step(0.72f, frac(pieceRand * 7.3f)));
        lit = lerp(lit, edgeTint, saturate(edgeBurn * 0.88f + bodyShimmer)) +
              edgeTint * (edgeBurn * 0.28f);
    }

    return MakeSceneOutput(float4(min(lit, 1.42f), 1.0f), kCameraOnlyVelocity);
}
