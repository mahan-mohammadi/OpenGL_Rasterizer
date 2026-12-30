#version 330 core

layout(location = 0) in vec2 aCorner; // [-0.5, 0.5] quad corner

// Per-instance particle attributes (divisor = 1)
layout(location = 1) in vec4 aPosSize;   // xyz = world center, w = radius/size
layout(location = 2) in vec4 aColorLife; // rgb = color, a = alpha/life [0..1]
layout(location = 3) in vec2 aSeedKind;  // x = random seed, y = 0 smoke / 1 spark/glow

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uCamRight;
uniform vec3 uCamUp;

out vec2 vUV;
out vec4 vColorLife;
out vec2 vSeedKind;
out vec3 vWorldPos;

void main()
{
    vec3 center = aPosSize.xyz;
    float size = aPosSize.w;
    vec3 worldPos = center + (uCamRight * aCorner.x + uCamUp * aCorner.y) * size;

    vUV = aCorner * 2.0; // [-1, 1]
    vColorLife = aColorLife;
    vSeedKind = aSeedKind;
    vWorldPos = worldPos;

    gl_Position = uProjection * uView * vec4(worldPos, 1.0);
}
