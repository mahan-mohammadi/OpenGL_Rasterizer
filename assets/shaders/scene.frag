#version 330 core

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 BrightColor;
layout(location = 2) out vec4 SSRNormal;
layout(location = 3) out vec4 SSRFallback;
layout(location = 4) out vec4 SSRFactor;
uniform int uDedicatedSSR;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec3 vTangent;
in vec3 vBitangent;
in float vViewDepth;

struct DirLight
{
    vec3 direction;
    vec3 color;
    float intensity;
};

struct PointLight
{
    vec3 position;
    vec3 color;
    float intensity;
    int castsShadow;
};

uniform vec3 viewPos;
uniform int uShadingMode;
uniform int uToonBands;
uniform float uBloomThreshold;
uniform float uIBLIntensity;
uniform int uDebugView;

uniform vec3 uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uClearcoat, uClearcoatRoughness, uAnisotropy, uAnisotropyRotation, uSheenRoughness;
uniform vec3 uSheenColor;
uniform float uIridescence,uIridescenceIOR,uIridescenceThickness;
uniform float uAO;
uniform sampler2D uScreenAO;
uniform int uUseScreenAO;
uniform float uViewportWidth, uViewportHeight;
uniform vec3 uEmissive;
uniform float uOpacity;
uniform float uAlphaCutoff;
uniform int uUseTransmission;
uniform float uTransmission, uIOR, uThickness, uAttenuationDistance, uDispersion;
uniform vec3 uAttenuationColor;
uniform sampler2D uTransmissionColor, uTransmissionDepth;
uniform mat4 uTransmissionVP;
uniform mat4 uView, uProjection;
uniform int uUseSSR, uSSRSteps;
uniform int uUsePlanar;
uniform int uUseProbe, uProbeCapture;
uniform vec3 uProbeCenter, uProbeMin, uProbeMax;
uniform float uProbeBlend;
uniform mat4 uPlanarVP;
uniform float uPlanarMaxLod;
uniform vec3 uRimColor;
uniform float uRimStrength;

uniform int uHasAlbedoMap;
uniform sampler2D uAlbedoMap;
uniform int uHasNormalMap;
uniform sampler2D uNormalMap;
uniform int uHasMetallicRoughnessMap;
uniform sampler2D uMetallicRoughnessMap;
uniform int uHasAOMap;
uniform sampler2D uAOMap;
uniform int uHasEmissiveMap;
uniform sampler2D uEmissiveMap;
uniform int uHasHeightMap;
uniform sampler2D uHeightMap;
uniform float uParallaxScale, uSubsurface, uInteriorMapping, uInteriorDepth;
uniform float uTextureSplatting, uProceduralRoughness;

const int NUM_CASCADES = 3;
uniform sampler2DArray shadowMap;
uniform mat4 uCascadeLightSpaces[NUM_CASCADES];
uniform float uCascadeSplits[NUM_CASCADES];
uniform int uEnablePCSS;
uniform float uShadowLightAngle;

uniform samplerCube uPointShadowMap0;
uniform samplerCube uPointShadowMap1;
uniform samplerCube uPointShadowMap2;
uniform samplerCube uPointShadowMap3;
uniform float uPointShadowFarPlane;

uniform samplerCube uIrradianceMap;
uniform samplerCube uPrefilterMap;
uniform sampler2D uBrdfLUT;

uniform DirLight directionalLight;
uniform int numPointLights;
uniform PointLight pointLights[4];

const float PI = 3.14159265359;
const float MAX_REFLECTION_LOD = 4.0;

const vec3 sampleOffsetDirections[20] = vec3[](
    vec3( 1,  1,  1), vec3( 1, -1,  1), vec3(-1, -1,  1), vec3(-1,  1,  1),
    vec3( 1,  1, -1), vec3( 1, -1, -1), vec3(-1, -1, -1), vec3(-1,  1, -1),
    vec3( 1,  1,  0), vec3( 1, -1,  0), vec3(-1, -1,  0), vec3(-1,  1,  0),
    vec3( 1,  0,  1), vec3(-1,  0,  1), vec3( 1,  0, -1), vec3(-1,  0, -1),
    vec3( 0,  1,  1), vec3( 0, -1,  1), vec3( 0, -1, -1), vec3( 0,  1, -1)
);

vec2 parallaxUV(vec2 uv, vec3 V, vec3 geomN)
{
    if (uHasHeightMap == 0 || uParallaxScale <= 0.0 || dot(vTangent,vTangent)<1e-6) return uv;
    vec3 T=normalize(vTangent-dot(vTangent,geomN)*geomN);
    vec3 B=normalize(cross(geomN,T));
    if(dot(vBitangent,vBitangent)>1e-6 && dot(B,vBitangent)<0.0) B=-B;
    vec3 viewTS=normalize(transpose(mat3(T,B,geomN))*V);
    float layers=mix(24.0,8.0,abs(viewTS.z));
    float layerDepth=1.0/layers, current=0.0;
    vec2 delta=(viewTS.xy/max(abs(viewTS.z),0.08))*uParallaxScale/layers;
    vec2 p=uv; float h=textureLod(uHeightMap,p,0.0).r;
    for(int i=0;i<24 && current<h;++i){p-=delta;current+=layerDepth;h=textureLod(uHeightMap,p,0.0).r;}
    return p;
}

vec3 computeShadingNormal(vec3 geomN, vec2 uv)
{
    if (uHasNormalMap == 0)
        return geomN;

    vec3 T;
    if (dot(vTangent, vTangent) < 1e-6) {
        // Derivative-based cotangent frame for imported meshes without tangents.
        vec3 dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
        vec2 duv1 = dFdx(vTexCoord), duv2 = dFdy(vTexCoord);
        float det = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(det) < 1e-8) return geomN;
        T = normalize((dp1 * duv2.y - dp2 * duv1.y) / det);
    } else {
        T = normalize(vTangent);
    }
    T = normalize(T - dot(T, geomN) * geomN);

    vec3 B = cross(geomN, T);
    if (dot(vBitangent, vBitangent) > 1e-6 && dot(B, vBitangent) < 0.0)
        B = -B;

    vec3 tangentNormal = texture(uNormalMap, uv).xyz * 2.0 - 1.0;
    return normalize(mat3(T, B, geomN) * tangentNormal);
}

// Fixed disk pattern avoids frame-to-frame noise. Directional lights use
// angular radius * blocker/receiver separation, not perspective depth ratios.
const vec2 shadowDisk[16] = vec2[16](
    vec2(0.0,0.0), vec2(-0.326,-0.406), vec2(-0.840,-0.074),
    vec2(-0.696,0.457), vec2(-0.203,0.621), vec2(0.962,-0.195),
    vec2(0.473,-0.480), vec2(0.519,0.767), vec2(0.185,-0.893),
    vec2(0.507,0.064), vec2(0.896,0.412), vec2(-0.322,-0.933),
    vec2(-0.792,-0.586), vec2(-0.102,0.957), vec2(0.235,0.329),
    vec2(-0.455,0.125));

float directionalPCSS(int layer, vec3 p, float bias, vec2 texel)
{
    mat4 m = uCascadeLightSpaces[layer];
    // Norms of the orthographic projection rows convert normalized depth
    // to world units and world-space widths to UV units, respectively.
    float depthScale = 0.5 * length(vec3(m[0][2],m[1][2],m[2][2]));
    vec2 uvScale = 0.5 * vec2(length(vec3(m[0][0],m[1][0],m[2][0])),
                              length(vec3(m[0][1],m[1][1],m[2][1])));
    float angular = tan(radians(uShadowLightAngle));
    // Bounded search and filter footprints limit GPU cost and cascade leakage.
    vec2 searchRadius = clamp(8.0 * angular * uvScale, 2.0 * texel, 24.0 * texel);
    float blockerSum = 0.0;
    int blockers = 0;
    for (int i = 0; i < 16; ++i) {
        float d = texture(shadowMap, vec3(p.xy + shadowDisk[i]*searchRadius, float(layer))).r;
        if (d < p.z - bias) { blockerSum += d; ++blockers; }
    }
    if (blockers == 0) return 0.0;
    float gap = max(0.0, p.z - blockerSum / float(blockers)) / max(depthScale, 1e-6);
    vec2 radius = clamp(gap * angular * uvScale, texel, 24.0 * texel);
    float shadow = 0.0;
    for (int i = 0; i < 16; ++i) {
        float d = texture(shadowMap, vec3(p.xy + shadowDisk[i]*radius, float(layer))).r;
        shadow += (p.z - bias > d) ? 1.0 : 0.0;
    }
    return shadow / 16.0;
}

float sampleCascadePCF(int cascadeIdx, vec3 worldPos, vec3 N, vec3 L)
{
    vec4 lightSpacePos = uCascadeLightSpaces[cascadeIdx] * vec4(worldPos, 1.0);
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0)
        return 0.0;

    float cascadeBiasScale = (cascadeIdx == 0) ? 0.5 : ((cascadeIdx == 1) ? 1.0 : 1.8);
    float bias = max(0.006 * (1.0 - dot(N, L)), 0.0012) * cascadeBiasScale;
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0).xy);

    if (uEnablePCSS != 0)
        return directionalPCSS(cascadeIdx, projCoords, bias, texelSize);

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float pcfDepth = texture(
                shadowMap,
                vec3(projCoords.xy + vec2(x, y) * texelSize, float(cascadeIdx))
            ).r;
            shadow += (projCoords.z - bias) > pcfDepth ? 1.0 : 0.0;
        }
    }

    return shadow / 9.0;
}

float calcDirectionalShadow(vec3 worldPos, vec3 N, vec3 L)
{
    int cascadeIdx = NUM_CASCADES - 1;
    for (int i = 0; i < NUM_CASCADES; ++i)
    {
        if (vViewDepth < uCascadeSplits[i])
        {
            cascadeIdx = i;
            break;
        }
    }
    return sampleCascadePCF(cascadeIdx, worldPos, N, L);
}

float samplePointCubeShadow(samplerCube cubeMap, vec3 fragPos, vec3 lightPos, vec3 N, vec3 L)
{
    vec3 fragToLight = fragPos - lightPos;
    float currentDepth = length(fragToLight);
    if (currentDepth >= uPointShadowFarPlane)
        return 0.0;

    float viewDistance = length(viewPos - fragPos);
    float diskRadius = (1.0 + (viewDistance / uPointShadowFarPlane)) * 0.025;
    float bias = max(0.06 * (1.0 - dot(N, L)), 0.015);
    float shadow = 0.0;

    for (int i = 0; i < 20; ++i)
    {
        float closestDepth = texture(cubeMap, fragToLight + sampleOffsetDirections[i] * diskRadius).r;
        closestDepth *= uPointShadowFarPlane;
        if (currentDepth - bias > closestDepth)
            shadow += 1.0;
    }

    return shadow / 20.0;
}

float calcPointShadow(int index, vec3 fragPos, vec3 lightPos, vec3 N, vec3 L)
{
    if (index == 0)
        return samplePointCubeShadow(uPointShadowMap0, fragPos, lightPos, N, L);
    else if (index == 1)
        return samplePointCubeShadow(uPointShadowMap1, fragPos, lightPos, N, L);
    else if (index == 2)
        return samplePointCubeShadow(uPointShadowMap2, fragPos, lightPos, N, L);
    else if (index == 3)
        return samplePointCubeShadow(uPointShadowMap3, fragPos, lightPos, N, L);
    return 0.0;
}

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

mat3 materialFrame(vec3 N)
{
    vec3 T = vTangent - N * dot(N, vTangent);
    if (dot(T,T) < 1e-6) T = cross(abs(N.y) < 0.99 ? vec3(0,1,0) : vec3(1,0,0), N);
    T = normalize(T);
    vec3 B = cross(N,T);
    if (dot(B,vBitangent) < 0.0) B = -B;
    float c = cos(uAnisotropyRotation), s = sin(uAnisotropyRotation);
    return mat3(c*T+s*B, -s*T+c*B, N);
}
vec2 anisotropicAlpha(float roughness) {
    float a = roughness*roughness;
    float aspect = sqrt(1.0-0.9*abs(clamp(uAnisotropy,-1.0,1.0)));
    vec2 axes = clamp(vec2(a/aspect,a*aspect),vec2(0.002),vec2(1));
    return uAnisotropy < 0.0 ? axes.yx : axes;
}
float anisotropicSpecular(vec3 N, vec3 V, vec3 L, vec3 H, float roughness) {
    mat3 frame = materialFrame(N);
    vec3 h = transpose(frame)*H, v = transpose(frame)*V, l = transpose(frame)*L;
    vec2 a = anisotropicAlpha(roughness);
    float d = dot(h.xy/a,h.xy/a)+h.z*h.z;
    float D = 1.0/max(PI*a.x*a.y*d*d,1e-7);
    float vis = 0.5/max(l.z*length(vec3(a*v.xy,v.z))+v.z*length(vec3(a*l.xy,l.z)),1e-5);
    return D*vis;
}
float coatFresnel(float cosTheta) { return 0.04+0.96*pow(1.0-clamp(cosTheta,0.0,1.0),5.0); }
float sheenDistribution(float nh, float r) {
    float invR = 1.0/max(r*r,0.04);
    return (2.0+invR)*pow(max(1.0-nh*nh,0.0),0.5*invR)/(2.0*PI);
}
vec3 filmFresnel(float cosTheta, vec3 F0, vec3 originalF) {
    if (uIridescence <= 0.0 || uIridescenceThickness <= 0.0) return originalF;
    float n1 = clamp(uIridescenceIOR,1.0,2.5);
    float c0 = clamp(cosTheta,0.001,1.0);
    float c1 = sqrt(max(1.0-(1.0-c0*c0)/(n1*n1),0.0));
    vec3 sqrtF = sqrt(clamp(F0,0.0,0.95));
    vec3 n2 = (1.0+sqrtF)/(1.0-sqrtF);
    vec3 c2 = sqrt(max(vec3(1.0)-(1.0-c0*c0)/(n2*n2),vec3(0.0)));
    float rs01 = (c0-n1*c1)/(c0+n1*c1);
    float rp01 = (n1*c0-c1)/(n1*c0+c1);
    vec3 rs12 = (n1*c1-n2*c2)/max(n1*c1+n2*c2,vec3(1e-5));
    vec3 rp12 = (n2*c1-n1*c2)/max(n2*c1+n1*c2,vec3(1e-5));
    vec3 phase = 4.0*PI*n1*c1*clamp(uIridescenceThickness,0.0,2000.0)/vec3(650,510,475);
    vec3 sTerm = 2.0*rs01*rs12*cos(phase), pTerm = 2.0*rp01*rp12*cos(phase);
    vec3 Rs = (rs01*rs01+rs12*rs12+sTerm)/max(1.0+rs01*rs01*rs12*rs12+sTerm,vec3(1e-5));
    vec3 Rp = (rp01*rp01+rp12*rp12+pTerm)/max(1.0+rp01*rp01*rp12*rp12+pTerm,vec3(1e-5));
    return mix(originalF,clamp((Rs+Rp)*0.5,0.0,1.0),clamp(uIridescence,0.0,1.0));
}
vec3 evalPBR(
    vec3 N,
    vec3 V,
    vec3 L,
    vec3 radiance,
    vec3 albedo,
    float metallic,
    float roughness,
    vec3 F0,
    float transmission
)
{
    vec3 H = normalize(V + L);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    F = filmFresnel(dot(H,V),F0,F);

    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    float nv = max(dot(N,V),0.0);
    if (nv <= 0.0 || NdotL <= 0.0) return vec3(0);
    if (abs(uAnisotropy)>0.001) specular = anisotropicSpecular(N,V,L,H,roughness)*F;
    vec3 base = kD * albedo * (1.0 - transmission) / PI + specular;
    vec3 sheen = clamp(uSheenColor,0.0,1.0);
    float sheenMax = max(sheen.r,max(sheen.g,sheen.b));
    if (sheenMax > 0.0) {
        float D = sheenDistribution(max(dot(N,H),0.0),clamp(uSheenRoughness,0.04,1.0));
        float vis = 1.0/max(4.0*(nv+NdotL-nv*NdotL),0.0001);
        base = base*(1.0-0.35*sheenMax) + sheen*D*vis;
    }
    float coat = clamp(uClearcoat,0.0,1.0);
    if (coat > 0.0) {
        float r = clamp(uClearcoatRoughness,0.04,1.0);
        float Fc = coat*coatFresnel(dot(V,H));
        float coatLobe = distributionGGX(N,H,r)*geometrySmith(N,V,L,r)*Fc/denominator;
        base = base*(1.0-Fc)+vec3(coatLobe);
    }
    return base * radiance * NdotL;
}

vec3 evalToon(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float roughness)
{
    float NdotL = max(dot(N, L), 0.0);
    float bands = max(float(uToonBands), 1.0);
    float quantized = floor(NdotL * bands) / bands;
    quantized = mix(0.15, 1.0, quantized);

    vec3 H = normalize(V + L);
    float spec = pow(max(dot(N, H), 0.0), 32.0);
    float specBand = step(0.5, spec) * (1.0 - roughness) * 0.4;

    float rim = 1.0 - max(dot(N, V), 0.0);
    float rimBand = smoothstep(0.6, 0.65, rim) * uRimStrength * NdotL;

    return (albedo * quantized + vec3(specBand) + uRimColor * rimBand) * radiance;
}

// Positive eye-space depth for the renderer's perspective projection.
// Planar captures share the optical sampler; the C++ pass never binds both.
vec3 planarReflection(vec3 fallback, float roughness)
{
    if (uUsePlanar == 0) return fallback;
    vec4 clip = uPlanarVP * vec4(vWorldPos, 1.0);
    if (clip.w <= 0.0) return fallback;
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return fallback;
    float lod = clamp(roughness * roughness * uPlanarMaxLod, 0.0, uPlanarMaxLod);
    // Blend toward the prefiltered environment on very rough materials.
    return mix(textureLod(uTransmissionColor, uv, lod).rgb, fallback, smoothstep(0.55, 1.0, roughness));
}

float ssrLinearDepth(float depth)
{
    return uProjection[3][2] / (depth * 2.0 - 1.0 + uProjection[2][2]);
}

// A projected segment is linear in screen space, but eye depth and distance
// along the original ray must be reconstructed with reciprocal clip W.
// This avoids the uneven pixel spacing of world-distance stepping.
float ssrRayDepth(float s, float k0, float k1)
{
    return 1.0 / mix(k0, k1, s);
}

float ssrRayDistance(float s, float k0, float k1, float length)
{
    return length * s * k1 / mix(k0, k1, s);
}

bool ssrDepthAt(vec2 uv, out float depth)
{
    float d = textureLod(uTransmissionDepth, uv, 0.0).r;
    depth = ssrLinearDepth(d);
    return d < 0.999999;
}

// Soft confidence over a wider footprint, rather than a binary acceptance
// mask at a single pixel. Compare against the local depth slope so that an
// inclined but continuous surface is not treated as an object boundary.
float ssrSurfaceConfidence(vec2 uv, float depth)
{
    ivec2 size = textureSize(uTransmissionDepth, 0);
    ivec2 p = clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1);
    float confidence = 1.0;
    float tolerance = 0.025 + 0.006 * depth;
    for (int axis = 0; axis < 2; ++axis)
    {
        ivec2 v = axis == 0 ? ivec2(1, 0) : ivec2(0, 1);
        float a = texelFetch(uTransmissionDepth, clamp(p - v, ivec2(0), size - 1), 0).r;
        float b = texelFetch(uTransmissionDepth, clamp(p + v, ivec2(0), size - 1), 0).r;
        if (a >= 0.999999 || b >= 0.999999) return 0.0;
        float da = ssrLinearDepth(a) - depth;
        float db = ssrLinearDepth(b) - depth;
        confidence *= 1.0 - smoothstep(tolerance, tolerance * 3.0, abs(da + db));
        if (confidence <= 0.001) return 0.0;
        // Look farther from the hit to feather the silhouette over several pixels.
        for (int side = -1; side <= 1; side += 2)
        {
            float d = texelFetch(uTransmissionDepth, clamp(p + side * 3 * v, ivec2(0), size - 1), 0).r;
            float predicted = depth + 3.0 * (side < 0 ? da : db);
            float residual = abs(ssrLinearDepth(d) - predicted);
            float valid = d < 0.999999 ? 1.0 - smoothstep(tolerance * 2.0, tolerance * 6.0, residual) : 0.0;
            confidence *= mix(0.35, 1.0, valid);
        }
    }
    return confidence;
}

// Resolve a small reflection footprint without leaking foreground/background
// colors across a depth cliff. The wider roughness blur remains approximate.
vec3 ssrResolve(vec2 uv, float depth, float roughness, vec3 fallback)
{
    vec2 pixel = 1.0 / vec2(textureSize(uTransmissionDepth, 0));
    float lod = clamp(roughness * roughness * 12.0 + roughness * 2.0, 0.0, 5.0);
    float radius = 1.0 + roughness * 3.0;
    vec3 sum = textureLod(uTransmissionColor, uv, lod).rgb * 2.0;
    float weight = 2.0;
    float tolerance = 0.04 + depth * 0.012;
    for (int i = 0; i < 4; ++i)
    {
        vec2 axis = i < 2 ? vec2(1, 0) : vec2(0, 1);
        vec2 tap = uv + axis * (i % 2 == 0 ? radius : -radius) * pixel;
        if (any(lessThan(tap, vec2(0))) || any(greaterThan(tap, vec2(1)))) continue;
        float d;
        if (!ssrDepthAt(tap, d)) continue;
        float w = 1.0 - smoothstep(tolerance, tolerance * 3.0, abs(d - depth));
        sum += textureLod(uTransmissionColor, tap, lod).rgb * w;
        weight += w;
    }
    // Missing neighbors are evidence of an uncertain silhouette, not a reason
    // to stretch the remaining color into the missing region.
    return mix(fallback, sum / weight, mix(0.5, 1.0, (weight - 2.0) / 4.0));
}

vec3 screenReflection(vec3 N, vec3 R, float roughness, vec3 fallback)
{
    if (uUseSSR == 0 || roughness >= 0.65) return fallback;
    vec3 origin = (uView * vec4(vWorldPos, 1.0)).xyz;
    vec3 ray = normalize(mat3(uView) * R);
    origin += normalize(mat3(uView) * N) * max(0.035, -origin.z * 0.002);
    const float maxDistance = 18.0;
    float rayLength = maxDistance;
    // Clip against the near and far planes before projecting the endpoint.
    float nearDepth = ssrLinearDepth(0.0) * 1.01;
    float farDepth = ssrLinearDepth(1.0) * 0.999;
    if (ray.z > 0.00001) rayLength = min(rayLength, (-nearDepth - origin.z) / ray.z);
    if (ray.z < -0.00001) rayLength = min(rayLength, (-farDepth - origin.z) / ray.z);
    if (rayLength <= 0.09) return fallback;
    vec4 c0 = uProjection * vec4(origin, 1.0);
    vec4 c1 = uProjection * vec4(origin + ray * rayLength, 1.0);
    if (min(c0.w, c1.w) <= 0.0) return fallback;
    float k0 = 1.0 / c0.w, k1 = 1.0 / c1.w;
    vec2 uv0 = c0.xy * k0 * 0.5 + 0.5;
    vec2 uv1 = c1.xy * k1 * 0.5 + 0.5;
    if (any(lessThan(uv0, vec2(0))) || any(greaterThan(uv0, vec2(1)))) return fallback;
    vec2 duv = uv1 - uv0;
    float endS = 1.0;
    for (int axis = 0; axis < 2; ++axis)
    {
        if (duv[axis] > 0.000001) endS = min(endS, (0.9999 - uv0[axis]) / duv[axis]);
        if (duv[axis] < -0.000001) endS = min(endS, (0.0001 - uv0[axis]) / duv[axis]);
    }
    if (endS <= 0.0) return fallback;
    // Allocate the full sample budget over the visible projected ray instead
    // of wasting samples beyond the screen. Near-zero projected length is OK:
    // a ray pointing along the view axis can still cross depth.
    int steps = clamp(uSSRSteps, 8, 64);
    float previousS = 0.0;
    float sceneDepth;
    bool geometry = ssrDepthAt(uv0, sceneDepth);
    float previousDelta = geometry ? ssrRayDepth(0.0, k0, k1) - sceneDepth : -1.0;
    for (int i = 1; i <= 64; ++i)
    {
        if (i > steps) break;
        float s = endS * float(i) / float(steps);
        vec2 uv = uv0 + duv * s;
        geometry = ssrDepthAt(uv, sceneDepth);
        float delta = geometry ? ssrRayDepth(s, k0, k1) - sceneDepth : -1.0;
        if (geometry && delta >= 0.0 && previousDelta < 0.0)
        {
            float lo = previousS, hi = s;
            for (int j = 0; j < 7; ++j)
            {
                float mid = (lo + hi) * 0.5;
                float d;
                bool valid = ssrDepthAt(uv0 + duv * mid, d);
                if (valid && ssrRayDepth(mid, k0, k1) >= d) hi = mid;
                else lo = mid;
            }
            uv = uv0 + duv * hi;
            geometry = ssrDepthAt(uv, sceneDepth);
            float rayDepth = ssrRayDepth(hi, k0, k1);
            float t = ssrRayDistance(hi, k0, k1, rayLength);
            delta = rayDepth - sceneDepth;
            float thickness = 0.045 + 0.006 * rayDepth;
            if (geometry && t > 0.09 && delta >= 0.0 && delta < thickness)
            {
                float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
                float confidence = smoothstep(0.015, 0.16, edge)
                    * (1.0 - smoothstep(0.30, 0.65, roughness))
                    * (1.0 - smoothstep(8.0, maxDistance, t))
                    * smoothstep(0.09, 0.30, t)
                    * (1.0 - smoothstep(thickness * 0.25, thickness, delta));
                confidence *= ssrSurfaceConfidence(uv, sceneDepth);
                if (confidence > 0.001)
                    return mix(fallback, ssrResolve(uv, sceneDepth, roughness, fallback), confidence);
                // A rejected silhouette is not a trusted hit; continue tracing.
            }
            // Restore the coarse sample's delta for the next interval. The
            // refined hit may lie on a different depth layer.
            float coarseDepth;
            bool coarseValid = ssrDepthAt(uv0 + duv * s, coarseDepth);
            delta = coarseValid ? ssrRayDepth(s, k0, k1) - coarseDepth : -1.0;
        }
        previousS = s;
        previousDelta = delta;
    }
    return fallback;
}

// Local probe occupies the unused fourth point-shadow cubemap sampler.
// Intersect the ray with the box from the shaded position, then re-center
// the lookup at the capture origin. Edge distance feathers to global IBL.
vec3 localReflection(vec3 position, vec3 ray, float roughness, vec3 fallback)
{
    if (uUseProbe == 0) return fallback;
    vec3 edge = min(position - uProbeMin, uProbeMax - position);
    float distanceToEdge = min(edge.x, min(edge.y, edge.z));
    if (distanceToEdge <= 0.0) return fallback;
    vec3 safeRay = vec3(ray.x >= 0.0 ? max(ray.x, 1e-5) : min(ray.x, -1e-5),
                        ray.y >= 0.0 ? max(ray.y, 1e-5) : min(ray.y, -1e-5),
                        ray.z >= 0.0 ? max(ray.z, 1e-5) : min(ray.z, -1e-5));
    vec3 farT = max((uProbeMin - position) / safeRay, (uProbeMax - position) / safeRay);
    float t = min(farT.x, min(farT.y, farT.z));
    vec3 direction = position + ray * t - uProbeCenter;
    vec3 local = textureLod(uPointShadowMap3, direction, roughness * MAX_REFLECTION_LOD).rgb;
    return mix(fallback, local, smoothstep(0.0, max(uProbeBlend, 1e-4), distanceToEdge));
}

vec3 evalIBL(vec3 N, vec3 V, vec3 albedo, float metallic, float roughness, float ao, float screenAO, vec3 F0, float transmission)
{
    vec3 irradiance = texture(uIrradianceMap, N).rgb;

    if (uShadingMode != 0)
        return irradiance * albedo * ao * screenAO * uIBLIntensity;

    float NdotV = max(dot(N, V), 0.0);
    vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
    F = filmFresnel(NdotV,F0,F);
    vec3 kS = F;
    vec3 kD = (1.0 - kS) * (1.0 - metallic);

    vec3 diffuse = irradiance * albedo;

    vec3 R = reflect(-V, N);
    if (abs(uAnisotropy)>0.001) {
        mat3 frame = materialFrame(N);
        vec3 axis = uAnisotropy > 0.0 ? frame[1] : frame[0];
        vec3 tangent = cross(axis,V);
        if(dot(tangent,tangent)>1e-6) {
            vec3 bent = normalize(cross(tangent,axis));
            R = reflect(-V,normalize(mix(N,bent,abs(uAnisotropy)*roughness)));
        }
    }
    vec3 prefilteredColor = textureLod(uPrefilterMap, R, roughness * MAX_REFLECTION_LOD).rgb;
    vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
    vec3 fallback = localReflection(vWorldPos, R, roughness, prefilteredColor * uIBLIntensity);
    vec3 reflected = uUsePlanar != 0 ? planarReflection(fallback, roughness) :
        screenReflection(N, R, roughness, fallback);
    vec3 specFactor = F * brdf.x + brdf.y;
    vec3 specular = reflected * specFactor;
    vec3 diffuseTerm = kD * diffuse * screenAO * (1.0-transmission)*uIBLIntensity;
    vec3 extra = vec3(0);
    vec3 sheen = clamp(uSheenColor,0.0,1.0);
    float sheenMax = max(sheen.r,max(sheen.g,sheen.b));
    if (sheenMax > 0.0) {
        float scale = 1.0-0.35*sheenMax;
        diffuseTerm *= scale; specular *= scale; specFactor *= scale;
        extra += sheen*irradiance*uIBLIntensity*screenAO*pow(1.0-NdotV,2.0)*0.35;
    }
    float coat = clamp(uClearcoat,0.0,1.0);
    if (coat > 0.0) {
        float r = clamp(uClearcoatRoughness,0.04,1.0);
        float Fc = coat*coatFresnel(NdotV);
        diffuseTerm *= 1.0-Fc; specular *= 1.0-Fc; specFactor *= 1.0-Fc; extra *= 1.0-Fc;
        vec3 coatRay = reflect(-V,N);
        vec3 coatEnv = localReflection(vWorldPos,coatRay,r,textureLod(uPrefilterMap,coatRay,r*MAX_REFLECTION_LOD).rgb*uIBLIntensity);
        if (uUsePlanar != 0) coatEnv = planarReflection(coatEnv,r);
        vec2 coatBrdf = texture(uBrdfLUT,vec2(NdotV,r)).rg;
        extra += coatEnv*coat*(coatFresnel(NdotV)*coatBrdf.x+coatBrdf.y);
    }
    if (uDedicatedSSR != 0) {
        // Anisotropic lobes use their bent reflection direction in the main pass;
        // the dedicated trace uses the geometric normal as a stable approximation.
        SSRNormal = vec4(normalize(mat3(uView)*N), uUsePlanar != 0 ? -roughness : roughness);
        SSRFallback = vec4(specular * ao, 0.0);
        SSRFactor = vec4(specFactor * ao, 0.0);
    }

    return (diffuseTerm + specular + extra) * ao;
}

// Single-interface screen-space approximation, with a roughness-filtered
// opaque HDR snapshot and a prefiltered environment fallback at screen edges.
vec3 sampleTransmission(vec3 N, vec3 V, float ior, float path, float roughness)
{
    vec3 ray = refract(-V, N, 1.0 / ior);
    if (dot(ray, ray) < 1e-6) ray = reflect(-V, N);
    vec4 projected = uTransmissionVP * vec4(vWorldPos + ray * path, 1.0);
    vec3 fallback = textureLod(uPrefilterMap, ray, roughness * MAX_REFLECTION_LOD).rgb * uIBLIntensity;
    if (projected.w <= 0.0) return fallback;
    vec2 uv = projected.xy / projected.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return fallback;
    // Avoid sampling opaque foreground objects closer than the glass entry.
    if (texture(uTransmissionDepth, uv).r + 0.0001 < gl_FragCoord.z) return fallback;
    float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
    float maxLod = floor(log2(float(max(textureSize(uTransmissionColor, 0).x,
                                       textureSize(uTransmissionColor, 0).y))));
    vec3 screen = textureLod(uTransmissionColor, uv, roughness * min(maxLod, 7.0)).rgb;
    return mix(fallback, screen, smoothstep(0.0, 0.035, edge));
}

void main()
{
    SSRNormal = vec4(0); SSRFallback = vec4(0); SSRFactor = vec4(0);
    vec3 geomN = normalize(vNormal);
    if (!gl_FrontFacing) geomN = -geomN;
    vec3 V = normalize(viewPos - vWorldPos);
    vec2 materialUV = parallaxUV(vTexCoord, V, geomN);
    vec4 texAlbedo = (uHasAlbedoMap != 0)
        ? texture(uAlbedoMap, materialUV)
        : vec4(1.0);
    vec3 albedo = texAlbedo.rgb * uAlbedo;
    if (uTextureSplatting > 0.0) {
        float slope=1.0-clamp(geomN.y,0.0,1.0);
        float rock=smoothstep(0.28,0.72,slope);
        float snow=smoothstep(10.0,18.0,vWorldPos.y)*(1.0-rock);
        vec3 grass=vec3(0.19,0.30,0.10), stone=vec3(0.34,0.32,0.28), snowColor=vec3(0.78,0.82,0.86);
        albedo=mix(albedo,mix(grass,stone,rock),uTextureSplatting);
        albedo=mix(albedo,snowColor,snow*uTextureSplatting);
    }
    if (uInteriorMapping > 0.0) {
        // Procedural box-room parallax approximation for window/interior surfaces.
        vec2 cell=fract(materialUV*4.0);
        float roomBand=step(0.08,cell.x)*step(cell.x,0.92)*step(0.08,cell.y)*step(cell.y,0.92);
        float floorBand=step(0.72,cell.y);
        vec3 room=mix(vec3(0.035,0.045,0.065),vec3(0.22,0.16,0.10),floorBand);
        room *= exp(-max(uInteriorDepth,0.0)*0.08);
        float windowLight=0.35+0.65*step(0.5,fract(floor(materialUV.x*4.0)*0.37+floor(materialUV.y*4.0)*0.19));
        albedo=mix(albedo,room*windowLight,roomBand*uInteriorMapping);
    }
    if (uAlphaCutoff >= 0.0 && texAlbedo.a < uAlphaCutoff) discard;
    float alpha = uAlphaCutoff >= 0.0 ? 1.0 : clamp(uOpacity * texAlbedo.a, 0.0, 1.0);

    float metallic = uMetallic;
    float roughness = uRoughness;
    if (uHasMetallicRoughnessMap != 0)
    {
        vec3 mr = texture(uMetallicRoughnessMap, materialUV).rgb;
        roughness *= mr.g;
        metallic *= mr.b;
    }
    metallic = clamp(metallic, 0.0, 1.0);
    if (uProceduralRoughness > 0.0) {
        float grain=fract(sin(dot(floor(vWorldPos.xz*37.0),vec2(12.9898,78.233)))*43758.5453);
        roughness*=mix(0.78,1.22,grain)*uProceduralRoughness + (1.0-uProceduralRoughness);
    }
    float clampedRoughness = clamp(roughness, 0.04, 1.0);

    float ao = uAO;
    if (uHasAOMap != 0)
        ao *= texture(uAOMap, materialUV).r;

    vec3 emissive = uEmissive;
    if (uHasEmissiveMap != 0)
        emissive *= texture(uEmissiveMap, materialUV).rgb;

    vec3 N = computeShadingNormal(geomN, materialUV);

    if (uDebugView == 1)
    {
        FragColor = vec4(N * 0.5 + 0.5, 1.0);
        BrightColor = vec4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    float transmission = (uUseTransmission != 0 && uShadingMode == 0)
        ? clamp(uTransmission, 0.0, 1.0) * (1.0 - metallic) : 0.0;
    float ior = clamp(uIOR, 1.0, 3.0);
    float dielectricF0 = pow((ior - 1.0) / (ior + 1.0), 2.0);
    vec3 F0 = mix(vec3(transmission > 0.0 ? dielectricF0 : 0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    vec3 dirL = normalize(-directionalLight.direction);
    float dirShadow = uProbeCapture != 0 ? 0.0 : calcDirectionalShadow(vWorldPos, geomN, dirL);
    vec3 dirRadiance = directionalLight.color * directionalLight.intensity * (1.0 - dirShadow);

    if (uShadingMode == 0) {
        Lo += evalPBR(N, V, dirL, dirRadiance, albedo, metallic, clampedRoughness, F0, transmission);
        if (uSubsurface > 0.0)
            Lo += albedo * dirRadiance * clamp(uSubsurface,0.0,1.0) * pow(max(dot(-N,dirL)*0.5+0.5,0.0),2.0) * 0.18;
    } else {
        Lo += evalToon(N, V, dirL, dirRadiance, albedo, clampedRoughness);
    }

    for (int i = 0; i < numPointLights; ++i)
    {
        vec3 toLight = pointLights[i].position - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);
        float attenuation = 1.0 / (dist * dist + 1.0);
        float ptShadow = (pointLights[i].castsShadow != 0)
            ? calcPointShadow(i, vWorldPos, pointLights[i].position, geomN, L)
            : 0.0;
        vec3 radiance = pointLights[i].color * pointLights[i].intensity * attenuation * (1.0 - ptShadow);

        if (uShadingMode == 0) {
            Lo += evalPBR(N, V, L, radiance, albedo, metallic, clampedRoughness, F0, transmission);
            if (uSubsurface > 0.0)
                Lo += albedo * radiance * clamp(uSubsurface,0.0,1.0) * pow(max(dot(-N,L)*0.5+0.5,0.0),2.0) * 0.18;
        } else {
            Lo += evalToon(N, V, L, radiance, albedo, clampedRoughness);
        }
    }

    float screenAO = uUseScreenAO != 0 ? texture(uScreenAO, gl_FragCoord.xy / vec2(uViewportWidth,uViewportHeight)).r : 1.0;
    vec3 ambient = evalIBL(N, V, albedo, metallic, clampedRoughness, ao, screenAO, F0, transmission);
    vec3 color = ambient + Lo + emissive;

    if (transmission > 0.0)
    {
        vec3 ray = refract(-V, N, 1.0 / ior);
        float path = max(uThickness, 0.0) / max(abs(dot(ray, N)), 0.25);
        vec3 transmitted = sampleTransmission(N, V, ior, path, clampedRoughness);
        float spread = clamp(uDispersion, 0.0, 0.25);
        if (spread > 0.0)
        {
            transmitted.r = sampleTransmission(N, V, max(1.0, ior - spread), path, clampedRoughness).r;
            transmitted.b = sampleTransmission(N, V, min(3.0, ior + spread), path, clampedRoughness).b;
        }
        vec3 attenuation = pow(clamp(uAttenuationColor, vec3(0.001), vec3(1.0)),
                               vec3(path / max(uAttenuationDistance, 0.001)));
        vec3 F = fresnelSchlick(max(dot(N, V), 0.0), F0);
        color += transmitted * attenuation * (1.0 - F) * transmission;
        // Background already included in color; do not alpha blend it twice.
        alpha = clamp(uOpacity * texAlbedo.a, 0.0, 1.0);
    }
    else if (uTransmission > 0.0)
        alpha *= 1.0 - 0.72 * clamp(uTransmission, 0.0, 1.0);

    FragColor = vec4(color, alpha);

    float luminance = dot(color * alpha, vec3(0.2126, 0.7152, 0.0722));
    // The bloom target's alpha channel doubles as a per-pixel SSS material mask.
    // Bloom extraction consumes RGB only; the compute diffusion pass consumes A.
    BrightColor = (luminance > uBloomThreshold)
        ? vec4(color * alpha, clamp(uSubsurface, 0.0, 1.0))
        : vec4(0.0, 0.0, 0.0, clamp(uSubsurface, 0.0, 1.0));
}
