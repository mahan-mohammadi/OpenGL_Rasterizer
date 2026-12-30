#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec2 vUV;
in vec4 vColorLife;
in vec2 vSeedKind;
in vec3 vWorldPos;

uniform float uTime;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uBloomThreshold;

#include "include/noise.glsl"

void main()
{
    float r = length(vUV);
    if (r >= 1.0) discard;

    float kind = vSeedKind.y;
    float seed = vSeedKind.x;

    if (kind > 0.5)
    {
        // Subtle sunlit atmospheric dust mote / sea spray (never distracting white blobs).
        float glow = exp(-r * r * 6.0) * vColorLife.a * 0.22;
        vec3 col = vColorLife.rgb * glow * 0.85;
        FragColor = vec4(col, glow);
        BrightColor = vec4(0.0);
        return;
    }

    // Subtle rooftop steam / vapor wisp.
    vec2 nUV = vUV * 1.45 + vec2(seed * 7.3, -uTime * 0.18 + seed * 3.1);
    float f = fbm2D(nUV, 4);
    float radial = smoothstep(1.0, 0.15, r);
    float density = smoothstep(0.28, 0.78, f * 0.95 + radial * 0.55) * radial;
    float alpha = density * vColorLife.a * 0.22;
    if (alpha < 0.01) discard;

    // Approximate volumetric light gradient toward sun direction.
    float topBias = clamp(vUV.y * 0.5 + 0.5, 0.0, 1.0);
    float sunLit = smoothstep(-0.2, 0.9, topBias * 0.75 + f * 0.35);
    vec3 litCol = vColorLife.rgb * (0.28 + 0.78 * sunLit) * mix(vec3(0.50, 0.56, 0.66), uSunColor, sunLit);
    litCol *= max(uSunIntensity * 0.35, 0.52);

    FragColor = vec4(litCol, alpha);
    BrightColor = vec4(0.0);
}
