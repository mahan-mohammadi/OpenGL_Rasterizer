#version 330 core

out vec4 FragColor;
in vec2 vTexCoord;

uniform sampler2D uSceneTexture;
uniform sampler2D uBloomTexture;
uniform sampler2D uBrightTexture;
uniform sampler2DArray uShadowMap;
uniform float uExposure;
uniform int uEnableBloom;
uniform float uBloomStrength;
uniform int uBloomPyramid;
uniform float uBloomNormalization;
uniform int uEnablePosterize;
uniform float uPosterizeLevels;
uniform int uDebugView;
uniform sampler2D uAOTexture;
uniform int uHasAOTexture;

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
    if (uDebugView == 5) {
        FragColor = vec4(vec3(uHasAOTexture != 0 ? texture(uAOTexture,vTexCoord).r : 1.0),1.0);
        return;
    }
    if (uDebugView == 1)
    {
        // Normal visualization (already encoded in [0, 1])
        FragColor = vec4(texture(uSceneTexture, vTexCoord).rgb, 1.0);
        return;
    }

    if (uDebugView == 2)
    {
        // Cascaded shadow map depth inspection (cascades 0 | 1 | 2 side by side)
        int cascade = clamp(int(floor(vTexCoord.x * 3.0)), 0, 2);
        vec2 subUv = vec2(fract(vTexCoord.x * 3.0), vTexCoord.y);
        float depth = texture(uShadowMap, vec3(subUv, float(cascade))).r;
        FragColor = vec4(vec3(depth), 1.0);
        return;
    }

    if (uDebugView == 3)
    {
        // HDR color buffer inspection (exposed without bloom, ACES, or posterize)
        vec3 hdrRaw = texture(uSceneTexture, vTexCoord).rgb * uExposure;
        vec3 display = pow(clamp(hdrRaw, 0.0, 1.0), vec3(1.0 / 2.2));
        FragColor = vec4(display, 1.0);
        return;
    }

    if (uDebugView == 4)
    {
        // Bloom bright-pass buffer inspection
        vec3 bright = texture(uBrightTexture, vTexCoord).rgb;
        vec3 display = pow(clamp(bright, 0.0, 1.0), vec3(1.0 / 2.2));
        FragColor = vec4(display, 1.0);
        return;
    }

    vec3 hdrColor = texture(uSceneTexture, vTexCoord).rgb;

    if (uEnableBloom != 0)
    {
        vec3 bloomColor = texture(uBloomTexture, vTexCoord).rgb;
        if (uBloomPyramid != 0)
            hdrColor += bloomColor * (uBloomStrength * uBloomNormalization);
        else
            hdrColor = mix(hdrColor, bloomColor, uBloomStrength);
    }

    vec3 mapped = acesToneMap(hdrColor * uExposure);
    mapped = pow(mapped, vec3(1.0 / 2.2));

    if (uEnablePosterize != 0)
        mapped = floor(mapped * uPosterizeLevels + 0.5) / uPosterizeLevels;

    FragColor = vec4(mapped, 1.0);
}
