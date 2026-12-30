#pragma once
#include "noise.glsl"

// Physically-inspired Rayleigh + Mie atmospheric scattering, aerial perspective,
// and volumetric cloud density/shadow evaluation.

const float ATMO_PI = 3.14159265359;

float rayleighPhase(float cosTheta)
{
    return (3.0 / (16.0 * ATMO_PI)) * (1.0 + cosTheta * cosTheta);
}

float miePhaseHG(float cosTheta, float g)
{
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4);
    return (1.0 - g2) / (4.0 * ATMO_PI * pow(denom, 1.5));
}

// Fast analytic Rayleigh + Mie sky radiance for both live skybox and IBL baking.
vec3 evalAtmosphericSky(vec3 dir, vec3 sunDir, vec3 sunColor, float rayleighScale, float mieScale)
{
    dir = normalize(dir);
    sunDir = normalize(sunDir);

    float cosTheta = dot(dir, sunDir);
    float viewY = max(dir.y, 0.001);
    float sunY = sunDir.y;

    // Approximate optical depth using Chapman-like zenith scaling.
    float opticalView = exp(-viewY * 3.2) * 1.4 + 0.18;
    float opticalSun = exp(-max(sunY, -0.05) * 3.8) * 1.8 + 0.22;

    // Spectral Rayleigh coefficients (blue scatters strongly, red weakly).
    vec3 betaR = vec3(5.8e-3, 1.35e-2, 3.31e-2) * 58.0 * rayleighScale;
    vec3 betaM = vec3(0.022) * mieScale;

    vec3 viewExtinction = exp(-(betaR * opticalView + betaM * opticalView * 0.45));
    vec3 sunTransmittance = exp(-(betaR * opticalSun * 0.35 + betaM * opticalSun * 0.12));

    // Ozone twilight band (subtle purple/blue darkening near zenith at sunset).
    float sunsetFactor = clamp(1.0 - sunY * 3.2, 0.0, 1.0);
    vec3 ozoneTint = mix(vec3(1.0), vec3(0.72, 0.78, 1.05), sunsetFactor * viewY);

    float phaseR = rayleighPhase(cosTheta);
    float phaseM = miePhaseHG(cosTheta, 0.76);

    vec3 skyColor = sunColor * sunTransmittance * (
        betaR * phaseR * (1.0 - viewExtinction) * 3.2 +
        betaM * phaseM * 0.55 * (1.0 - viewExtinction.r * 0.6)
    ) * ozoneTint;

    // Day/night zenith ambient floor so twilight & dusk stay readable.
    float dayFactor = smoothstep(-0.18, 0.28, sunY);
    vec3 zenithDay = vec3(0.11, 0.27, 0.62) * rayleighScale;
    vec3 zenithNight = vec3(0.015, 0.025, 0.06);
    vec3 baseZenith = mix(zenithNight, zenithDay, dayFactor);
    vec3 horizonGlow = mix(vec3(0.03, 0.04, 0.08), vec3(0.55, 0.64, 0.78), dayFactor);
    horizonGlow = mix(horizonGlow, vec3(0.95, 0.46, 0.22) * sunColor, sunsetFactor * dayFactor * 0.65);
    skyColor += mix(horizonGlow, baseZenith, pow(clamp(dir.y, 0.0, 1.0), 0.55)) * 0.48;

    // Ground hemisphere bounce.
    if (dir.y < 0.0)
    {
        float groundBlend = smoothstep(0.0, -0.35, dir.y);
        vec3 groundCol = mix(vec3(0.015), vec3(0.09, 0.085, 0.075), dayFactor);
        skyColor = mix(skyColor, groundCol, groundBlend);
    }

    // Crisp HDR sun disk + warm aureole above horizon.
    float horizonMask = smoothstep(-0.04, 0.03, dir.y);
    float sunDisk = smoothstep(0.9990, 0.99975, cosTheta) * 14.0 * max(dayFactor, 0.1);
    float aureole = pow(max(cosTheta, 0.0), 64.0) * 1.15 * mieScale * dayFactor;
    skyColor += sunColor * sunTransmittance * (sunDisk + aureole) * horizonMask;

    return max(skyColor, vec3(0.0));
}

// Aerial perspective haze blending distant geometry toward atmospheric in-scattering.
vec3 applyAerialPerspective(vec3 color, vec3 worldPos, vec3 camPos, vec3 sunDir, vec3 sunColor,
                            float strength, float rayleighScale, float mieScale)
{
    if (strength <= 0.0001) return color;
    vec3 toFrag = worldPos - camPos;
    float dist = length(toFrag);
    vec3 dir = toFrag / max(dist, 1e-4);
    float heightFactor = exp(-max(worldPos.y, 0.0) * 0.018);
    float fogAmount = (1.0 - exp(-dist * 0.0065 * strength)) * mix(0.45, 1.0, heightFactor);
    fogAmount = clamp(fogAmount, 0.0, 0.92);
    vec3 inScatter = evalAtmosphericSky(vec3(dir.x, max(dir.y, 0.04), dir.z), sunDir, sunColor, rayleighScale, mieScale);
    return mix(color, inScatter, fogAmount);
}

// Volumetric cloud slab density (procedural FBM + detail erosion).
float sampleCloudDensity(vec3 p, float time, float coverage, float density)
{
    float baseHeight = 55.0;
    float topHeight = 95.0;
    float h = clamp((p.y - baseHeight) / (topHeight - baseHeight), 0.0, 1.0);
    if (h <= 0.0 || h >= 1.0) return 0.0;

    float heightProfile = smoothstep(0.0, 0.22, h) * (1.0 - smoothstep(0.65, 1.0, h));
    vec2 wind = vec2(time * 2.2, time * 0.9);
    float macro = fbm2D((p.xz + wind) * 0.011, 4);
    float detail = fbm3D(vec3(p.xz + wind * 1.4, p.y) * 0.032, 3);
    float shape = macro - (1.0 - coverage) * 0.92;
    shape = shape - detail * 0.22;
    return clamp(shape * heightProfile * density * 2.4, 0.0, 1.0);
}

// Cheap cloud shadow projected onto terrain/water along sun direction.
float sampleCloudShadow(vec3 worldPos, vec3 sunDir, float time, float coverage, float density)
{
    if (coverage <= 0.01 || density <= 0.01 || sunDir.y <= 0.05) return 1.0;
    float t = (72.0 - worldPos.y) / max(sunDir.y, 0.15);
    if (t <= 0.0) return 1.0;
    vec3 p = worldPos + sunDir * t;
    float c = sampleCloudDensity(p, time, coverage, density);
    return mix(1.0, 0.35, clamp(c * 1.5, 0.0, 1.0));
}
