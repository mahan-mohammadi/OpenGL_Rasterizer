#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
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

uniform vec3 uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uAO;
uniform vec3 uRimColor;
uniform float uRimStrength;

uniform int uHasAlbedoMap;
uniform sampler2D uAlbedoMap;
uniform sampler2D shadowMap;

uniform DirLight directionalLight;
uniform int numPointLights;
uniform PointLight pointLights[4];

const float PI = 3.14159265359;

float calcShadow(vec4 lightSpacePos, vec3 N, vec3 L)
{
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0)
        return 0.0;

    float bias = max(0.005 * (1.0 - dot(N, L)), 0.0005);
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

vec3 evalToon(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo)
{
    float NdotL = max(dot(N, L), 0.0);
    float bands = max(float(uToonBands), 1.0);
    float quantized = floor(NdotL * bands) / bands;
    quantized = mix(0.15, 1.0, quantized);

    vec3 H = normalize(V + L);
    float spec = pow(max(dot(N, H), 0.0), 32.0);
    float specBand = step(0.5, spec) * (1.0 - uRoughness) * 0.4;

    float rim = 1.0 - max(dot(N, V), 0.0);
    float rimBand = smoothstep(0.6, 0.65, rim) * uRimStrength * NdotL;

    return (albedo * quantized + vec3(specBand) + uRimColor * rimBand) * radiance;
}

void main()
{
    vec3 albedo = (uHasAlbedoMap != 0)
        ? pow(texture(uAlbedoMap, vTexCoord).rgb, vec3(2.2)) * uAlbedo
        : uAlbedo;

    vec3 N = normalize(vNormal);
    vec3 V = normalize(viewPos - vWorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, uMetallic);
    float clampedRoughness = clamp(uRoughness, 0.04, 1.0);

    vec3 Lo = vec3(0.0);

    vec3 dirL = normalize(-directionalLight.direction);
    float shadow = calcShadow(vLightSpacePos, N, dirL);
    vec3 dirRadiance = directionalLight.color * directionalLight.intensity * (1.0 - shadow);

    if (uShadingMode == 0)
        Lo += evalPBR(N, V, dirL, dirRadiance, albedo, uMetallic, clampedRoughness, F0);
    else
        Lo += evalToon(N, V, dirL, dirRadiance, albedo);

    for (int i = 0; i < numPointLights; ++i)
    {
        vec3 toLight = pointLights[i].position - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);
        float attenuation = 1.0 / (dist * dist + 1.0);
        vec3 radiance = pointLights[i].color * pointLights[i].intensity * attenuation;

        if (uShadingMode == 0)
            Lo += evalPBR(N, V, L, radiance, albedo, uMetallic, clampedRoughness, F0);
        else
            Lo += evalToon(N, V, L, radiance, albedo);
    }

    vec3 ambient = vec3(0.03) * albedo * uAO;
    vec3 color = ambient + Lo;

    FragColor = vec4(color, 1.0);

    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    BrightColor = (luminance > uBloomThreshold)
        ? vec4(color, 1.0)
        : vec4(0.0, 0.0, 0.0, 1.0);
}
