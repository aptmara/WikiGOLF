#ifndef TITLE_ATMOSPHERE_HLSLI
#define TITLE_ATMOSPHERE_HLSLI

float3 ApplyTitleAtmosphere(float3 color, float3 worldPos, float4 camera,
                            float3 lightDirection) {
    float3 ray = worldPos - camera.xyz;
    float distanceToCamera = length(ray);
    float3 viewDirection = ray / max(distanceToCamera, 0.001f);
    float meanHeight = max((worldPos.y + camera.y) * 0.5f, 0.0f);
    float lowAir = exp(-meanHeight * 0.085f);
    float extinction = (0.0038f + 0.0042f * lowAir) * distanceToCamera;
    float fog = (1.0f - exp(-extinction)) * saturate(camera.w);
    float sun = pow(saturate(dot(viewDirection, normalize(-lightDirection))), 6.0f);
    float3 air = lerp(float3(0.60f, 0.72f, 0.76f),
                      float3(0.76f, 0.84f, 0.84f),
                      saturate(distanceToCamera / 150.0f));
    air += float3(0.16f, 0.11f, 0.055f) * sun;
    return lerp(color, air, fog);
}

#endif
