

#version 330 core

#define MAX_POINT_LIGHTS 4

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;
in vec4 FragPosLightSpace;

in vec3 Tangent;
in vec3 Bitangent;

out vec4 FragColor;

struct DirectionalLight
{
    vec3 direction;
    vec3 color;

    float ambientIntensity;
    float diffuseIntensity;
    float specularIntensity;
};

struct PointLight
{
    vec3 position;
    vec3 color;
    float intensity;

    float constant;
    float linear;
    float quadratic;
};

uniform DirectionalLight directionalLight;
uniform PointLight pointLights[MAX_POINT_LIGHTS];
uniform int numPointLights;

uniform vec3 viewPos;
uniform vec3 materialColor;
uniform vec3 materialSpecular;
uniform float materialShininess;

uniform int hasTexture;
uniform int hasNormalMap;

uniform sampler2D texture_diffuse1;
uniform sampler2D texture_normal1;
uniform sampler2D shadowMap;

float calculateShadow(
    vec4 lightSpacePosition,
    vec3 normal,
    vec3 lightDirection
)
{
    vec3 projected = lightSpacePosition.xyz / lightSpacePosition.w;
    projected = projected * 0.5 + 0.5;

    if (projected.z > 1.0 ||
        projected.x < 0.0 || projected.x > 1.0 ||
        projected.y < 0.0 || projected.y > 1.0)
    {
        return 0.0;
    }

    float currentDepth = projected.z;

    float bias = max(
        0.0025 * (1.0 - dot(normal, lightDirection)),
        0.0005
    );

    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
    float shadow = 0.0;

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float depth = texture(
                shadowMap,
                projected.xy + vec2(x, y) * texelSize
            ).r;

            shadow += currentDepth - bias > depth ? 1.0 : 0.0;
        }
    }

    return shadow / 9.0;
}

vec3 calculateDirectionalLight(
    vec3 normal,
    vec3 viewDirection,
    vec3 albedo,
    float shadow
)
{
    vec3 lightDirection = normalize(-directionalLight.direction);

    float diffuseFactor = max(dot(normal, lightDirection), 0.0);

    vec3 halfwayDirection = normalize(lightDirection + viewDirection);

    float specularFactor = pow(
        max(dot(normal, halfwayDirection), 0.0),
        materialShininess
    );

    vec3 ambient =
        directionalLight.color *
        directionalLight.ambientIntensity *
        albedo;

    vec3 diffuse =
        directionalLight.color *
        directionalLight.diffuseIntensity *
        diffuseFactor *
        albedo;

    vec3 specular =
        directionalLight.color *
        directionalLight.specularIntensity *
        specularFactor *
        materialSpecular;

    return ambient + (1.0 - shadow) * (diffuse + specular);
}

vec3 calculatePointLight(
    PointLight light,
    vec3 normal,
    vec3 viewDirection,
    vec3 albedo
)
{
    vec3 toLight = light.position - FragPos;
    float distanceToLight = length(toLight);
    vec3 lightDirection = normalize(toLight);

    float diffuseFactor = max(dot(normal, lightDirection), 0.0);

    vec3 halfwayDirection = normalize(lightDirection + viewDirection);

    float specularFactor = pow(
        max(dot(normal, halfwayDirection), 0.0),
        materialShininess
    );

    float attenuation = 1.0 / (
        light.constant +
        light.linear * distanceToLight +
        light.quadratic * distanceToLight * distanceToLight
    );

    vec3 diffuse =
        light.color *
        light.intensity *
        diffuseFactor *
        albedo;

    vec3 specular =
        light.color *
        light.intensity *
        specularFactor *
        materialSpecular *
        0.25;

    return (diffuse + specular) * attenuation;
}

// ACES filmic tone mapping.
vec3 toneMapACES(vec3 color)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;

    return clamp(
        (color * (a * color + b)) /
        (color * (c * color + d) + e),
        0.0,
        1.0
    );
}

void main()
{
    vec3 albedo = materialColor;

    if (hasTexture == 1)
    {
        albedo *= texture(texture_diffuse1, TexCoords).rgb;
    }

    vec3 normal = normalize(Normal);

    if (hasNormalMap == 1)
    {
        vec3 tangentNormal =
            texture(texture_normal1, TexCoords).rgb * 2.0 - 1.0;

        mat3 TBN = mat3(
            normalize(Tangent),
            normalize(Bitangent),
            normalize(Normal)
        );

        normal = normalize(TBN * tangentNormal);
    }

    vec3 viewDirection = normalize(viewPos - FragPos);

    vec3 lightDirection = normalize(-directionalLight.direction);

    float shadow = calculateShadow(
        FragPosLightSpace,
        normal,
        lightDirection
    );

    vec3 result = calculateDirectionalLight(
        normal,
        viewDirection,
        albedo,
        shadow
    );

    for (int i = 0; i < numPointLights; ++i)
    {
        result += calculatePointLight(
            pointLights[i],
            normal,
            viewDirection,
            albedo
        );
    }

    result = toneMapACES(result);
    result = pow(result, vec3(1.0 / 2.2));

    FragColor = vec4(result, 1.0);
}
