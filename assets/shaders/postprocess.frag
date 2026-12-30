#version 330 core

out vec4 FragColor;
in vec2 vTexCoord;

uniform sampler2D uSceneTexture;
uniform sampler2D uBloomTexture;
uniform sampler2D uBrightTexture;
uniform sampler2DArray uShadowMap;
uniform sampler2D uAOTexture;
uniform sampler2D uGodRaysTexture;
uniform sampler2D uAnamorphicTexture;
uniform sampler2D uMotionBloomTexture;

uniform float uExposure;
uniform int uToneMapMode; // 0 = ACES, 1 = AgX
uniform int uEnableBloom;
uniform float uBloomStrength;
uniform int uBloomPyramid;
uniform float uBloomNormalization;
uniform int uEnableGodRays;
uniform float uGodRayIntensity;
uniform int uEnableAnamorphic;
uniform float uAnamorphicStrength;
uniform int uEnableMotionBloom;
uniform float uMotionBloomStrength;
uniform int uColorGradePreset; // 0 Neutral, 1 TealOrange, 2 MoodyFilm, 3 GoldenHour
uniform float uContrast;
uniform float uSaturation;
uniform float uColorTemp;
uniform float uVignette;
uniform int uEnablePosterize;
uniform float uPosterizeLevels;
uniform int uDebugView;
uniform int uHasAOTexture;

vec3 acesToneMap(vec3 x)
{
    // Subtle ACES RRT+ODT input exposure calibration for crisp outdoor daylight micro-contrast.
    x = max(x * 0.92, vec3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    vec3 mapped = clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
    // Gentle toe anchor keeps contact shadows dense without crushing midtones.
    return pow(mapped, vec3(1.03));
}

// AgX approximation (Troy Sobotka / Blender 4.0 style punchy curve).
vec3 agxDefaultContrastApprox(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5     * x4 * x2
           - 40.14    * x4 * x
           + 31.96    * x4
           - 6.868    * x2 * x
           + 0.4298   * x2
           + 0.1191   * x
           - 0.00232;
}

vec3 agxToneMap(vec3 color)
{
    const mat3 agxIn = mat3(
        0.842479062253094, 0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772, 0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104
    );
    const mat3 agxOut = mat3(
        1.19687900512017, -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433, 1.15107367264116
    );
    color = max(color, vec3(1e-6));
    color = agxIn * color;
    color = clamp(log2(color), -12.47393, 4.026069);
    color = (color - (-12.47393)) / (4.026069 - (-12.47393));
    color = agxDefaultContrastApprox(color);
    // Punchy look
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = pow(max(color, vec3(0.0)), vec3(1.12));
    color = mix(vec3(lum), color, 1.15);
    color = agxOut * color;
    return clamp(pow(max(color, vec3(0.0)), vec3(2.2)), 0.0, 1.0);
}

vec3 linearToSRGB(vec3 c)
{
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

vec3 applyWhiteBalance(vec3 c)
{
    vec3 warm = vec3(1.0 + 0.12 * uColorTemp, 1.0 + 0.02 * uColorTemp, 1.0 - 0.14 * uColorTemp);
    return max(c * clamp(warm, 0.5, 1.5), vec3(0.0));
}

vec3 applyColorGrading(vec3 c)
{
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));

    // Preset lift/gamma/gain looks (applied post-tonemap in display-linear space).
    if (uColorGradePreset == 0) // Neutral Architectural Daylight
    {
        // Subtle cool-shadow / warm-highlight separation matching physical sun-to-sky contrast.
        vec3 shadowTint = vec3(0.95, 0.98, 1.04);
        vec3 highlightTint = vec3(1.03, 1.00, 0.95);
        c *= mix(shadowTint, highlightTint, smoothstep(0.12, 0.75, luma));

        // Tame synthetic oversaturated greens while keeping natural spruce/olive hues intact.
        float greenExcess = max(c.g - max(c.r, c.b), 0.0);
        if (greenExcess > 0.0)
        {
            float gDesat = clamp(greenExcess * 1.65, 0.0, 0.42);
            c = mix(c, vec3(luma), gDesat);
        }
    }
    else if (uColorGradePreset == 1) // Teal & Orange
    {
        vec3 shadowTint = vec3(0.90, 1.02, 1.12);
        vec3 highlightTint = vec3(1.12, 1.01, 0.88);
        c *= mix(shadowTint, highlightTint, smoothstep(0.15, 0.80, luma));
        c = mix(vec3(luma), c, 1.12);
    }
    else if (uColorGradePreset == 2) // Moody Film
    {
        c = c * 0.94 + vec3(0.015, 0.02, 0.03);
        c = mix(vec3(luma), c, 0.82);
        c = pow(max(c, vec3(0.0)), vec3(1.08));
    }
    else if (uColorGradePreset == 3) // Golden Hour
    {
        vec3 shadowTint = vec3(0.95, 0.90, 1.04);
        vec3 highlightTint = vec3(1.12, 1.02, 0.84);
        c *= mix(shadowTint, highlightTint, smoothstep(0.1, 0.75, luma));
        c = mix(vec3(luma), c, 1.08);
    }

    // Contrast & saturation controls in display-linear space (pivot 0.18 mid-grey).
    float contrast = (uContrast > 0.0) ? uContrast : 1.0;
    float sat = (uSaturation > 0.0) ? uSaturation : 1.0;
    c = (c - 0.18) * contrast + 0.18;
    c = clamp(c, 0.0, 1.0);
    luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = clamp(mix(vec3(luma), c, sat), 0.0, 1.0);

    // Subtle photographic vignette.
    if (uVignette > 0.0)
    {
        vec2 p = vTexCoord * 2.0 - 1.0;
        float vig = 1.0 - dot(p, p) * uVignette * 0.35;
        c *= clamp(vig, 0.0, 1.0);
    }
    return c;
}

void main()
{
    if (uDebugView == 5)
    {
        FragColor = vec4(vec3(uHasAOTexture != 0 ? texture(uAOTexture, vTexCoord).r : 1.0), 1.0);
        return;
    }
    if (uDebugView == 1)
    {
        FragColor = vec4(texture(uSceneTexture, vTexCoord).rgb, 1.0);
        return;
    }
    if (uDebugView == 2)
    {
        int cascade = clamp(int(floor(vTexCoord.x * 3.0)), 0, 2);
        vec2 subUv = vec2(fract(vTexCoord.x * 3.0), vTexCoord.y);
        float depth = texture(uShadowMap, vec3(subUv, float(cascade))).r;
        FragColor = vec4(vec3(depth), 1.0);
        return;
    }
    if (uDebugView == 3)
    {
        vec3 hdrRaw = texture(uSceneTexture, vTexCoord).rgb * uExposure;
        FragColor = vec4(linearToSRGB(hdrRaw), 1.0);
        return;
    }
    if (uDebugView == 4)
    {
        vec3 bright = texture(uBrightTexture, vTexCoord).rgb;
        FragColor = vec4(linearToSRGB(bright), 1.0);
        return;
    }

    vec3 hdrColor = texture(uSceneTexture, vTexCoord).rgb;

    if (uEnableBloom != 0)
    {
        vec3 bloomColor = texture(uBloomTexture, vTexCoord).rgb;
        if (uBloomPyramid != 0)
            hdrColor += bloomColor * (uBloomStrength * uBloomNormalization);
        else
            hdrColor += bloomColor * uBloomStrength;
    }

    if (uEnableGodRays != 0)
        hdrColor += texture(uGodRaysTexture, vTexCoord).rgb * uGodRayIntensity;

    if (uEnableAnamorphic != 0)
        hdrColor += texture(uAnamorphicTexture, vTexCoord).rgb * uAnamorphicStrength;

    if (uEnableMotionBloom != 0)
        hdrColor += texture(uMotionBloomTexture, vTexCoord).rgb * uMotionBloomStrength;

    hdrColor = applyWhiteBalance(hdrColor * uExposure);
    vec3 mapped = (uToneMapMode == 1) ? agxToneMap(hdrColor) : acesToneMap(hdrColor);
    mapped = applyColorGrading(mapped);
    mapped = linearToSRGB(mapped);

    if (uEnablePosterize != 0)
        mapped = floor(mapped * uPosterizeLevels + 0.5) / uPosterizeLevels;

    FragColor = vec4(mapped, 1.0);
}
