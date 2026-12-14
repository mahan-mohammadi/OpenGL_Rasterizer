#version 330 core
in vec2 vMaskUV;
uniform float uAlphaCutoff;
uniform int uHasAlbedoMap;
uniform sampler2D uAlbedoMap;

in vec3 vWorldPos;

uniform vec3 uLightPos;
uniform float uFarPlane;

void main() {
    if (uAlphaCutoff >= 0.0 && (uHasAlbedoMap != 0 ? texture(uAlbedoMap, vMaskUV).a : 1.0) < uAlphaCutoff) discard;

    float lightDistance = length(vWorldPos - uLightPos);
    gl_FragDepth = clamp(lightDistance / max(uFarPlane, 0.001), 0.0, 1.0);
}
