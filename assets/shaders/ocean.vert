#version 330 core

layout(location = 0) in vec3 aPos;

uniform mat4 uView;
uniform mat4 uProjection;
uniform float uTime;
uniform vec2 uCamPosXZ;
uniform float uWaterLevel;
uniform float uGridScale;

out vec3 vWorldPos;
out vec3 vNormal;
out float vFoam;
out float vWaveHeight;

// Directional wave spectrum superposition (8 Gerstner waves across wind octaves).
void evaluateWaveSpectrum(vec2 p, float t, out vec3 disp, out vec3 normal, out float jacobian)
{
    disp = vec3(0.0);
    vec3 tangent = vec3(1.0, 0.0, 0.0);
    vec3 bitangent = vec3(0.0, 0.0, 1.0);
    float ddx = 1.0;
    float ddz = 1.0;

    // (dirX, dirZ, amplitude, wavelength, speed, steepness)
    const int WAVE_COUNT = 8;
    vec4 waves[WAVE_COUNT] = vec4[](
        vec4( 0.85,  0.52, 0.55, 28.0),
        vec4( 0.62,  0.78, 0.38, 19.0),
        vec4( 0.96, -0.28, 0.28, 14.5),
        vec4( 0.35,  0.94, 0.20, 10.2),
        vec4(-0.42,  0.91, 0.14,  7.4),
        vec4( 0.75, -0.66, 0.10,  5.1),
        vec4(-0.88, -0.47, 0.07,  3.6),
        vec4( 0.18, -0.98, 0.05,  2.5)
    );
    float steepness[WAVE_COUNT] = float[](0.34, 0.30, 0.28, 0.25, 0.22, 0.20, 0.16, 0.14);

    for (int i = 0; i < WAVE_COUNT; ++i)
    {
        vec2 d = normalize(waves[i].xy);
        float amp = waves[i].z;
        float lambda = waves[i].w;
        float k = 6.2831853 / lambda;
        float c = sqrt(9.81 / k);
        float q = steepness[i] / (k * amp * float(WAVE_COUNT));
        float phase = k * (dot(d, p) - c * t * 0.75);
        float sinP = sin(phase);
        float cosP = cos(phase);

        disp.x += q * amp * d.x * cosP;
        disp.y += amp * sinP;
        disp.z += q * amp * d.y * cosP;

        float wa = k * amp;
        tangent += vec3(
            -q * d.x * d.x * wa * sinP,
             d.x * wa * cosP,
            -q * d.x * d.y * wa * sinP
        );
        bitangent += vec3(
            -q * d.x * d.y * wa * sinP,
             d.y * wa * cosP,
            -q * d.y * d.y * wa * sinP
        );
        ddx -= q * d.x * d.x * wa * sinP;
        ddz -= q * d.y * d.y * wa * sinP;
    }

    normal = normalize(cross(bitangent, tangent));
    jacobian = clamp(ddx * ddz, -1.0, 2.0);
}

void main()
{
    vec2 snapCam = floor(uCamPosXZ / 4.0) * 4.0;
    vec2 baseXZ = snapCam + aPos.xz * uGridScale;

    vec3 disp;
    vec3 N;
    float jac;
    evaluateWaveSpectrum(baseXZ, uTime, disp, N, jac);

    // Gently attenuate wave displacement far away to avoid horizon shimmering.
    float dist = length(baseXZ - uCamPosXZ);
    float fade = 1.0 - smoothstep(140.0, 420.0, dist);
    disp *= fade;
    N = normalize(mix(vec3(0.0, 1.0, 0.0), N, fade));

    vec3 worldPos = vec3(baseXZ.x + disp.x, uWaterLevel + disp.y, baseXZ.y + disp.z);
    vWorldPos = worldPos;
    vNormal = N;
    vFoam = smoothstep(0.68, 0.18, jac) * fade + smoothstep(0.65, 1.35, disp.y) * 0.45 * fade;
    vWaveHeight = disp.y;

    gl_Position = uProjection * uView * vec4(worldPos, 1.0);
}
