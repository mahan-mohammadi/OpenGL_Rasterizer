#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec3 aTangent;
layout(location = 4) in vec3 aBitangent;

uniform mat4 uModel;
uniform mat3 uNormalMatrix;
uniform mat4 uView;
uniform mat4 uProjection;
uniform int uCaptureClip;
uniform vec4 uClipPlane; // xyz = normal, w = -dot(normal, point)

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
out vec3 vTangent;
out vec3 vBitangent;
out float vViewDepth;

void main()
{
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    vec4 viewPos4 = uView * worldPos;

    vWorldPos = worldPos.xyz;
    vNormal = uNormalMatrix * aNormal;
    vTexCoord = aTexCoord;
    vTangent = uNormalMatrix * aTangent;
    vBitangent = uNormalMatrix * aBitangent;
    vViewDepth = -viewPos4.z;

    // Arbitrary hardware clip plane for generalized planar reflections.
    gl_ClipDistance[0] = (uCaptureClip != 0) ? (dot(uClipPlane.xyz, worldPos.xyz) + uClipPlane.w + 0.002) : 1.0;
    gl_Position = uProjection * viewPos4;
}
