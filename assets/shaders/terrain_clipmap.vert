#version 330 core

// Geometry Clipmap vertex shader:
// Input vertex (aPos.xz) is in normalized ring coordinates [-halfExtent, +halfExtent]
// scaled by uScale and snapped around uCamPosXZ so vertices stay stable with zero swimming.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aMorphMask; // x = 1 on coarse edge

uniform mat4 uView;
uniform mat4 uProjection;
uniform sampler2D uHeightMap;
uniform vec2 uCamPosXZ;
uniform float uScale;
uniform float uGridStep;
uniform float uTerrainWorldSize;
uniform float uHeightScale;
uniform int uClipLevel;

out vec3 vWorldPos;
out vec2 vTerrainUV;
out float vClipLevel;
out float vHeight;

float sampleHeight(vec2 worldXZ)
{
    vec2 uv = worldXZ / uTerrainWorldSize + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
        return -12.0; // underwater abyss outside island heightmap
    return texture(uHeightMap, uv).r * uHeightScale;
}

void main()
{
    float stepSize = uGridStep * uScale;
    // Snap ALL clipmap levels to the coarsest level's alignment so every ring's
    // inner hole aligns 1:1 with the next finer ring's outer boundary (zero cracks).
    float coarseSnap = uGridStep * 16.0;
    vec2 snapCam = floor(uCamPosXZ / coarseSnap) * coarseSnap;
    vec2 worldXZ = snapCam + aPos.xz * uScale;

    float h = sampleHeight(worldXZ);

    // T-junction elimination on the outer boundary of rings 0..2:
    // keep XZ completely undistorted (no spike triangles), and for odd boundary vertices
    // match the exact linearly-interpolated height of the next coarser ring's edge.
    if (uClipLevel < 3)
    {
        float ix = floor(aPos.x / max(uGridStep, 1e-4) + 0.5);
        float iz = floor(aPos.z / max(uGridStep, 1e-4) + 0.5);
        float oddX = mod(abs(ix), 2.0);
        float oddZ = mod(abs(iz), 2.0);
        bool onOuterX = (aMorphMask.x > 0.5);
        bool onOuterZ = (aMorphMask.y > 0.5);

        if (onOuterX && !onOuterZ && oddZ > 0.5)
        {
            float h0 = sampleHeight(worldXZ - vec2(0.0, stepSize));
            float h1 = sampleHeight(worldXZ + vec2(0.0, stepSize));
            h = 0.5 * (h0 + h1);
        }
        else if (onOuterZ && !onOuterX && oddX > 0.5)
        {
            float h0 = sampleHeight(worldXZ - vec2(stepSize, 0.0));
            float h1 = sampleHeight(worldXZ + vec2(stepSize, 0.0));
            h = 0.5 * (h0 + h1);
        }
    }

    vec3 worldPos = vec3(worldXZ.x, h, worldXZ.y);

    vWorldPos = worldPos;
    vTerrainUV = worldXZ / uTerrainWorldSize + 0.5;
    vClipLevel = float(uClipLevel);
    vHeight = h;

    gl_Position = uProjection * uView * vec4(worldPos, 1.0);
}
