#version 330 core
in vec2 vMaskUV;
uniform float uAlphaCutoff;
uniform int uHasAlbedoMap;
uniform sampler2D uAlbedoMap;

void main() {
    if (uAlphaCutoff >= 0.0 && (uHasAlbedoMap != 0 ? texture(uAlbedoMap, vMaskUV).a : 1.0) < uAlphaCutoff) discard;

}
