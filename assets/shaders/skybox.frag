#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vTexCoords;

uniform samplerCube uEnvironmentMap;
uniform float uIntensity;
uniform int uEnableAtmosphere;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uRayleighScale;
uniform float uMieScale;
uniform int uEnableClouds;
uniform float uCloudCoverage;
uniform float uCloudDensity;
uniform int uCloudSteps;
uniform float uTime;
uniform float uBloomThreshold;

#include "include/atmosphere.glsl"

vec4 raymarchClouds(vec3 dir, vec3 sunDir, vec3 sunColor, vec3 skyAmbient)
{
    if (dir.y <= 0.03 || uEnableClouds == 0 || uCloudCoverage <= 0.01 || uCloudDensity <= 0.01)
        return vec4(0.0, 0.0, 0.0, 1.0);

    float baseH = 55.0;
    float topH = 95.0;
    float t0 = baseH / dir.y;
    float t1 = topH / dir.y;
    if (t0 > 1800.0) return vec4(0.0, 0.0, 0.0, 1.0);
    t1 = min(t1, t0 + 180.0);

    int steps = clamp(uCloudSteps, 4, 64);
    float dt = (t1 - t0) / float(steps);
    float cosTheta = dot(dir, sunDir);
    float hg = mix(miePhaseHG(cosTheta, 0.72), miePhaseHG(cosTheta, -0.35), 0.25);

    vec3 accumLight = vec3(0.0);
    float transmittance = 1.0;

    for (int i = 0; i < 64; ++i)
    {
        if (i >= steps || transmittance < 0.03) break;
        float t = t0 + (float(i) + 0.5) * dt;
        vec3 p = dir * t;
        float d = sampleCloudDensity(p, uTime, uCloudCoverage, uCloudDensity);
        if (d > 0.002)
        {
            // Light march toward sun for self-shadowing & silver lining.
            float lightOptical = 0.0;
            for (int j = 0; j < 4; ++j)
            {
                vec3 lp = p + sunDir * (float(j + 1) * 7.5);
                lightOptical += sampleCloudDensity(lp, uTime, uCloudCoverage, uCloudDensity) * 0.65;
            }
            float beer = exp(-lightOptical * 1.45);
            float powder = 1.0 - exp(-d * 2.5);
            float lightEnergy = beer * mix(0.45, 1.0, powder) * (0.45 + hg * 2.8);

            float heightGrad = clamp((p.y - baseH) / (topH - baseH), 0.0, 1.0);
            vec3 scatter = sunColor * lightEnergy * 2.2 + skyAmbient * mix(0.42, 0.95, heightGrad);

            float stepTrans = exp(-d * dt * 0.048);
            accumLight += transmittance * scatter * (1.0 - stepTrans);
            transmittance *= stepTrans;
        }
    }

    // Horizon & distance fade so distant clouds melt seamlessly into atmospheric haze.
    float horizonFade = smoothstep(0.04, 0.26, dir.y);
    float distFade = 1.0 - smoothstep(260.0, 680.0, t0);
    float fade = horizonFade * distFade;
    float alpha = (1.0 - transmittance) * fade;
    return vec4(accumLight * fade, 1.0 - alpha);
}

void main()
{
    vec3 dir = normalize(vTexCoords);
    vec3 sunDir = normalize(-uSunDirection);
    vec3 envColor;

    if (uEnableAtmosphere != 0)
    {
        envColor = evalAtmosphericSky(dir, sunDir, uSunColor, uRayleighScale, uMieScale) * uIntensity;
        if (uEnableClouds != 0)
        {
            vec3 skyAmb = evalAtmosphericSky(vec3(0.0, 0.85, 0.0), sunDir, uSunColor, uRayleighScale, uMieScale) * 0.65 * uIntensity;
            vec4 clouds = raymarchClouds(dir, sunDir, uSunColor * uIntensity * 1.35, skyAmb);
            envColor = envColor * clouds.a + clouds.rgb;
        }
    }
    else
    {
        envColor = textureLod(uEnvironmentMap, dir, 0.0).rgb * uIntensity;
    }

    FragColor = vec4(envColor, 1.0);
    float lum = dot(envColor, vec3(0.2126, 0.7152, 0.0722));
    float thr = (uBloomThreshold > 0.0) ? uBloomThreshold : 1.0;
    BrightColor = (lum > thr * 1.6) ? vec4(min(envColor, vec3(6.0)), 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}
