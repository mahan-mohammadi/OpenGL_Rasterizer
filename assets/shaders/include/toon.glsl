#pragma once

// Stylized cel/toon shading helper.

vec3 evalToon(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float roughness,
              int toonBands, vec3 rimColor, float rimStrength)
{
    float NdotL = max(dot(N, L), 0.0);
    float bands = max(float(toonBands), 1.0);
    float quantized = floor(NdotL * bands) / bands;
    quantized = mix(0.15, 1.0, quantized);

    vec3 H = normalize(V + L);
    float spec = pow(max(dot(N, H), 0.0), 32.0);
    float specBand = step(0.5, spec) * (1.0 - roughness) * 0.4;

    float rim = 1.0 - max(dot(N, V), 0.0);
    float rimBand = smoothstep(0.6, 0.65, rim) * rimStrength * NdotL;

    return (albedo * quantized + vec3(specBand) + rimColor * rimBand) * radiance;
}
