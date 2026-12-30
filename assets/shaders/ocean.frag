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

void main()
{
    vec2 uv = vWorldPos.xz / uTerrainWorldSize + 0.5;
    float bedHeight = (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0)
        ? texture(uHeightMap, uv).r * uHeightScale
        : -15.0;
    float waterDepth = max(uWaterLevel - bedHeight, 0.0);

    // Fine capillary wave normal ripple from scrolling procedural noise.
    vec2 p1 = vWorldPos.xz * 0.55 + vec2(uTime * 0.35, -uTime * 0.18);
    vec2 p2 = vWorldPos.xz * 1.15 + vec2(-uTime * 0.25, uTime * 0.42);
    float rC = fbm2D(p1, 3) * 0.65 + fbm2D(p2, 2) * 0.35;
    float rX = fbm2D(p1 + vec2(0.08, 0.0), 3) * 0.65 + fbm2D(p2 + vec2(0.08, 0.0), 2) * 0.35;
    float rZ = fbm2D(p1 + vec2(0.0, 0.08), 3) * 0.65 + fbm2D(p2 + vec2(0.0, 0.08), 2) * 0.35;
    vec3 ripple = vec3((rC - rX) * 1.8, 0.0, (rC - rZ) * 1.8);

    vec3 N = normalize(vNormal + ripple);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(-uSunDirection);
    vec3 R = reflect(-V, N);
    vec3 H = normalize(L + V);

    // Schlick Fresnel.
    float NdotV = max(dot(N, V), 0.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);

    // Sky reflection using analytic Rayleigh + Mie atmosphere.
    vec3 skyReflect = evalAtmosphericSky(
        vec3(R.x, max(R.y, 0.02), R.z), L, uSunColor, uRayleighScale, uMieScale
    ) * 0.92;

    // Beer-Lambert depth absorption for tropical shallow -> deep ocean gradient.
    vec3 shallowCol = vec3(0.06, 0.42, 0.46);
    vec3 deepCol = vec3(0.015, 0.065, 0.14);
    vec3 transmittance = exp(-vec3(0.45, 0.14, 0.09) * waterDepth);
    vec3 waterBody = mix(deepCol, shallowCol, clamp(transmittance.g, 0.0, 1.0));

    // Subsurface scattering glow inside backlit wave crests.
    float sssBack = pow(clamp(dot(V, -L + N * 0.45), 0.0, 1.0), 4.0);
    float crestMask = smoothstep(-0.1, 0.9, vWaveHeight) + smoothstep(3.5, 0.2, waterDepth) * 0.45;
    vec3 sss = vec3(0.06, 0.58, 0.54) * sssBack * crestMask * uSunColor * uSunIntensity * 0.42;

    // Sun GGX specular glitter.
    float alpha = 0.06;
    float a2 = alpha * alpha;
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / max(ATMO_PI * denom * denom, 1e-5);
    vec3 spec = uSunColor * uSunIntensity * D * fresnel * max(dot(N, L), 0.0) * 1.15;

    // Shoreline foam & breaking crest foam.
    float shoreFoam = smoothstep(1.35, 0.05, waterDepth) * (0.65 + 0.35 * sin(waterDepth * 9.0 - uTime * 2.8));
    float foamNoise = smoothstep(0.32, 0.72, fbm2D(vWorldPos.xz * 0.9 + vec2(uTime * 0.12), 3));
    float foam = clamp((vFoam + shoreFoam * 0.95) * (0.55 + 0.65 * foamNoise), 0.0, 1.0);
    vec3 foamCol = vec3(0.86, 0.91, 0.95) * (0.35 + 0.65 * max(dot(N, L), 0.0)) * uSunColor * max(uSunIntensity * 0.45, 0.4);

    vec3 color = mix(waterBody + sss, skyReflect, clamp(fresnel, 0.04, 0.94)) + spec;
    color = mix(color, foamCol, foam * 0.85);

    if (uEnableAtmosphere != 0)
    {
        color = applyAerialPerspective(
            color, vWorldPos, uCameraPos, L, uSunColor,
            uAerialPerspective, uRayleighScale, uMieScale
        );
    }

    float shoreAlpha = smoothstep(0.0, 0.35, waterDepth);
    FragColor = vec4(color, mix(0.65, 0.98, shoreAlpha));
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (lum > uBloomThreshold) ? vec4(min(color - uBloomThreshold, vec3(5.0)), 1.0) : vec4(0.0);
}
