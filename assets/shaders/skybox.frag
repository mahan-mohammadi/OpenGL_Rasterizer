#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vTexCoords;

uniform samplerCube uEnvironmentMap;
uniform float uIntensity;

void main()
{
    vec3 envColor = textureLod(uEnvironmentMap, normalize(vTexCoords), 0.0).rgb * uIntensity;
    FragColor = vec4(envColor, 1.0);
    BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
}
