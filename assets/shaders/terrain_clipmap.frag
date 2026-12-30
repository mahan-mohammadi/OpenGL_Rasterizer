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

// Rotated dual-scale anti-tiling 2D FBM sample.
float sampleAntiTile(vec2 p, float freq)
{
    const mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    float a = fbm2D(p * freq, 3);
    float b = fbm2D((rot * p) * (freq * 0.43) + vec2(17.3, -9.1), 3);
    return mix(a, b, 0.45);
}

// Triplanar stratified rock noise (zero UV stretching on vertical cliffs).
float triplanarRock(vec3 wp, vec3 w)
{
    float nx = fbm2D(vec2(wp.z * 0.35, wp.y * 0.85 + fbm2D(wp.zy * 0.12, 2) * 1.4), 3);
    float ny = sampleAntiTile(wp.xz, 0.32);
    float nz = fbm2D(vec2(wp.x * 0.35, wp.y * 0.85 + fbm2D(wp.xy * 0.12, 2) * 1.4), 3);
    // Horizontal geological strata bands
    float strata = sin(wp.y * 1.75 + (nx * 0.5 + nz * 0.5) * 4.5) * 0.5 + 0.5;
    return mix(nx * w.x + ny * w.y + nz * w.z, strata, 0.38 * (1.0 - w.y));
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

    float bias = max(0.0022 * (1.0 - dot(N, L)), 0.0006);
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
    vec3 geomN = computeNormal(uv);
    float slope = 1.0 - clamp(geomN.y, 0.0, 1.0);

    // Triplanar blend weights from geometric normal.
    vec3 triW = pow(abs(geomN), vec3(4.0));
    triW /= max(triW.x + triW.y + triW.z, 1e-4);

    // Dual-scale world-space macro & micro breakup to kill repetition across distance.
    float macro = sampleAntiTile(vWorldPos.xz, 0.065);
    float micro = sampleAntiTile(vWorldPos.xz, 0.72);
    float pebbles = fbm2D(vWorldPos.xz * 3.8, 2);
    float rockField = triplanarRock(vWorldPos, triW);

    // Triplanar micro-normal perturbation (stratified rock bump on cliffs, soil bump on hills).
    float eps = 0.22;
    float rX = triplanarRock(vWorldPos + vec3(eps, 0.0, 0.0), triW);
    float rY = triplanarRock(vWorldPos + vec3(0.0, eps, 0.0), triW);
    float rZ = triplanarRock(vWorldPos + vec3(0.0, 0.0, eps), triW);
    vec3 bumpGrad = vec3(rockField - rX, rockField - rY, rockField - rZ) * mix(0.9, 2.2, smoothstep(0.14, 0.45, slope));
    vec3 N = normalize(geomN + bumpGrad * 0.48);

    // Hydraulic erosion masks (flow channels & deposited sediment).
    vec2 ero = (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0)
        ? texture(uErosionMap, uv).rg
        : vec2(0.0);
    float flowMask = clamp(ero.r * 2.2, 0.0, 1.0);
    float sedimentMask = clamp(ero.g * 2.0, 0.0, 1.0);

    // Natural biome splat weights with noise-broken transitions (never smooth painted gradients).
    float h = vHeight - uWaterLevel;
    float edgeNoise = (macro - 0.5) * 0.45 + (micro - 0.5) * 0.25;
    float wSand = smoothstep(1.35, -0.35, h + (macro - 0.5) * 0.95) * (1.0 - smoothstep(0.14, 0.34, slope));
    float wSnow = smoothstep(23.0, 35.0, h + (macro - 0.5) * 5.2 - slope * 15.0);
    float wRock = smoothstep(0.13, 0.36, slope + edgeNoise * 0.16);
    float wGrass = clamp(1.0 - wSand - wSnow - wRock, 0.0, 1.0);

    // Restrained, real-world geological albedo palette (rich earth, muted olive, dark rock).
    vec3 cSand = mix(vec3(0.22, 0.19, 0.14), vec3(0.32, 0.27, 0.20), pebbles * 0.65 + micro * 0.35);
    vec3 cDryGrass = mix(vec3(0.11, 0.125, 0.058), vec3(0.17, 0.155, 0.078), macro);
    vec3 cMeadow = mix(vec3(0.058, 0.095, 0.038), vec3(0.105, 0.135, 0.055), micro);
    vec3 cGrass = mix(cMeadow, cDryGrass, smoothstep(0.30, 0.72, macro + slope * 0.35));
    vec3 cMoss = vec3(0.042, 0.072, 0.030);
    cGrass = mix(cGrass, cMoss, smoothstep(7.0, 18.0, h) * 0.48);

    vec3 cRockDark = vec3(0.11, 0.105, 0.10);
    vec3 cRockWarm = vec3(0.24, 0.22, 0.195);
    vec3 cRock = mix(cRockDark, cRockWarm, clamp(rockField * 0.78 + micro * 0.22, 0.0, 1.0));

    vec3 cSediment = mix(vec3(0.16, 0.125, 0.09), vec3(0.24, 0.19, 0.14), micro);
    vec3 cSnow = mix(vec3(0.72, 0.76, 0.82), vec3(0.90, 0.92, 0.96), micro);

    float wSum = max(wSand + wGrass + wRock + wSnow, 1e-4);
    vec3 albedo = (cSand * wSand + cGrass * wGrass + cRock * wRock + cSnow * wSnow) / wSum;
    float roughness = (0.82 * wSand + 0.90 * wGrass + 0.84 * wRock + 0.56 * wSnow) / wSum;

    // Blend hydraulic erosion scree/rock channels & damp deposited soil.
    albedo = mix(albedo, cSediment, sedimentMask * 0.68);
    albedo = mix(albedo, cRockDark * 0.92, flowMask * 0.72);
    roughness = mix(roughness, 0.52, flowMask * 0.65);

    // Wet darkened sand/pebbles along the shoreline.
    float wetness = smoothstep(1.35, 0.0, h);
    albedo *= mix(1.0, 0.48, wetness);
    roughness = mix(roughness, 0.16, wetness);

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

    // Physical cool-sky / warm-ground hemisphere fill (prevents crushed pure-black north cliffs).
    float ao = clamp(1.0 - flowMask * 0.28 - slope * 0.14, 0.48, 1.0);
    vec3 skyAmb = vec3(0.24, 0.34, 0.52) * (0.50 + 0.50 * N.y);
    vec3 groundAmb = vec3(0.11, 0.10, 0.085) * (0.5 - 0.5 * N.y);
    vec3 ambient = (skyAmb + groundAmb) * max(albedo, vec3(0.05)) * ao;

    // GGX specular for sunlit wet shore, snow, and exposed quartz rock faces.
    float a = max(roughness * roughness, 0.03);
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / max(ATMO_PI * denom * denom, 1e-5);
    float F = 0.04 + 0.96 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    vec3 spec = vec3(D * F * 0.25) * NdotL * shadow * uSunColor * uSunIntensity;

    vec3 color = ambient + albedo * (NdotL * shadow * uSunColor * uSunIntensity * 0.92) * (1.0 - F) + spec;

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
    BrightColor = (lum > uBloomThreshold) ? vec4(min(color - uBloomThreshold, vec3(3.5)), 1.0) : vec4(0.0);
}
