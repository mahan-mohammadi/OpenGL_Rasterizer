#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec3 vTangent;
in vec3 vBitangent;
in float vViewDepth;

struct DirLight
{
    vec3 direction;
    vec3 color;
    float intensity;
};

struct PointLight
{
    vec3 position;
    vec3 color;
    float intensity;
    int castsShadow;
};

uniform vec3 viewPos;
uniform int uShadingMode;
uniform int uToonBands;
uniform float uBloomThreshold;
uniform float uIBLIntensity;
uniform int uDebugView;

uniform vec3 uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uAO;
uniform sampler2D uScreenAO;
uniform int uUseScreenAO;
uniform float uViewportWidth, uViewportHeight;
uniform vec3 uEmissive;
uniform float uOpacity;
uniform int uUseTransmission;
uniform float uTransmission, uIOR, uThickness, uAttenuationDistance, uDispersion;
uniform vec3 uAttenuationColor;
uniform sampler2D uTransmissionColor, uTransmissionDepth;
uniform mat4 uTransmissionVP;
uniform mat4 uView, uProjection;
uniform int uUseSSR, uSSRSteps;
uniform vec3 uRimColor;
uniform float uRimStrength;

uniform int uHasAlbedoMap;
uniform sampler2D uAlbedoMap;
uniform int uHasNormalMap;
uniform sampler2D uNormalMap;
uniform int uHasMetallicRoughnessMap;
uniform sampler2D uMetallicRoughnessMap;
uniform int uHasAOMap;
uniform sampler2D uAOMap;
uniform int uHasEmissiveMap;
uniform sampler2D uEmissiveMap;

const int NUM_CASCADES = 3;
uniform sampler2DArray shadowMap;
uniform mat4 uCascadeLightSpaces[NUM_CASCADES];
uniform float uCascadeSplits[NUM_CASCADES];
uniform int uEnablePCSS;
uniform float uShadowLightAngle;

uniform samplerCube uPointShadowMap0;
uniform samplerCube uPointShadowMap1;
uniform samplerCube uPointShadowMap2;
uniform samplerCube uPointShadowMap3;
uniform float uPointShadowFarPlane;

uniform samplerCube uIrradianceMap;
uniform samplerCube uPrefilterMap;
uniform sampler2D uBrdfLUT;

uniform DirLight directionalLight;
uniform int numPointLights;
uniform PointLight pointLights[4];

const float PI = 3.14159265359;
const float MAX_REFLECTION_LOD = 4.0;

const vec3 sampleOffsetDirections[20] = vec3[](
    vec3( 1,  1,  1), vec3( 1, -1,  1), vec3(-1, -1,  1), vec3(-1,  1,  1),
    vec3( 1,  1, -1), vec3( 1, -1, -1), vec3(-1, -1, -1), vec3(-1,  1, -1),
    vec3( 1,  1,  0), vec3( 1, -1,  0), vec3(-1, -1,  0), vec3(-1,  1,  0),
    vec3( 1,  0,  1), vec3(-1,  0,  1), vec3( 1,  0, -1), vec3(-1,  0, -1),
    vec3( 0,  1,  1), vec3( 0, -1,  1), vec3( 0, -1, -1), vec3( 0,  1, -1)
);

vec3 computeShadingNormal(vec3 geomN)
{
    if (uHasNormalMap == 0 || dot(vTangent, vTangent) < 1e-6)
        return geomN;

    vec3 T = normalize(vTangent);
    T = normalize(T - dot(T, geomN) * geomN);

    vec3 B = cross(geomN, T);
    if (dot(vBitangent, vBitangent) > 1e-6 && dot(B, vBitangent) < 0.0)
        B = -B;

    vec3 tangentNormal = texture(uNormalMap, vTexCoord).xyz * 2.0 - 1.0;
    return normalize(mat3(T, B, geomN) * tangentNormal);
}

// Fixed disk pattern avoids frame-to-frame noise. Directional lights use
// angular radius * blocker/receiver separation, not perspective depth ratios.
const vec2 shadowDisk[16] = vec2[16](
    vec2(0.0,0.0), vec2(-0.326,-0.406), vec2(-0.840,-0.074),
    vec2(-0.696,0.457), vec2(-0.203,0.621), vec2(0.962,-0.195),
    vec2(0.473,-0.480), vec2(0.519,0.767), vec2(0.185,-0.893),
    vec2(0.507,0.064), vec2(0.896,0.412), vec2(-0.322,-0.933),
    vec2(-0.792,-0.586), vec2(-0.102,0.957), vec2(0.235,0.329),
    vec2(-0.455,0.125));

float directionalPCSS(int layer, vec3 p, float bias, vec2 texel)
{
    mat4 m = uCascadeLightSpaces[layer];
    // Norms of the orthographic projection rows convert normalized depth
    // to world units and world-space widths to UV units, respectively.
    float depthScale = 0.5 * length(vec3(m[0][2],m[1][2],m[2][2]));
    vec2 uvScale = 0.5 * vec2(length(vec3(m[0][0],m[1][0],m[2][0])),
                              length(vec3(m[0][1],m[1][1],m[2][1])));
    float angular = tan(radians(uShadowLightAngle));
    // Bounded search and filter footprints limit GPU cost and cascade leakage.
    vec2 searchRadius = clamp(8.0 * angular * uvScale, 2.0 * texel, 24.0 * texel);
    float blockerSum = 0.0;
    int blockers = 0;
    for (int i = 0; i < 16; ++i) {
        float d = texture(shadowMap, vec3(p.xy + shadowDisk[i]*searchRadius, float(layer))).r;
        if (d < p.z - bias) { blockerSum += d; ++blockers; }
    }
    if (blockers == 0) return 0.0;
    float gap = max(0.0, p.z - blockerSum / float(blockers)) / max(depthScale, 1e-6);
    vec2 radius = clamp(gap * angular * uvScale, texel, 24.0 * texel);
    float shadow = 0.0;
    for (int i = 0; i < 16; ++i) {
        float d = texture(shadowMap, vec3(p.xy + shadowDisk[i]*radius, float(layer))).r;
        shadow += (p.z - bias > d) ? 1.0 : 0.0;
    }
    return shadow / 16.0;
}

float sampleCascadePCF(int cascadeIdx, vec3 worldPos, vec3 N, vec3 L)
{
    vec4 lightSpacePos = uCascadeLightSpaces[cascadeIdx] * vec4(worldPos, 1.0);
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0)
        return 0.0;

    float cascadeBiasScale = (cascadeIdx == 0) ? 0.5 : ((cascadeIdx == 1) ? 1.0 : 1.8);
    float bias = max(0.006 * (1.0 - dot(N, L)), 0.0012) * cascadeBiasScale;
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0).xy);

    if (uEnablePCSS != 0)
        return directionalPCSS(cascadeIdx, projCoords, bias, texelSize);

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float pcfDepth = texture(
                shadowMap,
                vec3(projCoords.xy + vec2(x, y) * texelSize, float(cascadeIdx))
            ).r;
            shadow += (projCoords.z - bias) > pcfDepth ? 1.0 : 0.0;
        }
    }

    return shadow / 9.0;
}

float calcDirectionalShadow(vec3 worldPos, vec3 N, vec3 L)
{
    int cascadeIdx = NUM_CASCADES - 1;
    for (int i = 0; i < NUM_CASCADES; ++i)
    {
        if (vViewDepth < uCascadeSplits[i])
        {
            cascadeIdx = i;
            break;
        }
    }
    return sampleCascadePCF(cascadeIdx, worldPos, N, L);
}

float samplePointCubeShadow(samplerCube cubeMap, vec3 fragPos, vec3 lightPos, vec3 N, vec3 L)
{
    vec3 fragToLight = fragPos - lightPos;
    float currentDepth = length(fragToLight);
    if (currentDepth >= uPointShadowFarPlane)
        return 0.0;

    float viewDistance = length(viewPos - fragPos);
    float diskRadius = (1.0 + (viewDistance / uPointShadowFarPlane)) * 0.025;
    float bias = max(0.06 * (1.0 - dot(N, L)), 0.015);
    float shadow = 0.0;

    for (int i = 0; i < 20; ++i)
    {
        float closestDepth = texture(cubeMap, fragToLight + sampleOffsetDirections[i] * diskRadius).r;
        closestDepth *= uPointShadowFarPlane;
        if (currentDepth - bias > closestDepth)
            shadow += 1.0;
    }

    return shadow / 20.0;
}

float calcPointShadow(int index, vec3 fragPos, vec3 lightPos, vec3 N, vec3 L)
{
    if (index == 0)
        return samplePointCubeShadow(uPointShadowMap0, fragPos, lightPos, N, L);
    else if (index == 1)
        return samplePointCubeShadow(uPointShadowMap1, fragPos, lightPos, N, L);
    else if (index == 2)
        return samplePointCubeShadow(uPointShadowMap2, fragPos, lightPos, N, L);
    else if (index == 3)
        return samplePointCubeShadow(uPointShadowMap3, fragPos, lightPos, N, L);
    return 0.0;
}

float distributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.000001);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 evalPBR(
    vec3 N,
    vec3 V,
    vec3 L,
    vec3 radiance,
    vec3 albedo,
    float metallic,
    float roughness,
    vec3 F0,
    float transmission
)
{
    vec3 H = normalize(V + L);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo * (1.0 - transmission) / PI + specular) * radiance * NdotL;
}

vec3 evalToon(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float roughness)
{
    float NdotL = max(dot(N, L), 0.0);
    float bands = max(float(uToonBands), 1.0);
    float quantized = floor(NdotL * bands) / bands;
    quantized = mix(0.15, 1.0, quantized);

    vec3 H = normalize(V + L);
    float spec = pow(max(dot(N, H), 0.0), 32.0);
    float specBand = step(0.5, spec) * (1.0 - roughness) * 0.4;

    float rim = 1.0 - max(dot(N, V), 0.0);
    float rimBand = smoothstep(0.6, 0.65, rim) * uRimStrength * NdotL;

    return (albedo * quantized + vec3(specBand) + uRimColor * rimBand) * radiance;
}

// Positive eye-space depth for the renderer's perspective projection.
float ssrLinearDepth(float depth)
{
    return uProjection[3][2] / (depth * 2.0 - 1.0 + uProjection[2][2]);
}

bool ssrProbe(vec3 p, out vec2 uv, out float delta, out bool geometry)
{
    vec4 clip = uProjection * vec4(p, 1.0);
    if (clip.w <= 0.0) return false;
    vec3 ndc = clip.xyz / clip.w;
    uv = ndc.xy * 0.5 + 0.5;
    if (any(greaterThan(abs(ndc), vec3(1.0)))) return false;
    float d = textureLod(uTransmissionDepth, uv, 0.0).r;
    geometry = d < 0.999999;
    delta = -p.z - ssrLinearDepth(d);
    return true;
}

vec3 screenReflection(vec3 N, vec3 R, float roughness, vec3 fallback)
{
    if (uUseSSR == 0 || roughness >= 0.65) return fallback;
    vec3 origin = (uView * vec4(vWorldPos, 1.0)).xyz;
    vec3 ray = normalize(mat3(uView) * R);
    // Offset along the surface normal to avoid immediately hitting the source.
    origin += normalize(mat3(uView) * N) * max(0.035, -origin.z * 0.002);
    float previousT = 0.0;
    vec2 uv;
    float previousDelta;
    bool hasGeometry;
    if (!ssrProbe(origin, uv, previousDelta, hasGeometry)) return fallback;
    float maxDistance = 18.0;
    int steps = clamp(uSSRSteps, 8, 64);
    for (int i = 1; i <= 64; ++i)
    {
        if (i > steps) break;
        float fraction = float(i) / float(steps);
        float t = 0.04 + maxDistance * fraction * sqrt(fraction);
        float delta;
        if (!ssrProbe(origin + ray * t, uv, delta, hasGeometry)) break;
        // Look for a front-to-back depth crossing, not simply any hidden point.
        if (hasGeometry && delta >= 0.0 && previousDelta < 0.0)
        {
            float lo = previousT, hi = t;
            for (int j = 0; j < 5; ++j)
            {
                float mid = (lo + hi) * 0.5;
                vec2 midUV; float midDelta; bool midGeometry;
                if (!ssrProbe(origin + ray * mid, midUV, midDelta, midGeometry)) return fallback;
                if (midGeometry && midDelta >= 0.0) hi = mid;
                else lo = mid;
            }
            vec3 hit = origin + ray * hi;
            if (!ssrProbe(hit, uv, delta, hasGeometry)) return fallback;
            float thickness = 0.10 + 0.012 * abs(hit.z);
            if (hasGeometry && hi > 0.09 && delta >= 0.0 && delta < thickness)
            {
                float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
                float confidence = smoothstep(0.0, 0.075, edge)
                    * (1.0 - smoothstep(0.35, 0.65, roughness))
                    * (1.0 - smoothstep(12.0, maxDistance, hi))
                    * (1.0 - smoothstep(thickness * 0.5, thickness, delta));
                float maxLod = floor(log2(float(max(textureSize(uTransmissionColor, 0).x,
                                                   textureSize(uTransmissionColor, 0).y))));
                vec3 reflected = textureLod(uTransmissionColor, uv,
                    min(maxLod, roughness * roughness * 12.0)).rgb;
                // The local HDR radiance is already lit; do not scale it by IBL intensity.
                return mix(fallback, reflected, confidence);
            }
        }
        previousT = t;
        previousDelta = delta;
    }
    return fallback;
}

vec3 evalIBL(vec3 N, vec3 V, vec3 albedo, float metallic, float roughness, float ao, float screenAO, vec3 F0, float transmission)
{
    vec3 irradiance = texture(uIrradianceMap, N).rgb;

    if (uShadingMode != 0)
        return irradiance * albedo * ao * screenAO * uIBLIntensity;

    float NdotV = max(dot(N, V), 0.0);
    vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kS = F;
    vec3 kD = (1.0 - kS) * (1.0 - metallic);

    vec3 diffuse = irradiance * albedo;

    vec3 R = reflect(-V, N);
    vec3 prefilteredColor = textureLod(uPrefilterMap, R, roughness * MAX_REFLECTION_LOD).rgb;
    vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
    vec3 reflected = screenReflection(N, R, roughness, prefilteredColor * uIBLIntensity);
    vec3 specular = reflected * (F * brdf.x + brdf.y);

    return (kD * diffuse * screenAO * (1.0 - transmission) * uIBLIntensity + specular) * ao;
}

// Single-interface screen-space approximation, with a roughness-filtered
// opaque HDR snapshot and a prefiltered environment fallback at screen edges.
vec3 sampleTransmission(vec3 N, vec3 V, float ior, float path, float roughness)
{
    vec3 ray = refract(-V, N, 1.0 / ior);
    if (dot(ray, ray) < 1e-6) ray = reflect(-V, N);
    vec4 projected = uTransmissionVP * vec4(vWorldPos + ray * path, 1.0);
    vec3 fallback = textureLod(uPrefilterMap, ray, roughness * MAX_REFLECTION_LOD).rgb * uIBLIntensity;
    if (projected.w <= 0.0) return fallback;
    vec2 uv = projected.xy / projected.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return fallback;
    // Avoid sampling opaque foreground objects closer than the glass entry.
    if (texture(uTransmissionDepth, uv).r + 0.0001 < gl_FragCoord.z) return fallback;
    float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
    float maxLod = floor(log2(float(max(textureSize(uTransmissionColor, 0).x,
                                       textureSize(uTransmissionColor, 0).y))));
    vec3 screen = textureLod(uTransmissionColor, uv, roughness * min(maxLod, 7.0)).rgb;
    return mix(fallback, screen, smoothstep(0.0, 0.035, edge));
}

void main()
{
    vec4 texAlbedo = (uHasAlbedoMap != 0)
        ? texture(uAlbedoMap, vTexCoord)
        : vec4(1.0);
    vec3 albedo = pow(texAlbedo.rgb, vec3(2.2)) * uAlbedo;
    float alpha = clamp(uOpacity * texAlbedo.a, 0.0, 1.0);

    float metallic = uMetallic;
    float roughness = uRoughness;
    if (uHasMetallicRoughnessMap != 0)
    {
        vec3 mr = texture(uMetallicRoughnessMap, vTexCoord).rgb;
        roughness *= mr.g;
        metallic *= mr.b;
    }
    metallic = clamp(metallic, 0.0, 1.0);
    float clampedRoughness = clamp(roughness, 0.04, 1.0);

    float ao = uAO;
    if (uHasAOMap != 0)
        ao *= texture(uAOMap, vTexCoord).r;

    vec3 emissive = uEmissive;
    if (uHasEmissiveMap != 0)
        emissive *= pow(texture(uEmissiveMap, vTexCoord).rgb, vec3(2.2));

    vec3 geomN = normalize(vNormal);
    if (!gl_FrontFacing)
        geomN = -geomN;
    vec3 N = computeShadingNormal(geomN);

    if (uDebugView == 1)
    {
        FragColor = vec4(N * 0.5 + 0.5, 1.0);
        BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec3 V = normalize(viewPos - vWorldPos);
    float transmission = (uUseTransmission != 0 && uShadingMode == 0)
        ? clamp(uTransmission, 0.0, 1.0) * (1.0 - metallic) : 0.0;
    float ior = clamp(uIOR, 1.0, 3.0);
    float dielectricF0 = pow((ior - 1.0) / (ior + 1.0), 2.0);
    vec3 F0 = mix(vec3(transmission > 0.0 ? dielectricF0 : 0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    vec3 dirL = normalize(-directionalLight.direction);
    float dirShadow = calcDirectionalShadow(vWorldPos, geomN, dirL);
    vec3 dirRadiance = directionalLight.color * directionalLight.intensity * (1.0 - dirShadow);

    if (uShadingMode == 0)
        Lo += evalPBR(N, V, dirL, dirRadiance, albedo, metallic, clampedRoughness, F0, transmission);
    else
        Lo += evalToon(N, V, dirL, dirRadiance, albedo, clampedRoughness);

    for (int i = 0; i < numPointLights; ++i)
    {
        vec3 toLight = pointLights[i].position - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);
        float attenuation = 1.0 / (dist * dist + 1.0);
        float ptShadow = (pointLights[i].castsShadow != 0)
            ? calcPointShadow(i, vWorldPos, pointLights[i].position, geomN, L)
            : 0.0;
        vec3 radiance = pointLights[i].color * pointLights[i].intensity * attenuation * (1.0 - ptShadow);

        if (uShadingMode == 0)
            Lo += evalPBR(N, V, L, radiance, albedo, metallic, clampedRoughness, F0, transmission);
        else
            Lo += evalToon(N, V, L, radiance, albedo, clampedRoughness);
    }

    float screenAO = uUseScreenAO != 0 ? texture(uScreenAO, gl_FragCoord.xy / vec2(uViewportWidth,uViewportHeight)).r : 1.0;
    vec3 ambient = evalIBL(N, V, albedo, metallic, clampedRoughness, ao, screenAO, F0, transmission);
    vec3 color = ambient + Lo + emissive;

    if (transmission > 0.0)
    {
        vec3 ray = refract(-V, N, 1.0 / ior);
        float path = max(uThickness, 0.0) / max(abs(dot(ray, N)), 0.25);
        vec3 transmitted = sampleTransmission(N, V, ior, path, clampedRoughness);
        float spread = clamp(uDispersion, 0.0, 0.25);
        if (spread > 0.0)
        {
            transmitted.r = sampleTransmission(N, V, max(1.0, ior - spread), path, clampedRoughness).r;
            transmitted.b = sampleTransmission(N, V, min(3.0, ior + spread), path, clampedRoughness).b;
        }
        vec3 attenuation = pow(clamp(uAttenuationColor, vec3(0.001), vec3(1.0)),
                               vec3(path / max(uAttenuationDistance, 0.001)));
        vec3 F = fresnelSchlick(max(dot(N, V), 0.0), F0);
        color += transmitted * attenuation * (1.0 - F) * transmission;
        // Background already included in color; do not alpha blend it twice.
        alpha = texAlbedo.a;
    }
    else if (uTransmission > 0.0)
        alpha *= 1.0 - 0.72 * clamp(uTransmission, 0.0, 1.0);

    FragColor = vec4(color, alpha);

    float luminance = dot(color * alpha, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (luminance > uBloomThreshold)
        ? vec4(color * alpha, 1.0)
        : vec4(0.0, 0.0, 0.0, 1.0);
}
