#version 330 core
layout(location=2) in vec2 aUV;
out vec2 vMaskUV;

layout (location = 0) in vec3 aPosition;

uniform mat4 uModel;
uniform mat4 uLightSpace;

out vec3 vWorldPos;

void main() {
    vMaskUV = aUV;
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vWorldPos = worldPos.xyz;
    gl_Position = uLightSpace * worldPos;
}
