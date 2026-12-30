#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec3 vLocalPos;
in vec3 vLocalNormal;
in vec3 vScale;
in vec3 vFacadeTint;
in float vSeed;

uniform vec3 uCameraPos;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uBloomThreshold;
uniform float uRayleighScale;
uniform float uMieScale;
uniform float uAerialPerspective;
uniform int uEnableAtmosphere;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

// Ray-box Interior Mapping inside a normalized unit room [0,1]^3.
vec3 traceInteriorRoom(vec2 cellUV, vec3 viewTangent, float roomSeed)
{
    vec2 uv = fract(cellUV) * 2.0 - 1.0; // [-1, 1] window plane
    vec3 rd = normalize(vec3(viewTangent.x, viewTangent.y, -max(abs(viewTangent.z), 0.15)));

    // Room depth relative to window size.
    float depth = 1.65;
    vec3 ro = vec3(uv, 0.0);

    vec3 invRd = 1.0 / (rd + sign(rd + vec3(1e-6)) * 1e-5);
    vec3 tMax = (vec3(sign(rd.x), sign(rd.y), -1.0) * vec3(1.0, 1.0, depth) - ro) * invRd;
    float tHit = min(min(tMax.x, tMax.y), tMax.z);
    vec3 hit = ro + rd * tHit;

    // Determine room surface color.
    float litHash = hash12(vec2(roomSeed * 7.31, floor(cellUV.x * 1.7 + cellUV.y * 3.1)));
    float isLit = step(0.32, litHash);
    vec3 warmLight = vec3(1.0, 0.78, 0.46) * (0.9 + 1.1 * fract(litHash * 13.7));
    vec3 coolLight = vec3(0.55, 0.80, 1.0) * (0.7 + 0.9 * fract(litHash * 9.3));
    vec3 lightCol = mix(coolLight, warmLight, step(0.42, fract(litHash * 5.7)));

    vec3 wallCol = mix(vec3(0.14, 0.15, 0.17), vec3(0.34, 0.31, 0.28), fract(litHash * 3.1));
    vec3 floorCol = vec3(0.09, 0.08, 0.075);
    vec3 ceilCol = vec3(0.32, 0.33, 0.35);

    vec3 roomCol = wallCol;
    if (abs(tHit - tMax.y) < 1e-3)
    {
        roomCol = (rd.y < 0.0) ? floorCol : ceilCol;
        // Ceiling light panel strip!
        if (rd.y > 0.0 && abs(hit.x) < 0.45 && hit.z < -0.35 && hit.z > -1.15)
            roomCol += lightCol * 2.2 * isLit;
    }
    else if (abs(tHit - tMax.z) < 1e-3)
    {
        // Back wall silhouette artwork / monitor glow.
        float deskBand = smoothstep(-0.25, -0.35, hit.y);
        roomCol = mix(wallCol * 0.85, vec3(0.06, 0.06, 0.07), deskBand);
        if (hit.y > -0.15 && hit.y < 0.25 && abs(hit.x) < 0.35 && isLit > 0.5)
            roomCol += lightCol * 0.55;
    }

    // Distance darkening inside room for grounded contact depth.
    float depthFade = exp(-tHit * 0.52);
    vec3 ambient = roomCol * (0.14 + 0.65 * isLit * lightCol * 0.55) * depthFade;

    // Subtle horizontal Venetian blinds at the top of random windows (distance-faded to avoid moire).
    float blindMask = step(0.62, fract(roomSeed * 19.3)) * step(0.35, uv.y);
    float blindStripes = smoothstep(0.25, 0.75, sin(uv.y * 28.0) * 0.5 + 0.5);
    ambient = mix(ambient, ambient * 0.42 + vec3(0.06), blindMask * blindStripes * 0.55);

    return ambient;
}

void main()
{
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(-uSunDirection);
    vec3 H = normalize(L + V);

    bool isRoof = abs(vLocalNormal.y) > 0.6;
    float NdotL = max(dot(N, L), 0.0);

    vec3 color = vec3(0.0);
    vec3 bright = vec3(0.0);

    if (isRoof)
    {
        float n = fbm2D(vWorldPos.xz * 0.25, 3);
        vec3 roofAlb = mix(vFacadeTint * 0.38, vec3(0.16, 0.17, 0.19), 0.55) * (0.85 + 0.3 * n);
        float parapet = max(step(vScale.x * 0.44, abs(vLocalPos.x)), step(vScale.z * 0.44, abs(vLocalPos.z)));
        roofAlb = mix(roofAlb, roofAlb * 1.25, parapet);
        vec3 amb = vec3(0.16, 0.22, 0.32) * roofAlb;
        color = amb + roofAlb * NdotL * uSunColor * uSunIntensity * 0.85;
    }
    else
    {
        // Determine facade tangent space for interior mapping.
        vec2 faceUV;
        vec3 localT;
        vec3 localB = vec3(0.0, 1.0, 0.0);
        if (abs(vLocalNormal.x) > 0.5)
        {
            faceUV = vec2(vLocalPos.z, vLocalPos.y);
            localT = vec3(0.0, 0.0, sign(vLocalNormal.x));
        }
        else
        {
            faceUV = vec2(vLocalPos.x, vLocalPos.y);
            localT = vec3(sign(vLocalNormal.z), 0.0, 0.0);
        }

        // Window grid size (meters per room bay).
        vec2 baySize = vec2(2.6, 3.0);
        vec2 cellCoord = faceUV / baySize;
        vec2 cellId = floor(cellCoord);
        vec2 cellF = fract(cellCoord);

        // Recessed mullion / spandrel frame.
        float frameX = step(0.11, cellF.x) * step(cellF.x, 0.89);
        float frameY = step(0.18, cellF.y) * step(cellF.y, 0.86);
        float isWindow = frameX * frameY * step(2.6, vLocalPos.y + vScale.y * 0.5);

        float roomSeed = hash12(cellId + vec2(vSeed * 17.3, vSeed * 5.9));

        if (isWindow > 0.5)
        {
            // View vector in facade tangent space (parallax ray direction).
            vec3 viewLocal = normalize(vec3(
                dot(V, localT),
                dot(V, localB),
                -dot(V, N)
            ));
            vec3 interior = traceInteriorRoom(cellCoord, viewLocal, roomSeed);

            // Fresnel glass exterior reflection of Rayleigh sky.
            float fresnel = 0.06 + 0.94 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
            vec3 R = reflect(-V, N);
            vec3 skyRefl = evalAtmosphericSky(
                vec3(R.x, max(R.y, 0.04), R.z), L, uSunColor, uRayleighScale, uMieScale
            ) * 0.78;

            // Sun specular highlight on glass panes.
            float NdotH = max(dot(N, H), 0.0);
            float spec = pow(NdotH, 96.0) * NdotL * uSunIntensity * 1.4;

            color = mix(interior, skyRefl, clamp(fresnel * 0.82, 0.08, 0.88)) + uSunColor * spec;
        }
        else
        {
            // Concrete / brushed metal facade frame with subtle noise roughness & AO.
            float n = fbm2D(faceUV * 0.75 + vSeed * 11.0, 3);
            vec3 facadeAlb = vFacadeTint * (0.82 + 0.30 * n);
            float spandrelAO = 0.78 + 0.22 * smoothstep(0.0, 0.25, cellF.y);
            vec3 amb = vec3(0.15, 0.21, 0.32) * facadeAlb * spandrelAO;
            float NdotH = max(dot(N, H), 0.0);
            float spec = pow(NdotH, 18.0) * 0.14 * NdotL * uSunIntensity;
            color = amb + facadeAlb * NdotL * uSunColor * uSunIntensity * 0.85 + uSunColor * spec;
        }
    }

    if (uEnableAtmosphere != 0)
    {
        color = applyAerialPerspective(
            color, vWorldPos, uCameraPos, L, uSunColor,
            uAerialPerspective, uRayleighScale, uMieScale
        );
    }

    FragColor = vec4(color, 1.0);
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    bright = (lum > uBloomThreshold) ? vec3(min(color - uBloomThreshold, vec3(4.0))) : vec3(0.0);
    BrightColor = vec4(bright, 1.0);
}
