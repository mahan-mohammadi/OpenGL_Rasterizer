#version 330 core

in vec3 vWorldPos;

uniform vec3 uLightPos;
uniform float uFarPlane;

void main()
{
    float lightDistance = length(vWorldPos - uLightPos);
    gl_FragDepth = clamp(lightDistance / max(uFarPlane, 0.001), 0.0, 1.0);
}
