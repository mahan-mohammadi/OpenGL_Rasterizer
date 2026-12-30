#version 330 core

out vec4 FragColor;
in vec3 vWorldPos;

uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uRayleighScale;
uniform float uMieScale;

#include "include/atmosphere.glsl"

void main()
{
    vec3 dir = normalize(vWorldPos);
    vec3 sunDir = normalize(-uSunDirection);
    float rScale = (uRayleighScale > 0.0) ? uRayleighScale : 1.0;
    float mScale = (uMieScale >= 0.0) ? uMieScale : 1.0;
    vec3 envColor = evalAtmosphericSky(dir, sunDir, uSunColor, rScale, mScale);
    FragColor = vec4(envColor, 1.0);
}
