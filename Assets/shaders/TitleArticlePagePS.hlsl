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

    if (MaterialFlags.z > 3.5f) {
        float radius = length((uv - 0.5f) * 2.0f);
        clip(1.0f - radius);
        float edge = 1.0f - smoothstep(0.82f, 1.0f, radius);
        float2 sampleUv = MaterialFlags.z > 4.5f
                            ? input.position.xy * ArticleOverlayUv.xy : uv;
        float3 preview = g_PageTex.Sample(g_Sampler, sampleUv).rgb;
        return MakeSceneOutput(float4(preview, input.color.a * edge), kCameraOnlyVelocity);
    }

    if (MaterialFlags.z > 2.5f) {
        float2 p = float2((uv.x - 0.5f) * 4.0f, uv.y - 0.5f);
        float2 halfBox = float2(1.94f, 0.44f);
        float r = 0.22f;
        float2 q = abs(p) - (halfBox - r);
        float pillSdf = length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - r;
        clip(-pillSdf);

        float edgeAlpha = smoothstep(0.0f, 0.015f, -pillSdf);
        float typingProgress = saturate(ArticleOverlayUv.x);
        float queryStartU = ArticleOverlayUv.y;
        float queryEndU = ArticleOverlayUv.z;
        float hitFlash = saturate(ArticleOverlayUv.w);
        float charCount = max(MaterialFlags.w, 1.0f);
        float charsShown = (typingProgress >= 0.999f)
                               ? charCount
                               : floor(typingProgress * charCount + 0.0001f);
        float revealedU = lerp(queryStartU, queryEndU, saturate(charsShown / charCount));

        float3 baseTex = g_PageTex.Sample(g_Sampler, uv).rgb;
        float maskActive = step(typingProgress, 0.998f);
        float maskZone = maskActive *
                         smoothstep(revealedU, revealedU + 0.004f, uv.x) *
                         (1.0f - smoothstep(queryEndU + 0.018f, queryEndU + 0.032f, uv.x)) *
                         smoothstep(0.14f, 0.19f, uv.y) *
                         (1.0f - smoothstep(0.81f, 0.86f, uv.y));
        baseTex = lerp(baseTex, float3(0.992f, 0.995f, 1.0f), maskZone);

        float caret = maskActive *
                      exp(-pow((uv.x - (revealedU + 0.007f)) / 0.0038f, 2.0f)) *
                      smoothstep(0.22f, 0.28f, uv.y) *
                      (1.0f - smoothstep(0.72f, 0.78f, uv.y)) *
                      (1.0f - saturate(hitFlash * 2.5f));
        baseTex = lerp(baseTex, float3(0.14f, 0.38f, 0.80f), caret * 0.95f);

        float3 lit = baseTex * (0.86f + 0.16f * wrapDiff) + envColor * fresnel * 0.14f;

        float btnMask = smoothstep(0.735f, 0.750f, uv.x) *
                        (1.0f - smoothstep(0.960f, 0.975f, uv.x)) *
                        smoothstep(0.12f, 0.16f, uv.y) *
                        (1.0f - smoothstep(0.84f, 0.88f, uv.y));
        float sweepDist = (uv.x - uv.y * 0.22f) - (hitFlash * 1.4f - 0.2f);
        float sweep = exp(-(sweepDist * sweepDist) / 0.018f) * hitFlash;
        float rimGlow = (1.0f - smoothstep(0.0f, 0.055f, -pillSdf)) * (0.18f + hitFlash * 0.65f);
        lit += float3(1.25f, 0.98f, 0.42f) * (btnMask * hitFlash * 0.88f + sweep * 0.42f);
        lit += lerp(float3(0.28f, 0.72f, 1.28f), float3(1.22f, 0.98f, 0.44f), hitFlash) * rimGlow;

        return MakeSceneOutput(float4(min(lit, 1.45f), saturate(input.color.a) * edgeAlpha),
                               kCameraOnlyVelocity);
    }

    if (MaterialFlags.z > 1.5f) {
        float2 p = uv * 2.0f - 1.0f;
        float snapMorph = saturate(MaterialFlags.w);
        float lockFlash = max(ArticleOverlayUv.x, 0.0f);
        float crystalReveal = saturate(ArticleOverlayUv.y);
        float tileSeed = ArticleOverlayUv.z;

        float rectSdf = max(abs(p.x), abs(p.y)) - 0.94f;
        float box = max(abs(p.x), abs(p.y)) - 0.74f;
        float tabR = length(p - float2(0.76f, 0.0f)) - 0.18f;
        float tabT = length(p - float2(0.0f, 0.76f)) - 0.18f;
        float slotL = -(length(p - float2(-0.74f, 0.0f)) - 0.16f);
        float slotB = -(length(p - float2(0.0f, -0.74f)) - 0.16f);
        float puzzleSdf = max(min(box, min(tabR, tabT)), max(slotL, slotB));
        float sdf = lerp(rectSdf, puzzleSdf, snapMorph);
        clip(-sdf);

        if (crystalReveal < 0.999f) {
            float radialOrder = saturate(length(p) * 0.72f +
                                         frac(sin(tileSeed * 19.3f) * 43758.5f) * 0.28f);
            float dissolveDelta = radialOrder - (1.0f - crystalReveal);
            clip(dissolveDelta);
            lockFlash += (1.0f - smoothstep(0.0f, 0.22f, dissolveDelta)) * 1.45f;
        }

        float3 texFront = g_PageTex.Sample(g_Sampler, uv).rgb;
        float3 texBack = lerp(float3(0.95f, 0.94f, 0.89f), texFront, 0.18f);
        float3 baseTex = isFront ? texFront : texBack;
        float3 albedo = saturate(baseTex * input.color.rgb);
        albedo = lerp(albedo, float3(0.92f, 0.96f, 1.0f), snapMorph * 0.06f);

        float3 lit = albedo * (ambient + lightColor * (wrapDiff * 0.56f * shadow + backSSS)) +
                     float3(1.0f, 0.98f, 0.92f) * (paperSpec * (isFront ? 1.0f : 0.45f));
        lit += envColor * fresnel * 0.20f;

        float bevelEdge = 1.0f - smoothstep(0.0f, 0.075f, -sdf);
        float innerGroove = smoothstep(0.04f, 0.07f, -sdf) *
                            (1.0f - smoothstep(0.07f, 0.11f, -sdf));
        lit *= (1.0f - innerGroove * 0.26f * snapMorph);
        float3 seamTint = lerp(float3(0.32f, 0.82f, 1.38f),
                               float3(1.22f, 0.98f, 0.44f),
                               saturate(snapMorph * 0.65f + lockFlash * 0.35f));
        lit += seamTint * bevelEdge * (0.22f + snapMorph * 0.34f + lockFlash * 0.78f);
        lit += seamTint * (lockFlash * 0.15f);

        return MakeSceneOutput(float4(min(lit, 1.24f), 1.0f), kCameraOnlyVelocity);
    }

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
        lit *= 1.0f - 0.26f * exp(-d * d * 18.0f) * min(linkGlow, 1.0f);
        float ring1 = exp(-pow((d - (0.085f + linkGlow * 0.14f)) / 0.014f, 2.0f));
        float ring2 = exp(-pow((d - (0.042f + linkGlow * 0.065f)) / 0.010f, 2.0f)) * 0.45f;
        float rippleRing = exp(-pow((d - (0.14f + (1.45f - min(linkGlow, 1.45f)) * 0.34f)) / 0.018f, 2.0f)) * 0.35f;
        float softAura = exp(-d * d * 20.0f) * 0.14f;
        float3 portalColor = lerp(float3(0.22f, 0.74f, 1.35f),
                                  float3(1.24f, 0.96f, 0.38f),
                                  saturate(ring2 + linkGlow * 0.45f));
        lit += portalColor * (softAura + ring1 * 0.26f + ring2 * 0.22f + rippleRing * 0.48f) * min(linkGlow, 1.5f);
    }

    float portalOpen = saturate(MaterialFlags.w - 1.0f);
    if (portalOpen > 0.001f) {
        float2 portalDelta = (uv - ArticleOverlayUv.yz) * float2(1.0f, 1.25f);
        float portalDist = length(portalDelta);
        float portalRadius = portalOpen * 0.205f + saturate(MaterialFlags.w - 2.0f) * 0.32f;
        clip(portalDist - portalRadius);
        // 紙の縁に青いインクを残し、細い光だけを開口に沿わせる。
        float distanceToRim = portalDist - portalRadius;
        float lineWidth = max(fwidth(portalDist), 0.0035f);
        float edge = 1.0f - smoothstep(0.0f, lineWidth * 2.0f, distanceToRim);
        float ink = exp(-distanceToRim * 38.0f) * portalOpen;
        float angle = atan2(portalDelta.y, portalDelta.x);
        float glint = pow(saturate(0.5f + 0.5f * cos(2.0f * angle - portalOpen * 4.0f)), 5.0f);
        lit = lerp(lit, float3(0.055f, 0.22f, 0.58f), ink * 0.94f);
        lit += float3(0.38f, 0.82f, 1.0f) * edge * (0.72f + glint * 0.46f) * portalOpen;
    }

    float emergeGlow = MaterialFlags.w <= 1.0f ? saturate(MaterialFlags.w) : 0.0f;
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
