#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

// Per-instance attributes (divisor = 1)
layout(location = 5) in vec4 aInstCol0;
layout(location = 6) in vec4 aInstCol1;
layout(location = 7) in vec4 aInstCol2;
layout(location = 8) in vec4 aInstCol3;
layout(location = 9) in vec4 aInstColorSeed; // rgb = facade tint, a = seed

uniform mat4 uView;
uniform mat4 uProjection;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec3 vLocalPos;
out vec3 vLocalNormal;
out vec3 vScale;
out vec3 vFacadeTint;
out float vSeed;
out float vBaseY;

void main()
{
    mat4 model = mat4(aInstCol0, aInstCol1, aInstCol2, aInstCol3);
    vec3 scale = vec3(length(aInstCol0.xyz), length(aInstCol1.xyz), length(aInstCol2.xyz));
    vec4 wp = model * vec4(aPos, 1.0);

    mat3 normMat = mat3(
        aInstCol0.xyz / max(scale.x, 1e-4),
        aInstCol1.xyz / max(scale.y, 1e-4),
        aInstCol2.xyz / max(scale.z, 1e-4)
    );

    vWorldPos = wp.xyz;
    vWorldNormal = normalize(normMat * aNormal);
    vLocalPos = aPos * scale;
    vLocalNormal = normalize(aNormal);
    vScale = scale;
    vFacadeTint = aInstColorSeed.rgb;
    vSeed = aInstColorSeed.a;
    vBaseY = aInstCol3.y - scale.y * 0.5;

    gl_Position = uProjection * uView * wp;
}
