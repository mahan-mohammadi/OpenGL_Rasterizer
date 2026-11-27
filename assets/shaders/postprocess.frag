#version 330 core

out vec4 FragColor;
in vec2 vTexCoord;

uniform sampler2D uSceneTexture;
uniform sampler2D uBloomTexture;
uniform float uExposure;
uniform int uEnableBloom;
uniform float uBloomStrength;
uniform int uEnablePosterize;
uniform float uPosterizeLevels;

vec3 acesToneMap(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec3 hdrColor = texture(uSceneTexture, vTexCoord).rgb;

    if (uEnableBloom != 0)
    {
        vec3 bloomColor = texture(uBloomTexture, vTexCoord).rgb;
        hdrColor = mix(hdrColor, bloomColor, uBloomStrength);
    }
vec3 mapped = acesToneMap(hdrColor * uExposure);
    mapped = pow(mapped, vec3(1.0 / 2.2));

    if (uEnablePosterize != 0)
        mapped = floor(mapped * uPosterizeLevels + 0.5) / uPosterizeLevels;

    FragColor = vec4(mapped, 1.0);
}
