#pragma once

// PBR BRDFs: Cook-Torrance GGX, anisotropic GGX, clearcoat, Charlie sheen,
// thin-film iridescence, multi-scattering IBL compensation, subsurface scattering,
// steep Parallax Occlusion Mapping (POM), and pseudo-3D interior mapping.

const float PI = 3.14159265359;
const float MAX_REFLECTION_LOD = 4.0;

float distributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.000001);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Cotangent frame from screen-space derivatives when meshes lack vertex tangents.
mat3 cotangentFrame(vec3 N, vec3 worldPos, vec2 uv)
{
    vec3 dp1 = dFdx(worldPos);
    vec3 dp2 = dFdy(worldPos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float maxLen = max(dot(T, T), dot(B, B));
    if (maxLen < 1e-8)
    {
        vec3 up = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        T = normalize(cross(up, N));
        B = cross(N, T);
        return mat3(T, B, N);
    }
    float invMax = inversesqrt(maxLen);
    return mat3(T * invMax, B * invMax, N);
}

// Steep Parallax Occlusion Mapping (POM) with linear interpolation between layers.
vec2 parallaxOcclusionMap(sampler2D heightMap, vec2 uv, vec3 viewDirTS, float scale)
{
    float numLayers = mix(24.0, 8.0, abs(clamp(viewDirTS.z, 0.0, 1.0)));
    float layerDepth = 1.0 / numLayers;
    float currentLayerDepth = 0.0;
    vec2 p = (viewDirTS.xy / max(viewDirTS.z, 0.15)) * scale;
    vec2 deltaUV = p / numLayers;

    vec2 currentUV = uv;
    float currentDepth = 1.0 - texture(heightMap, currentUV).r;

    for (int i = 0; i < 24; ++i)
    {
        if (currentLayerDepth >= currentDepth) break;
        currentUV -= deltaUV;
        currentDepth = 1.0 - texture(heightMap, currentUV).r;
        currentLayerDepth += layerDepth;
    }

    vec2 prevUV = currentUV + deltaUV;
    float afterDepth = currentDepth - currentLayerDepth;
    float beforeDepth = (1.0 - texture(heightMap, prevUV).r) - currentLayerDepth + layerDepth;
    float denom = afterDepth - beforeDepth;
    float weight = (abs(denom) > 1e-5) ? clamp(afterDepth / denom, 0.0, 1.0) : 0.0;
    return mix(currentUV, prevUV, weight);
}

// Pseudo-3D Interior Mapping for building windows using ray-box intersection in room space.
vec3 evalInteriorMapping(vec2 uv, vec3 viewDirTS, vec3 roomGrid, vec3 baseColor, float time)
{
    vec2 cell = floor(uv * roomGrid.xy);
    vec2 localUV = fract(uv * roomGrid.xy) * 2.0 - 1.0;

    // Pseudo-random per-room seed.
    float seed = fract(sin(dot(cell, vec2(127.1, 311.7))) * 43758.5453);
    float seed2 = fract(sin(dot(cell + 17.3, vec2(269.5, 183.3))) * 43758.5453);
    float isLit = step(0.32, seed);

    // Ray inside normalized cube [-1,1] x [-1,1] x [0,1] (z pointing out of facade).
    vec3 rd = normalize(vec3(viewDirTS.x, viewDirTS.y, max(viewDirTS.z, 0.08)));
    rd.z = -rd.z; // shoot into room
    vec3 ro = vec3(localUV, 0.0);

    vec3 invR = 1.0 / mix(vec3(1e-4), rd, step(vec3(1e-4), abs(rd)));
    float tx = ((rd.x > 0.0 ? 1.0 : -1.0) - ro.x) * invR.x;
    float ty = ((rd.y > 0.0 ? 1.0 : -1.0) - ro.y) * invR.y;
    float tz = (-roomGrid.z - ro.z) * invR.z;
    float t = min(min(tx, ty), tz);
    vec3 hit = ro + rd * t;

    vec3 wallCol = mix(vec3(0.28, 0.30, 0.34), vec3(0.45, 0.42, 0.36), seed2);
    vec3 floorCol = vec3(0.18, 0.16, 0.14);
    vec3 ceilCol = vec3(0.72, 0.72, 0.70);
    vec3 backCol = mix(wallCol * 0.85, vec3(0.35, 0.38, 0.42), seed);

    vec3 roomColor = backCol;
    float depthShade = clamp(1.0 + hit.z * 0.45, 0.35, 1.0);
    if (tz <= tx && tz <= ty)
    {
        // Back wall with subtle framed artwork / screen.
        float panel = step(abs(hit.x), 0.35) * step(abs(hit.y - 0.1), 0.25);
        vec3 screenCol = isLit > 0.5 ? mix(vec3(0.25, 0.55, 0.9), vec3(0.95, 0.65, 0.35), seed2) * 1.4 : backCol;
        roomColor = mix(backCol, screenCol, panel * 0.6);
    }
    else if (ty <= tx)
    {
        roomColor = (rd.y > 0.0) ? ceilCol : floorCol;
        // Ceiling light panel.
        if (rd.y > 0.0 && isLit > 0.5 && abs(hit.x) < 0.45 && hit.z < -0.15 && hit.z > -0.75)
            roomColor = vec3(2.8, 2.5, 2.0);
    }
    else
    {
        roomColor = wallCol * 0.9;
    }

    // Room lighting palette (warm office / cool monitor / amber lounge).
    vec3 warm = vec3(1.55, 1.15, 0.72);
    vec3 cool = vec3(0.78, 1.05, 1.45);
    vec3 lightTint = mix(warm, cool, step(0.62, seed2));
    float flicker = 0.97 + 0.03 * sin(time * 2.0 + seed * 40.0);
    vec3 lit = roomColor * lightTint * depthShade * flicker * (1.25 + 0.7 * seed2);
    vec3 unlit = roomColor * vec3(0.05, 0.06, 0.09) * depthShade;

    // Window mullions / frame border.
    float frame = step(0.90, max(abs(localUV.x), abs(localUV.y)));
    float blinds = step(0.82, localUV.y) * step(0.45, seed2) * (0.65 + 0.35 * sin(localUV.y * 85.0));
    vec3 interior = mix(unlit, lit, isLit);
    interior = mix(interior, baseColor * 0.4, blinds * 0.7);
    return mix(interior, baseColor * 0.12, frame);
}

// Fast wrapped diffuse + backlit view-dependent subsurface scattering (SSS).
vec3 evalSubsurface(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 sssColor, float strength, float thickness)
{
    if (strength <= 0.001) return vec3(0.0);
    vec3 backDir = normalize(L + N * 0.35);
    float backDot = pow(clamp(dot(V, -backDir), 0.0, 1.0), 3.0);
    float wrap = clamp((dot(N, L) + 0.45) / 1.45, 0.0, 1.0);
    float transmission = exp(-max(thickness, 0.01) * 1.4);
    return sssColor * radiance * (backDot * 0.85 + wrap * 0.25) * strength * transmission;
}

float coatFresnel(float cosTheta) { return 0.04 + 0.96 * pow(1.0 - clamp(cosTheta, 0.0, 1.0), 5.0); }

float sheenDistribution(float nh, float r)
{
    float invR = 1.0 / max(r * r, 0.04);
    return (2.0 + invR) * pow(max(1.0 - nh * nh, 0.0), 0.5 * invR) / (2.0 * PI);
}
