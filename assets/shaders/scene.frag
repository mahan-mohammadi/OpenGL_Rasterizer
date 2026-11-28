#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec3 vTangent;
in vec3 vBitangent;
in vec4 vLightSpacePos;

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
uniform vec3 uEmissive;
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
uniform sampler2D shadowMap;

uniform samplerCube uIrradianceMap;
uniform samplerCube uPrefilterMap;
uniform sampler2D uBrdfLUT;

uniform DirLight directionalLight;
uniform int numPointLights;
uniform PointLight pointLights[4];

const float PI = 3.14159265359;
const float MAX_REFLECTION_LOD = 4.0;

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

float calcShadow(vec4 lightSpacePos, vec3 N, vec3 L)
{
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0)
        return 0.0;

    float bias = max(0.009 * (1.0 - dot(N, L)), 0.002);
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (projCoords.z - bias) > pcfDepth ? 1.0 : 0.0;
        }
    }

    return shadow / 9.0;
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
    vec3 F0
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
    return (kD * albedo / PI + specular) * radiance * NdotL;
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

vec3 evalIBL(vec3 N, vec3 V, vec3 albedo, float metallic, float roughness, float ao, vec3 F0)
{
    vec3 irradiance = texture(uIrradianceMap, N).rgb;

    if (uShadingMode != 0)
        return irradiance * albedo * ao * uIBLIntensity;

    float NdotV = max(dot(N, V), 0.0);
    vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kS = F;
    vec3 kD = (1.0 - kS) * (1.0 - metallic);

    vec3 diffuse = irradiance * albedo;

    vec3 R = reflect(-V, N);
    vec3 prefilteredColor = textureLod(uPrefilterMap, R, roughness * MAX_REFLECTION_LOD).rgb;
    vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
    vec3 specular = prefilteredColor * (F * brdf.x + brdf.y);

    return (kD * diffuse + specular) * ao * uIBLIntensity;
}

void main()
{
    vec3 albedo = (uHasAlbedoMap != 0)
        ? pow(texture(uAlbedoMap, vTexCoord).rgb, vec3(2.2)) * uAlbedo
        : uAlbedo;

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
    vec3 N = computeShadingNormal(geomN);

    if (uDebugView == 1)
    {
        FragColor = vec4(N * 0.5 + 0.5, 1.0);
        BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec3 V = normalize(viewPos - vWorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    vec3 dirL = normalize(-directionalLight.direction);
    float shadow = calcShadow(vLightSpacePos, geomN, dirL);
    vec3 dirRadiance = directionalLight.color * directionalLight.intensity * (1.0 - shadow);

    if (uShadingMode == 0)
        Lo += evalPBR(N, V, dirL, dirRadiance, albedo, metallic, clampedRoughness, F0);
    else
        Lo += evalToon(N, V, dirL, dirRadiance, albedo, clampedRoughness);

    for (int i = 0; i < numPointLights; ++i)
    {
        vec3 toLight = pointLights[i].position - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);
        float attenuation = 1.0 / (dist * dist + 1.0);
        vec3 radiance = pointLights[i].color * pointLights[i].intensity * attenuation;

        if (uShadingMode == 0)
            Lo += evalPBR(N, V, L, radiance, albedo, metallic, clampedRoughness, F0);
        else
            Lo += evalToon(N, V, L, radiance, albedo, clampedRoughness);
    }

    vec3 ambient = evalIBL(N, V, albedo, metallic, clampedRoughness, ao, F0);
    vec3 color = ambient + Lo + emissive;

    FragColor = vec4(color, 1.0);

    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (luminance > uBloomThreshold)
        ? vec4(color, 1.0)
        : vec4(0.0, 0.0, 0.0, 1.0);
}
