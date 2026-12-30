#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec2 vTerrainUV;
in float vClipLevel;
in float vHeight;

uniform sampler2D uHeightMap;
uniform sampler2D uErosionMap; // R = water/flow erosion mask, G = sediment deposition
uniform sampler2DArray uShadowMap;
uniform mat4 uCascadeLightSpaces[3];
uniform float uCascadeSplits[3];
uniform mat4 uView;

uniform vec3 uCameraPos;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uTerrainWorldSize;
uniform float uHeightScale;
uniform float uWaterLevel;
uniform float uBloomThreshold;
uniform float uRayleighScale;
uniform float uMieScale;
uniform float uAerialPerspective;
uniform int uEnableAtmosphere;
uniform int uShowClipmapLOD;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

float sampleHeightUV(vec2 uv)
{
    return texture(uHeightMap, clamp(uv, 0.001, 0.999)).r * uHeightScale;
}

vec3 computeNormal(vec2 uv)
{
    vec2 texel = 1.0 / vec2(textureSize(uHeightMap, 0));
    float worldStep = texel.x * uTerrainWorldSize;
    float hL = sampleHeightUV(uv - vec2(texel.x, 0.0));
    float hR = sampleHeightUV(uv + vec2(texel.x, 0.0));
    float hD = sampleHeightUV(uv - vec2(0.0, texel.y));
    float hU = sampleHeightUV(uv + vec2(0.0, texel.y));
    return normalize(vec3(hL - hR, 2.0 * worldStep, hD - hU));
}

float computeCascadeShadow(vec3 worldPos, vec3 N, vec3 L)
{
    float viewZ = abs((uView * vec4(worldPos, 1.0)).z);
    int layer = 2;
    if (viewZ < uCascadeSplits[0]) layer = 0;
    else if (viewZ < uCascadeSplits[1]) layer = 1;

    vec4 ls = uCascadeLightSpaces[layer] * vec4(worldPos, 1.0);
    vec3 proj = ls.xyz / max(ls.w, 1e-5);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0)
        return 1.0;

    float bias = max(0.0028 * (1.0 - dot(N, L)), 0.0008);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float vis = 0.0;
    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float d = texture(uShadowMap, vec3(proj.xy + vec2(x, y) * texel, float(layer))).r;
            vis += (proj.z - bias <= d) ? 1.0 : 0.0;
        }
    }
    return vis / 9.0;
}

void main()
{
    vec2 uv = vTerrainUV;
    vec3 N = computeNormal(uv);
    float slope = 1.0 - clamp(N.y, 0.0, 1.0);

    // Procedural micro-detail normal & roughness breakup (triplanar-style XZ noise).
    float n1 = fbm2D(vWorldPos.xz * 0.14, 4);
    float n2 = fbm2D(vWorldPos.xz * 0.65, 3);
    float detailBump = (n2 - 0.5) * 0.18;
    vec3 detailN = normalize(N + vec3(
        (fbm2D(vWorldPos.xz * 0.9 + vec2(0.15, 0.0), 2) - n2) * 0.65,
        0.0,
        (fbm2D(vWorldPos.xz * 0.9 + vec2(0.0, 0.15), 2) - n2) * 0.65
    ));
    N = normalize(mix(N, detailN, 0.55));

    // Hydraulic erosion masks (flow channels & deposited sediment).
    vec2 ero = (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0)
        ? texture(uErosionMap, uv).rg
        : vec2(0.0);
    float flowMask = clamp(ero.r * 2.2, 0.0, 1.0);
    float sedimentMask = clamp(ero.g * 2.0, 0.0, 1.0);

    // Texture Splatting weights: sand, grass, forest moss, scree/rock, eroded mud, alpine snow.
    float h = vHeight - uWaterLevel;
    float wSand = smoothstep(3.8, -0.5, h + (n1 - 0.5) * 1.6) * (1.0 - smoothstep(0.18, 0.42, slope));
    float wSnow = smoothstep(22.0, 34.0, h + (n1 - 0.5) * 4.5 - slope * 14.0);
    float wRock = smoothstep(0.16, 0.44, slope + detailBump * 0.25);
    float wGrass = clamp(1.0 - wSand - wSnow - wRock, 0.0, 1.0);

    vec3 cSand = mix(vec3(0.42, 0.36, 0.26), vec3(0.54, 0.47, 0.35), n2);
    vec3 cGrass = mix(vec3(0.11, 0.22, 0.08), vec3(0.22, 0.31, 0.12), n1);
    vec3 cMoss = vec3(0.07, 0.15, 0.06);
    cGrass = mix(cGrass, cMoss, smoothstep(8.0, 18.0, h) * 0.55);
    vec3 cRock = mix(vec3(0.16, 0.15, 0.14), vec3(0.30, 0.28, 0.26), n1 * 0.7 + n2 * 0.3);
    vec3 cSediment = mix(vec3(0.24, 0.18, 0.12), vec3(0.33, 0.26, 0.19), n2);
    vec3 cSnow = mix(vec3(0.76, 0.80, 0.86), vec3(0.92, 0.94, 0.98), n2);

    float wSum = max(wSand + wGrass + wRock + wSnow, 1e-4);
    vec3 albedo = (cSand * wSand + cGrass * wGrass + cRock * wRock + cSnow * wSnow) / wSum;
    float roughness = (0.78 * wSand + 0.86 * wGrass + 0.72 * wRock + 0.48 * wSnow) / wSum;

    // Blend hydraulic erosion channels & deposited alluvial sediment.
    albedo = mix(albedo, cSediment, sedimentMask * 0.65);
    albedo = mix(albedo, cRock * 0.72, flowMask * 0.70);
    roughness = mix(roughness, 0.34, flowMask * 0.65);

    // Subtle dark wet shoreline band.
    float wetness = smoothstep(1.3, 0.0, h);
    albedo *= mix(1.0, 0.58, wetness);
    roughness = mix(roughness, 0.18, wetness);

    // Optional Geometry Clipmap LOD visualization tint.
    if (uShowClipmapLOD != 0)
    {
        vec3 lodColors[4] = vec3[](
            vec3(0.3, 1.0, 0.4),
            vec3(1.0, 0.9, 0.2),
            vec3(1.0, 0.45, 0.2),
            vec3(0.5, 0.6, 1.0)
        );
        int idx = clamp(int(vClipLevel), 0, 3);
        albedo = mix(albedo, lodColors[idx], 0.35);
    }

    vec3 L = normalize(-uSunDirection);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);

    float NdotL = max(dot(N, L), 0.0);
    float shadow = computeCascadeShadow(vWorldPos, N, L);

    // Ambient hemisphere + subtle crevice AO from erosion mask.
    float ao = 1.0 - flowMask * 0.28 - slope * 0.15;
    vec3 skyAmb = vec3(0.20, 0.29, 0.46) * (0.5 + 0.5 * N.y);
    vec3 groundAmb = vec3(0.11, 0.09, 0.07) * (0.5 - 0.5 * N.y);
    vec3 ambient = (skyAmb + groundAmb) * albedo * clamp(ao, 0.35, 1.0);

    // GGX specular for sunlit rocks, wet shore, and snow.
    float a = max(roughness * roughness, 0.04);
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / max(ATMO_PI * denom * denom, 1e-5);
    float F = 0.04 + 0.96 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    vec3 spec = vec3(D * F * 0.25) * NdotL * shadow * uSunColor * uSunIntensity;

    vec3 color = ambient + albedo * (NdotL * shadow * uSunColor * uSunIntensity) * (1.0 - F) + spec;

    // Aerial perspective scattering.
    if (uEnableAtmosphere != 0)
    {
        color = applyAerialPerspective(
            color, vWorldPos, uCameraPos, L, uSunColor,
            uAerialPerspective, uRayleighScale, uMieScale
        );
    }

    FragColor = vec4(color, 1.0);
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (lum > uBloomThreshold) ? vec4(min(color - uBloomThreshold, vec3(4.0)), 1.0) : vec4(0.0);
}
