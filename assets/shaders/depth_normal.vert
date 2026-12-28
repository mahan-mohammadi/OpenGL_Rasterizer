#version 330 core
layout(location=2) in vec2 aUV;
out vec2 vMaskUV;
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
uniform mat4 uModel, uView, uProjection;
uniform mat3 uNormalMatrix;
out vec3 vNormal;
out float vDepth;
void main() {
    vMaskUV = aUV;
    vec4 p = uView * uModel * vec4(aPos,1);
    vNormal = mat3(uView) * uNormalMatrix * aNormal;
    vDepth = -p.z;
    gl_Position = uProjection * p;
}
