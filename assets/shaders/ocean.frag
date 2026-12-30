#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vNormal;
in float vFoam;
in float vWaveHeight;

uniform sampler2D uHeightMap;
uniform float uTerrainWorldSize;
uniform float uHeightScale;
uniform float uWaterLevel;
uniform float uTime;

uniform vec3 uCameraPos;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uBloomThreshold;
uniform float uRayleighScale;
uniform float uMieScale;
uniform float uAerialPerspective;
uniform int uEnableAtmosphere;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

// Dual-layer animated Voronoi-like caustic web for shallow seabed refraction.
float evalCaustic(vec2 p, float t)
{
    vec2 p1 = p * 0.72 + vec2(t * 0.22, -t * 0.14);
    vec2 p2 = p * 0.94 + vec2(-t * 0.18, t * 0.24);
    float c1 = abs(fbm2D(p1, 2) - 0.5);
    float c2 = abs(fbm2D(p2, 2) - 0.5);
    float ridge = pow(clamp(1.0 - (c1 + c2) * 1.45, 0.0, 1.0), 4.0);
    return ridge;
}

void main()
{
    vec2 uv = vWorldPos.xz / uTerrainWorldSize + 0.5;
    float edgeDist = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    float borderFade = smoothstep(0.0, 0.08, edgeDist);
    float rawBed = (edgeDist > 0.0)
        ? texture(uHeightMap, clamp(uv, 0.001, 0.999)).r * uHeightScale
        : -15.0;
    float bedHeight = mix(-15.0, rawBed, borderFade);
    float waterDepth = max(uWaterLevel - bedHeight, 0.0);

    // Multi-octave capillary & wind-driven ripple normal perturbation.
    const mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    vec2 p1 = vWorldPos.xz * 0.48 + vec2(uTime * 0.30, -uTime * 0.16);
    vec2 p2 = (rot * vWorldPos.xz) * 1.08 + vec2(-uTime * 0.22, uTime * 0.38);
    vec2 p3 = vWorldPos.xz * 2.35 + vec2(uTime * 0.45, uTime * 0.28);
    float rC = fbm2D(p1, 3) * 0.52 + fbm2D(p2, 2) * 0.33 + fbm2D(p3, 2) * 0.15;
    float rX = fbm2D(p1 + vec2(0.06, 0.0), 3) * 0.52 + fbm2D(p2 + vec2(0.06, 0.0), 2) * 0.33 + fbm2D(p3 + vec2(0.06, 0.0), 2) * 0.15;
    float rZ = fbm2D(p1 + vec2(0.0, 0.06), 3) * 0.52 + fbm2D(p2 + vec2(0.0, 0.06), 2) * 0.33 + fbm2D(p3 + vec2(0.0, 0.06), 2) * 0.15;
    vec3 ripple = vec3((rC - rX) * 1.95, 0.0, (rC - rZ) * 1.95);

    vec3 N = normalize(vNormal + ripple);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(-uSunDirection);
    vec3 R = reflect(-V, N);
    vec3 H = normalize(L + V);

    // Physical water Schlick Fresnel (F0 = 0.02 for air-water IOR ~1.333).
    float NdotV = max(dot(N, V), 0.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);

    // Crisp sky reflection using Rayleigh + Mie atmospheric dome.
    vec3 skyReflect = evalAtmosphericSky(
        vec3(R.x, max(R.y, 0.015), R.z), L, uSunColor, uRayleighScale, uMieScale
    ) * 0.90;

    // Optical Beer-Lambert spectral depth absorption:
    // Shallow water reveals darkened seabed sand/rock with subtle chromatic caustics,
    // transitioning smoothly into deep muted slate-blue / teal.
    vec3 bedBase = mix(vec3(0.18, 0.155, 0.115), vec3(0.11, 0.115, 0.11), smoothstep(0.5, 4.0, waterDepth));
    float causticMask = exp(-waterDepth * 0.45) * smoothstep(0.04, 0.45, waterDepth) * max(dot(vec3(0,1,0), L), 0.0);
    vec3 caustics = vec3(
        evalCaustic(vWorldPos.xz + vec2(0.06, 0.0), uTime),
        evalCaustic(vWorldPos.xz, uTime),
        evalCaustic(vWorldPos.xz - vec2(0.06, 0.0), uTime)
    ) * uSunColor * uSunIntensity * 0.28 * causticMask;

    vec3 deepScatter = vec3(0.012, 0.042, 0.072);
    vec3 shallowScatter = vec3(0.038, 0.145, 0.165);
    vec3 transmittance = exp(-vec3(0.52, 0.18, 0.11) * waterDepth);
    vec3 underwaterBed = (bedBase * (0.22 + 0.55 * max(dot(vec3(0,1,0), L), 0.0)) + caustics);
    vec3 waterBody = mix(deepScatter, mix(shallowScatter, underwaterBed, 0.65), transmittance);

    // Restrained subsurface scattering glow inside backlit wave crests.
    float sssBack = pow(clamp(dot(V, -L + N * 0.40), 0.0, 1.0), 4.5);
    float crestMask = smoothstep(-0.08, 0.85, vWaveHeight) + smoothstep(2.5, 0.2, waterDepth) * 0.30;
    vec3 sss = vec3(0.04, 0.28, 0.27) * sssBack * crestMask * uSunColor * uSunIntensity * 0.32;

    // Sharp sun GGX specular glitter.
    float alpha = 0.036;
    float a2 = alpha * alpha;
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / max(ATMO_PI * denom * denom, 1e-5);
    vec3 spec = uSunColor * uSunIntensity * D * fresnel * max(dot(N, L), 0.0) * 1.1;

    // Thin broken lacy shoreline foam driven by actual terrain depth.
    float waveLap = 0.5 + 0.5 * sin(waterDepth * 12.0 - uTime * 2.4 + fbm2D(vWorldPos.xz * 0.6, 2) * 3.0);
    float shoreBand = smoothstep(0.75, 0.04, waterDepth) * (0.35 + 0.65 * waveLap);
    float lacyBreakup = smoothstep(0.38, 0.76, fbm2D(vWorldPos.xz * 1.6 + vec2(uTime * 0.10, -uTime * 0.08), 3));
    float foam = clamp((vFoam * 0.55 + shoreBand * 0.88) * lacyBreakup, 0.0, 0.92);
    vec3 foamCol = vec3(0.82, 0.86, 0.90) * (0.28 + 0.72 * max(dot(N, L), 0.0)) * uSunColor * max(uSunIntensity * 0.32, 0.35);

    vec3 color = mix(waterBody + sss, skyReflect, clamp(fresnel, 0.03, 0.95)) + spec;
    color = mix(color, foamCol, foam * 0.78);

    if (uEnableAtmosphere != 0)
    {
        color = applyAerialPerspective(
            color, vWorldPos, uCameraPos, L, uSunColor,
            uAerialPerspective, uRayleighScale, uMieScale
        );
    }

    float shoreAlpha = smoothstep(0.0, 0.28, waterDepth);
    FragColor = vec4(color, mix(0.45, 0.98, shoreAlpha));
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (lum > uBloomThreshold) ? vec4(min(color - uBloomThreshold, vec3(4.5)), 1.0) : vec4(0.0);
}
