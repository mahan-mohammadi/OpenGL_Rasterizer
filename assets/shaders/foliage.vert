#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

// Per-instance attributes (divisor = 1)
layout(location = 5) in vec4 aInstCol0;
layout(location = 6) in vec4 aInstCol1;
layout(location = 7) in vec4 aInstCol2;
layout(location = 8) in vec4 aInstCol3;
layout(location = 9) in vec4 aInstColorWind; // rgb = tint, a = phase

uniform mat4 uView;
uniform mat4 uProjection;
uniform float uTime;
uniform float uWindStrength;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec3 vTint;
out vec2 vTexCoord;
out vec3 vLocalPos;
out float vHeightMask;

void main()
{
    mat4 model = mat4(aInstCol0, aInstCol1, aInstCol2, aInstCol3);
    float heightMask = clamp(aPos.y, 0.0, 1.0);
    float radial = length(aPos.xz);
    float phase = aInstColorWind.a;
    bool isTrunk = (aTexCoord.x < -0.5);

    // Organic wind sway: strongest at outer branch tips and grass blades, rigid trunk.
    vec3 localPos = aPos;
    if (!isTrunk)
    {
        float sway = sin(uTime * 1.7 + phase * 6.2831 + aInstCol3.x * 0.23 + aInstCol3.z * 0.17)
                   + 0.38 * cos(uTime * 2.9 + phase * 11.0 + radial * 3.0);
        float swayAmp = heightMask * heightMask * (0.45 + radial * 1.6) * uWindStrength;
        localPos.x += sway * swayAmp * 0.14;
        localPos.z += sway * swayAmp * 0.08;
    }

    vec4 wp = model * vec4(localPos, 1.0);
    mat3 normMat = mat3(aInstCol0.xyz, aInstCol1.xyz, aInstCol2.xyz);

    vWorldPos = wp.xyz;
    vWorldNormal = normalize(normMat * aNormal);
    vTint = aInstColorWind.rgb;
    vTexCoord = aTexCoord;
    vLocalPos = aPos;
    vHeightMask = heightMask;

    gl_Position = uProjection * uView * wp;
}
