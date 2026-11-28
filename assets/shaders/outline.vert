#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;

uniform mat4 uModel;
uniform mat3 uNormalMatrix;
uniform mat4 uView;
uniform mat4 uProjection;
uniform float uOutlineWidth;

void main()
{
    vec4 clipPos = uProjection * uView * uModel * vec4(aPos, 1.0);
    vec3 worldNormal = uNormalMatrix * aNormal;
    float len = length(worldNormal);
    vec3 safeNormal = (len > 0.0001) ? (worldNormal / len) : vec3(0.0);
    vec3 clipNormal = mat3(uProjection) * (mat3(uView) * safeNormal);
    vec2 xy = clipNormal.xy;
    float xyLen = length(xy);
    vec2 offset = (xyLen > 0.0001) ? (xy / xyLen) * uOutlineWidth * clipPos.w : vec2(0.0);
    clipPos.xy += offset;
    gl_Position = clipPos;
}
