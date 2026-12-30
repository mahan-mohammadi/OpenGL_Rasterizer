#pragma once

// Cascaded shadow maps with cross-cascade blending, directional PCSS,
// point-light cubemap PCF, and screen-space contact shadows.

const int NUM_CASCADES = 3;

const vec3 sampleOffsetDirections[20] = vec3[](
    vec3( 1,  1,  1), vec3( 1, -1,  1), vec3(-1, -1,  1), vec3(-1,  1,  1),
    vec3( 1,  1, -1), vec3( 1, -1, -1), vec3(-1, -1, -1), vec3(-1,  1, -1),
    vec3( 1,  1,  0), vec3( 1, -1,  0), vec3(-1, -1,  0), vec3(-1,  1,  0),
    vec3( 1,  0,  1), vec3(-1,  0,  1), vec3( 1,  0, -1), vec3(-1,  0, -1),
    vec3( 0,  1,  1), vec3( 0, -1,  1), vec3( 0, -1, -1), vec3( 0,  1, -1)
);

const vec2 shadowDisk[16] = vec2[16](
    vec2(0.0,0.0), vec2(-0.326,-0.406), vec2(-0.840,-0.074),
    vec2(-0.696,0.457), vec2(-0.203,0.621), vec2(0.962,-0.195),
    vec2(0.473,-0.480), vec2(0.519,0.767), vec2(0.185,-0.893),
    vec2(0.507,0.064), vec2(0.896,0.412), vec2(-0.322,-0.933),
    vec2(-0.792,-0.586), vec2(-0.102,0.957), vec2(0.235,0.329),
    vec2(-0.455,0.125)
);

// Short-range screen-space raymarch for grounding contact shadows.
float traceContactShadow(sampler2D depthTex, mat4 view, mat4 proj, vec3 worldPos, vec3 lightDir, float maxLen)
{
    vec3 viewPos = (view * vec4(worldPos, 1.0)).xyz;
    vec3 viewLight = normalize(mat3(view) * lightDir);
    const int steps = 8;
    float stepLen = maxLen / float(steps);
    float shadow = 0.0;
    for (int i = 1; i <= steps; ++i)
    {
        vec3 p = viewPos + viewLight * (float(i) * stepLen);
        vec4 clip = proj * vec4(p, 1.0);
        if (clip.w <= 0.0) break;
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float d = textureLod(depthTex, uv, 0.0).r;
        if (d >= 0.99999) continue;
        float sceneZ = proj[3][2] / (d * 2.0 - 1.0 + proj[2][2]);
        float diff = (-p.z) - sceneZ;
        if (diff > 0.015 && diff < 0.25)
        {
            shadow = max(shadow, 1.0 - float(i) / float(steps + 1));
        }
    }
    return clamp(shadow, 0.0, 0.85);
}
