#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec3 vTint;
in vec2 vTexCoord;
in vec3 vLocalPos;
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

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

void main()
{
    vec3 N = normalize(vWorldNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(-uSunDirection);

    bool isTrunk = (vTexCoord.x < -0.5);
    vec3 color = vec3(0.0);

    // Physical cool-sky / warm-ground hemisphere fill (lifted slightly for translucent conifer canopy scatter).
    vec3 skyAmb = vec3(0.18, 0.24, 0.36) * (0.50 + 0.50 * N.y);
    vec3 groundAmb = vec3(0.09, 0.085, 0.065) * (0.5 - 0.5 * N.y);
    vec3 hemiAmb = skyAmb + groundAmb;

    if (isTrunk)
    {
        // Dark, rough furrowed conifer bark (roughness ~0.90-0.95).
        float barkNoise = fbm2D(vec2(atan(vLocalPos.z, vLocalPos.x) * 4.0, vLocalPos.y * 14.0), 3);
        vec3 barkAlb = mix(vec3(0.065, 0.050, 0.038), vec3(0.135, 0.105, 0.078), barkNoise);
        float NdotL = max(dot(N, L), 0.0);
        float trunkAO = mix(0.38, 0.72, vHeightMask);
        color = barkAlb * (hemiAmb * trunkAO + NdotL * uSunColor * uSunIntensity * 0.72 * trunkAO);
    }
    else
    {
        // Procedural alpha-tested needle spray / feather silhouette on branch cards.
        float distFromCenter = abs(vTexCoord.x - 0.5) * 2.0; // 0 at twig spine, 1 at outer tip
        float vAlong = vTexCoord.y;                        // 0 at trunk attach, 1 at branch tip
        float spineEnv = (1.0 - smoothstep(0.05, 0.98, vAlong)) * 0.95 + 0.12;
        float needleNoise = fbm2D(vec2(vTexCoord.x * 16.0, vTexCoord.y * 18.0 + distFromCenter * 3.0), 3);
        float twigRib = abs(sin((vAlong * 11.0 - distFromCenter * 2.8) * 3.14159));
        float alpha = (spineEnv - distFromCenter * 0.92) + (needleNoise - 0.45) * 0.62 + (twigRib - 0.5) * 0.25;
        if (alpha < 0.16)
            discard;

        // Subtle per-needle color & value breakup
        float microVar = fbm2D(vWorldPos.xz * 1.8 + vWorldPos.y * 2.4, 2);
        vec3 albedo = vTint * (0.72 + 0.48 * microVar);

        // Deep interior-to-tip crown AO so trees have rich 3D volume without crushing to black
        float radialAO = smoothstep(0.02, 0.32, length(vLocalPos.xz));
        float heightAO = mix(0.55, 1.0, vHeightMask);
        float ao = clamp(mix(0.48, 1.0, radialAO * 0.65 + heightAO * 0.35), 0.46, 1.0);

        // Wrapped diffuse through needle clusters
        float wrap = max((dot(N, L) + 0.36) / 1.36, 0.0);

        // Waxy conifer needle specular sheen
        vec3 H = normalize(L + V);
        float NdotH = max(dot(N, H), 0.0);
        float sheen = pow(NdotH, 24.0) * 0.09 * max(dot(N, L), 0.0) * uSunIntensity;

        // Back-lit subsurface scattering / translucency
        float sssPower = pow(clamp(dot(V, -L + N * 0.28), 0.0, 1.0), 3.2);
        vec3 sssColor = albedo * vec3(1.18, 1.24, 0.52) * sssPower * uSunColor * uSunIntensity * 0.42 * ao;

        color = albedo * (hemiAmb * ao + wrap * uSunColor * uSunIntensity * 0.78 * ao)
              + uSunColor * sheen * ao
              + sssColor;
    }

    if (uEnableAtmosphere != 0)
    {
        color = applyAerialPerspective(
            color, vWorldPos, uCameraPos, L, uSunColor,
            uAerialPerspective, uRayleighScale, uMieScale
        );
    }

    FragColor = vec4(color, 1.0);
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (lum > uBloomThreshold) ? vec4(min(color - uBloomThreshold, vec3(2.0)), 1.0) : vec4(0.0);
}
