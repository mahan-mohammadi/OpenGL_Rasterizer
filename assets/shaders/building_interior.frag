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
in float vBaseY;

uniform sampler2DArray uShadowMap;
uniform mat4 uCascadeLightSpaces[3];
uniform float uCascadeSplits[3];
uniform mat4 uView;

uniform vec3 uCameraPos;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uBloomThreshold;
uniform float uRayleighScale;
uniform float uMieScale;
uniform float uAerialPerspective;
uniform int uEnableAtmosphere;
uniform float uWaterLevel;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

float computeBuildingShadow(vec3 worldPos, vec3 N, vec3 L)
{
    float viewZ = abs((uView * vec4(worldPos, 1.0)).z);
    int layer = 2;
    if (viewZ < uCascadeSplits[0]) layer = 0;
    else if (viewZ < uCascadeSplits[1]) layer = 1;

    vec4 ls = uCascadeLightSpaces[layer] * vec4(worldPos, 1.0);
    vec3 proj = ls.xyz / max(ls.w, 1e-5);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0)
        return 1.0;

    float bias = max(0.0022 * (1.0 - dot(N, L)), 0.0006);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float vis = 0.0;
    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float d = texture(uShadowMap, vec3(proj.xy + vec2(x, y) * texel, float(layer))).r;
            vis += (proj.z - bias <= d) ? 1.0 : 0.0;
        }
    }
    return vis / 9.0;
}

vec3 evalGGX(vec3 N, vec3 V, vec3 L, float roughness, vec3 F0, float NdotL, float shadow)
{
    vec3 H = normalize(L + V);
    float a = max(roughness * roughness, 0.002);
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotV = max(dot(N, V), 1e-4);
    float VdotH = max(dot(V, H), 0.0);

    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / max(ATMO_PI * denom * denom, 1e-5);
    float k = ((roughness + 1.0) * (roughness + 1.0)) * 0.125;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);

    return (D * G * F) / max(4.0 * NdotV * NdotL, 1e-4) * NdotL * shadow * uSunColor * uSunIntensity;
}

// Ray-box Interior Mapping inside a normalized unit room [0,1]^3.
vec3 traceInteriorRoom(vec2 cellUV, vec3 viewTangent, float roomSeed, bool isRetail)
{
    vec2 uv = fract(cellUV) * 2.0 - 1.0; // [-1, 1] window plane
    vec3 rd = normalize(vec3(viewTangent.x, viewTangent.y, -max(abs(viewTangent.z), 0.15)));

    float depth = isRetail ? 2.15 : 1.75;
    vec3 ro = vec3(uv, 0.0);

    vec3 invRd = 1.0 / (rd + sign(rd + vec3(1e-6)) * 1e-5);
    vec3 tMax = (vec3(sign(rd.x), sign(rd.y), -1.0) * vec3(1.0, 1.0, depth) - ro) * invRd;
    float tHit = min(min(tMax.x, tMax.y), tMax.z);
    vec3 hit = ro + rd * tHit;

    // Realistic daytime occupancy: ~55% dark unlit office rooms, ~45% subtly lit.
    float litHash = hash12(vec2(roomSeed * 7.31, floor(cellUV.x * 1.7 + cellUV.y * 3.1)));
    float isLit = isRetail ? step(0.28, litHash) : step(0.56, litHash);
    vec3 warmLight = vec3(1.0, 0.80, 0.54) * (0.55 + 0.55 * fract(litHash * 13.7));
    vec3 coolLight = vec3(0.72, 0.84, 1.0) * (0.45 + 0.45 * fract(litHash * 9.3));
    vec3 lightCol = mix(coolLight, warmLight, step(0.45, fract(litHash * 5.7)));

    vec3 wallCol = mix(vec3(0.08, 0.09, 0.10), vec3(0.22, 0.21, 0.19), fract(litHash * 3.1));
    vec3 floorCol = vec3(0.055, 0.052, 0.050);
    vec3 ceilCol = vec3(0.24, 0.25, 0.26);

    vec3 roomCol = wallCol;
    if (abs(tHit - tMax.y) < 1e-3)
    {
        roomCol = (rd.y < 0.0) ? floorCol : ceilCol;
        if (rd.y > 0.0 && abs(hit.x) < 0.42 && hit.z < -0.35 && hit.z > -1.25)
            roomCol += lightCol * 1.45 * isLit;
    }
    else if (abs(tHit - tMax.z) < 1e-3)
    {
        float deskBand = smoothstep(-0.22, -0.34, hit.y);
        roomCol = mix(wallCol * 0.78, vec3(0.04, 0.04, 0.045), deskBand);
        if (hit.y > -0.15 && hit.y < 0.28 && abs(hit.x) < 0.38 && isLit > 0.5)
            roomCol += lightCol * 0.32;
    }

    float depthFade = exp(-tHit * 0.42);
    vec3 interior = roomCol * (0.20 + 0.62 * isLit * lightCol * 0.78) * depthFade;

    // Varied-height Venetian blinds (only on office floors, distance-safe to avoid moire).
    if (!isRetail)
    {
        float blindDrop = mix(0.95, -0.10, step(0.48, fract(roomSeed * 19.3)) * fract(roomSeed * 43.1));
        float blindMask = step(blindDrop, uv.y);
        float blindStripes = smoothstep(0.22, 0.78, sin(uv.y * 26.0) * 0.5 + 0.5);
        interior = mix(interior, interior * 0.36 + vec3(0.045, 0.047, 0.050), blindMask * blindStripes * 0.62);
    }

    return interior;
}

void main()
{
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(-uSunDirection);
    float NdotL = max(dot(N, L), 0.0);
    float shadow = computeBuildingShadow(vWorldPos, N, L);

    float bldgSeed = floor(vSeed);
    float partKind = floor(fract(vSeed) * 10.0 + 0.5); // 0=tower, 1=podium, 2=concrete trim, 3=metal/HVAC
    bool isRoof = abs(vLocalNormal.y) > 0.6;

    // Physical daylight sky hemisphere vs. warm bounce ground fill (cool shadow contrast without crushing black).
    vec3 skyAmb = vec3(0.20, 0.29, 0.45) * (0.48 + 0.52 * N.y);
    vec3 groundAmb = vec3(0.11, 0.10, 0.085) * (0.5 - 0.5 * N.y);
    vec3 hemiAmb = skyAmb + groundAmb;

    vec3 color = vec3(0.0);

    // Height above building/podium base & world ground for dampness/contact AO.
    float heightAboveWater = max(vWorldPos.y - uWaterLevel, 0.0);
    float contactAO = mix(0.66, 1.0, smoothstep(0.0, 2.2, vLocalPos.y + vScale.y * 0.5));
    float dampZone = 1.0 - smoothstep(1.2, 3.6, heightAboveWater);

    if (partKind >= 5.5)
    {
        // Weathered geological boulders & coastal rock outcrops (matches terrain_clipmap.frag strata)
        vec3 triW = pow(abs(N), vec3(4.0));
        triW /= max(triW.x + triW.y + triW.z, 1e-4);
        float rx = fbm2D(vec2(vWorldPos.z * 0.85, vWorldPos.y * 1.45), 3);
        float ry = fbm2D(vWorldPos.xz * 0.75, 3);
        float rz = fbm2D(vec2(vWorldPos.x * 0.85, vWorldPos.y * 1.45), 3);
        float rockN = rx * triW.x + ry * triW.y + rz * triW.z;
        float strata = sin(vWorldPos.y * 3.2 + rockN * 4.5) * 0.5 + 0.5;
        vec3 rockAlb = mix(vFacadeTint * 0.78, vFacadeTint * 1.28, mix(rockN, strata, 0.35));
        float wet = 1.0 - smoothstep(0.0, 1.35, heightAboveWater);
        rockAlb *= mix(1.0, 0.52, wet);
        float rough = mix(mix(0.76, 0.94, rockN), 0.22, wet);
        vec3 spec = evalGGX(N, V, L, rough, vec3(0.04), NdotL, shadow);
        color = rockAlb * (hemiAmb + NdotL * shadow * uSunColor * uSunIntensity * 0.88) + spec;
    }
    else if (partKind >= 4.5)
    {
        // Concrete sidewalks & plaza paving tiles with expansion-joint grid & subtle dirt variation
        vec2 pUV = vWorldPos.xz;
        float tileSize = 1.65;
        vec2 tf = fract(pUV / tileSize);
        float joint = smoothstep(0.02, 0.055, tf.x) * smoothstep(0.02, 0.055, tf.y)
                    * smoothstep(0.02, 0.055, 1.0 - tf.x) * smoothstep(0.02, 0.055, 1.0 - tf.y);
        float tileHash = hash12(floor(pUV / tileSize));
        float macro = fbm2D(pUV * 0.28, 3);
        float micro = fbm2D(pUV * 2.6, 2);
        vec3 paveAlb = vFacadeTint * (0.86 + 0.14 * tileHash) * (0.88 + 0.18 * macro + 0.08 * micro);
        paveAlb *= mix(0.62, 1.0, joint);
        float rough = mix(0.80, 0.93, micro);
        paveAlb *= mix(1.0, 0.72, dampZone * 0.30);
        vec3 spec = evalGGX(N, V, L, rough, vec3(0.04), NdotL, shadow);
        color = paveAlb * (hemiAmb + NdotL * shadow * uSunColor * uSunIntensity * 0.86) + spec;
    }
    else if (partKind >= 3.5)
    {
        // Asphalt road surface with tire-wear tracks, oil stains, high-frequency aggregate & dashed lane markings
        vec2 pUV = vWorldPos.xz;
        float agg = fbm2D(pUV * 5.2, 3);
        float patchNoise = fbm2D(pUV * 0.35 + 11.7, 3);
        float oil = smoothstep(0.68, 0.84, fbm2D(pUV * 0.9 + 3.3, 3));
        vec3 roadAlb = vFacadeTint * (0.78 + 0.34 * agg) * (0.84 + 0.24 * patchNoise);
        roadAlb *= (1.0 - oil * 0.32);

        // Subtle dashed center lane stripe along road centerlines
        vec2 localRoad = vLocalPos.xz;
        float isEW = step(vScale.z, vScale.x);
        float across = isEW > 0.5 ? abs(localRoad.y) : abs(localRoad.x);
        float along = isEW > 0.5 ? pUV.x : pUV.y;
        float laneLine = smoothstep(0.09, 0.04, across) * step(0.45, fract(along * 0.32));
        float tireWear = exp(-pow((across - 0.58) / 0.28, 2.0));
        roadAlb *= (1.0 - tireWear * 0.22);
        roadAlb = mix(roadAlb, vec3(0.76, 0.72, 0.58) * (0.82 + 0.18 * agg), laneLine * 0.78);

        float rough = mix(0.72, 0.90, agg);
        rough = mix(rough, 0.42, oil * 0.65);
        rough = mix(rough, 0.56, tireWear * 0.40);
        vec3 spec = evalGGX(N, V, L, rough, vec3(0.04), NdotL, shadow);
        color = roadAlb * (hemiAmb + NdotL * shadow * uSunColor * uSunIntensity * 0.85) + spec;
    }
    else if (partKind >= 2.5)
    {
        // Anodized metal / HVAC chillers / ducts / pilasters (roughness ~0.26-0.40)
        float n = fbm2D(vWorldPos.xz * 1.4 + vWorldPos.y * 0.8 + bldgSeed, 3);
        vec3 metalAlb = vFacadeTint * (0.86 + 0.24 * n);
        float rough = mix(0.26, 0.40, n);
        // Subtle louver slats on HVAC sides
        if (!isRoof && vScale.y > 0.6 && vScale.y < 2.2)
        {
            float louver = smoothstep(0.35, 0.65, sin(vWorldPos.y * 28.0) * 0.5 + 0.5);
            metalAlb *= mix(0.68, 1.0, louver);
        }
        vec3 spec = evalGGX(N, V, L, rough, metalAlb * 0.9, NdotL, shadow);
        vec3 diff = metalAlb * 0.28 * (hemiAmb * contactAO + NdotL * shadow * uSunColor * uSunIntensity * 0.55);
        color = diff + spec;
    }
    else if (partKind >= 1.5 || isRoof)
    {
        // Precast concrete trim, parapets, floor-slab edges, mechanical penthouse, weathered roof membrane
        vec2 pUV = isRoof ? vWorldPos.xz : vec2(vWorldPos.x + vWorldPos.z, vWorldPos.y);
        float macro = fbm2D(pUV * 0.35 + bldgSeed * 3.7, 3);
        float micro = fbm2D(pUV * 2.2 + bldgSeed * 9.1, 2);
        vec3 concAlb = (isRoof ? mix(vFacadeTint * 0.34, vec3(0.14, 0.145, 0.155), 0.65) : vFacadeTint);
        concAlb *= (0.82 + 0.22 * macro + 0.10 * micro);
        // Slight weathering stain on horizontal top edges
        float rough = mix(0.78, 0.93, macro * 0.6 + micro * 0.4);
        if (isRoof) rough = mix(0.84, 0.94, macro);
        concAlb *= mix(1.0, 0.72, dampZone * 0.35);
        rough = mix(rough, 0.58, dampZone * 0.30);

        vec3 spec = evalGGX(N, V, L, rough, vec3(0.04), NdotL, shadow);
        color = concAlb * (hemiAmb * contactAO + NdotL * shadow * uSunColor * uSunIntensity * 0.88) + spec;
    }
    else
    {
        // Tower shaft (partKind 0) or Ground-floor Retail Podium (partKind 1)
        bool isRetail = (partKind >= 0.5 && partKind < 1.5);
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

        // Architectural bay sizing: taller wider storefronts for ground-floor retail podiums.
        vec2 baySize = isRetail ? vec2(3.4, 3.2) : vec2(2.6, 3.1);
        vec2 cellCoord = faceUV / baySize;
        vec2 cellId = floor(cellCoord);
        vec2 cellF = fract(cellCoord);

        // Mullions & spandrels: sleeker anodized frames on curtain-wall towers & retail glazing.
        float frameX = isRetail
            ? step(0.045, cellF.x) * step(cellF.x, 0.955)
            : step(0.055, cellF.x) * step(cellF.x, 0.945);
        float frameY = isRetail
            ? step(0.06, cellF.y) * step(cellF.y, 0.94)
            : step(0.10, cellF.y) * step(cellF.y, 0.90);
        float isWindow = frameX * frameY;

        float roomSeed = hash12(cellId + vec2(bldgSeed * 17.3, bldgSeed * 5.9));

        if (isWindow > 0.5)
        {
            // Slight per-pane normal warp so glass curtain walls break up sky reflections naturally.
            vec2 paneTilt = (vec2(hash12(cellId * 1.9 + bldgSeed), hash12(cellId * 3.1 + bldgSeed + 7.7)) - 0.5) * 0.042;
            vec3 glassN = normalize(N + localT * paneTilt.x + localB * paneTilt.y);

            vec3 viewLocal = normalize(vec3(
                dot(V, localT),
                dot(V, localB),
                -dot(V, glassN)
            ));
            vec3 interior = traceInteriorRoom(cellCoord, viewLocal, roomSeed, isRetail);

            // Subtle cool architectural low-E glazing tint.
            vec3 glassTint = mix(vec3(0.74, 0.84, 0.88), vec3(0.66, 0.78, 0.84), fract(bldgSeed * 0.37));
            interior *= glassTint;

            // Crisp Fresnel reflection of Rayleigh/Mie sky dome at very low roughness (~0.025-0.065).
            float NdotV = max(dot(glassN, V), 0.0);
            float fresnel = 0.06 + 0.94 * pow(1.0 - NdotV, 4.5);
            vec3 R = reflect(-V, glassN);
            vec3 skyRefl = evalAtmosphericSky(
                vec3(R.x, max(R.y, 0.04), R.z), L, uSunColor, uRayleighScale, uMieScale
            ) * 1.18 * glassTint;

            float glassRough = mix(0.025, 0.065, hash12(cellId + 31.7));
            vec3 spec = evalGGX(glassN, V, L, glassRough, vec3(0.045), max(dot(glassN, L), 0.0), shadow);

            color = mix(interior, skyRefl, clamp(fresnel * 0.82 + 0.22, 0.22, 0.92)) + spec * 1.25;
        }
        else
        {
            // Physical precast concrete panel / anodized mullion frame
            bool isMullionEdge = (cellF.x < 0.095 || cellF.x > 0.905);
            float panelMacro = hash12(cellId * 0.5 + bldgSeed * 2.3);
            float fineNoise = fbm2D(faceUV * 1.1 + bldgSeed * 11.0, 3);
            // Vertical rainwater streak grime under spandrel ledges/sills
            float streak = fbm2D(vec2(faceUV.x * 2.6, faceUV.y * 0.22) + bldgSeed * 5.0, 3);
            float underLedge = smoothstep(0.28, 0.0, cellF.y);
            float grime = clamp(streak * underLedge * 0.65, 0.0, 0.45);

            vec3 facadeAlb = vFacadeTint * (0.86 + 0.14 * panelMacro) * (0.88 + 0.20 * fineNoise);
            facadeAlb *= (1.0 - grime * 0.52);

            float rough = mix(0.76, 0.92, fineNoise);
            vec3 F0 = vec3(0.04);

            if (isMullionEdge && !isRetail)
            {
                // Anodized aluminum mullions: darker, smoother, subtly metallic
                facadeAlb = mix(facadeAlb, vec3(0.22, 0.24, 0.27), 0.68);
                rough = mix(0.25, 0.39, fineNoise);
                F0 = vec3(0.26, 0.28, 0.31);
            }

            // Ground contact dampening/darkening
            float baseZone = 1.0 - smoothstep(0.0, 2.8, vLocalPos.y + vScale.y * 0.5);
            facadeAlb *= mix(1.0, 0.68, baseZone * 0.45);
            rough = mix(rough, 0.55, baseZone * 0.35);

            // Subtle spandrel recess AO under window sills
            float spandrelAO = mix(0.72, 1.0, smoothstep(0.0, 0.24, cellF.y)) * contactAO;
            vec3 spec = evalGGX(N, V, L, rough, F0, NdotL, shadow);
            color = facadeAlb * (hemiAmb * spandrelAO + NdotL * shadow * uSunColor * uSunIntensity * 0.86) + spec;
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
    vec3 bright = (lum > uBloomThreshold) ? vec3(min(color - uBloomThreshold, vec3(3.5))) : vec3(0.0);
    BrightColor = vec4(bright, 1.0);
}
