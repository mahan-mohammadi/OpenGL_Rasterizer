#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec3 vTint;
in float vHeightMask;

uniform vec3 uCameraPos;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uBloomThreshold;
uniform float uRayleighScale;
uniform float uMieScale;
uniform float uAerialPerspective;
uniform int uEnableAtmosphere;

#include "include/atmosphere.glsl"

void main()
{
    vec3 N = normalize(vWorldNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(-uSunDirection);

    // Wrapped diffuse lighting softens foliage silhouettes.
    float wrap = max((dot(N, L) + 0.45) / 1.45, 0.0);

    // Subsurface scattering (back-lit translucency through leaves/blades).
    float sssPower = pow(clamp(dot(V, -L + N * 0.35), 0.0, 1.0), 3.0);
    vec3 sssColor = vTint * vec3(1.25, 1.35, 0.55) * sssPower * uSunColor * uSunIntensity * 0.55 * (0.35 + 0.65 * vHeightMask);

    // Ground-to-tip ambient occlusion gradient.
    float ao = mix(0.42, 1.0, vHeightMask);
    vec3 ambient = (vec3(0.18, 0.25, 0.38) * 0.65 + vec3(0.12, 0.14, 0.08) * 0.35) * vTint * ao;

    vec3 color = ambient + vTint * wrap * uSunColor * uSunIntensity * 0.72 * ao + sssColor;

    if (uEnableAtmosphere != 0)
    {
        color = applyAerialPerspective(
            color, vWorldPos, uCameraPos, L, uSunColor,
            uAerialPerspective, uRayleighScale, uMieScale
        );
    }

    FragColor = vec4(color, 1.0);
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (lum > uBloomThreshold) ? vec4(min(color - uBloomThreshold, vec3(2.5)), 1.0) : vec4(0.0);
}
