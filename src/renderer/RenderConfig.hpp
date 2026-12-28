#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <string>

enum class ShadingMode : int
{
    PBR = 0,
    Toon = 1
};

enum class DebugViewMode : int
{
    None = 0,
    Normals = 1,
    ShadowMap = 2,
    HDRColor = 3,
    BloomBright = 4,
    AmbientOcclusion = 5
};

struct RenderConfig
{
    std::string qualityPreset = "low";
    ShadingMode shadingMode = ShadingMode::PBR;
    float exposure = 1.0f;
    float iblIntensity = 1.0f;
    bool enableSSAO = false;
    int ssaoPercent = 100; // geometry buffer scale; AO buffer is half of this
    int ssaoSamples = 16;
    bool profileGPU = false;
    bool enableTransmission = true; // only affects explicitly transmissive materials
    bool enableSSR = false; // optional second opaque shading pass
    int ssrSteps = 32;
    bool enableDedicatedSSR = false;
    bool enableTemporalSSR = false;
    bool enableProbes = false; // cached local specular reflection
    int probeSize = 128;
    bool enablePlanar = false;
    int planarPercent = 100; // capture resolution relative to main framebuffer
    bool enableFXAA = false;
    bool enablePCSS = false;
    float shadowLightAngle = 2.0f; // angular radius in degrees
    float ssaoRadius = 0.6f;
    float ssaoStrength = 1.0f;
    bool enableSkybox = true;
    bool enableBloom = true;
    bool bloomPyramid = false;
    int bloomLevels = 5;
    float bloomThreshold = 1.0f;
    float bloomStrength = 0.12f;
    bool enableOutlines = false;
    float outlineWidth = 0.025f;
    glm::vec3 outlineColor = glm::vec3(0.04f, 0.04f, 0.07f);
    int toonBands = 4;
    bool enablePosterize = false;
    float posterizeLevels = 10.0f;
    bool enableWireframe = false;
    DebugViewMode debugView = DebugViewMode::None;

    static RenderConfig realisticPreset()
    {
        RenderConfig cfg;
        cfg.shadingMode = ShadingMode::PBR;
        cfg.exposure = 1.0f;
        cfg.iblIntensity = 1.0f;
        cfg.enableSkybox = true;
        cfg.enableBloom = true;
        cfg.bloomThreshold = 1.0f;
        cfg.bloomStrength = 0.12f;
        cfg.enableOutlines = false;
        cfg.enablePosterize = false;
        return cfg;
    }

    static RenderConfig stylizedPreset()
    {
        RenderConfig cfg;
        cfg.shadingMode = ShadingMode::Toon;
        cfg.exposure = 1.05f;
        cfg.iblIntensity = 0.35f;
        cfg.enableSkybox = false;
        cfg.enableBloom = false;
        cfg.enableOutlines = true;
        cfg.outlineWidth = 0.005f;
        cfg.outlineColor = glm::vec3(0.01f, 0.01f, 0.02f);
        cfg.toonBands = 3;
        cfg.enablePosterize = true;
        cfg.posterizeLevels = 10.0f;
        return cfg;
    }

    // Quality changes budgets only; it never silently enables effects.
    bool applyQualityPreset(const std::string& name)
    {
        if (name == "low") { qualityPreset=name; ssaoPercent=50; ssaoSamples=8; ssrSteps=8; planarPercent=50; probeSize=64; bloomLevels=3; }
        else if (name == "medium") { qualityPreset=name; ssaoPercent=75; ssaoSamples=12; ssrSteps=16; planarPercent=75; probeSize=128; bloomLevels=4; }
        else if (name == "high") { qualityPreset=name; ssaoPercent=100; ssaoSamples=16; ssrSteps=32; planarPercent=100; probeSize=256; bloomLevels=5; }
        else if (name == "ultra") { qualityPreset=name; ssaoPercent=100; ssaoSamples=16; ssrSteps=64; planarPercent=100; probeSize=256; bloomLevels=6; }
        else return false;
        return true;
    }

    void applyStylePreset(ShadingMode mode)
    {
        const std::string quality = qualityPreset;
        const bool ssao = enableSSAO;
        const int aoPercent = ssaoPercent, aoSamples = ssaoSamples;
        const bool profile = profileGPU;
        const bool transmission = enableTransmission;
        const bool ssr = enableSSR;
        const int steps = ssrSteps;
        const bool dedicatedSSR = enableDedicatedSSR;
        const bool temporalSSR = enableTemporalSSR;
        const bool probes = enableProbes;
        const int probeRes = probeSize;
        const bool planar = enablePlanar;
        const int planarRes = planarPercent;
        const bool fxaa = enableFXAA;
        const bool pcss = enablePCSS;
        const float lightAngle = shadowLightAngle;
        const bool pyramid = bloomPyramid;
        const int levels = bloomLevels;
        const float radius = ssaoRadius, strength = ssaoStrength;
        const bool wireframe = enableWireframe;
        const DebugViewMode debug = debugView;
        *this = (mode == ShadingMode::Toon) ? stylizedPreset() : realisticPreset();
        qualityPreset = quality;
        enableWireframe = wireframe;
        enableSSAO = ssao;
        ssaoPercent = aoPercent; ssaoSamples = aoSamples; profileGPU = profile;
        enableTransmission = transmission;
        enableSSR = ssr;
        ssrSteps = steps;
        enableDedicatedSSR = dedicatedSSR;
        enableTemporalSSR = temporalSSR;
        enableProbes = probes;
        probeSize = probeRes;
        enablePlanar = planar;
        planarPercent = planarRes;
        enableFXAA = fxaa;
        enablePCSS = pcss;
        shadowLightAngle = lightAngle;
        bloomPyramid = pyramid;
        bloomLevels = levels;
        ssaoRadius = radius;
        ssaoStrength = strength;
        debugView = debug;
    }

    bool validate(std::string* outReason = nullptr) const
    {
        if (ssaoPercent < 50 || ssaoPercent > 100 || ssaoSamples < 4 || ssaoSamples > 16 || (probeSize != 64 && probeSize != 128 && probeSize != 256) || planarPercent < 25 || planarPercent > 100 || ssrSteps < 8 || ssrSteps > 64 || !(shadowLightAngle >= 0.1f && shadowLightAngle <= 8.0f) || bloomLevels < 1 || bloomLevels > 6 || ssaoRadius <= 0.0f || ssaoStrength < 0.0f || exposure <= 0.0f || bloomThreshold < 0.0f || bloomStrength < 0.0f ||
            outlineWidth < 0.0f || toonBands < 1 || posterizeLevels < 1.0f)
        {
            if (outReason)
                *outReason = "RenderConfig has out-of-range rendering parameters";
            return false;
        }
        return true;
    }

    void sanitize()
    {
        ssrSteps = std::clamp(ssrSteps, 8, 64);
        ssaoPercent = std::clamp(ssaoPercent,50,100);
        ssaoSamples = std::clamp(ssaoSamples,4,16);
        probeSize = probeSize <= 64 ? 64 : (probeSize <= 128 ? 128 : 256);
        planarPercent = std::clamp(planarPercent, 25, 100);
        shadowLightAngle = (shadowLightAngle >= 0.1f && shadowLightAngle <= 8.0f) ? shadowLightAngle : 2.0f;
        bloomLevels = std::clamp(bloomLevels, 1, 6);
        ssaoRadius = std::clamp(ssaoRadius, 0.01f, 10.0f);
        ssaoStrength = std::clamp(ssaoStrength, 0.0f, 3.0f);
        exposure = std::clamp(exposure, 0.05f, 10.0f);
        iblIntensity = std::max(0.0f, iblIntensity);
        bloomThreshold = std::max(0.0f, bloomThreshold);
        bloomStrength = std::clamp(bloomStrength, 0.0f, 1.0f);
        outlineWidth = std::max(0.0f, outlineWidth);
        toonBands = std::max(1, toonBands);
        posterizeLevels = std::max(1.0f, posterizeLevels);
    }
};

struct MaterialParams
{
    glm::vec3 albedo = glm::vec3(0.85f);
    float metallic = 0.2f;
    float roughness = 0.35f;
    float ao = 1.0f;
    glm::vec3 rimColor = glm::vec3(1.0f, 0.9f, 0.75f);
    float rimStrength = 0.4f;
    glm::vec3 emissive = glm::vec3(0.0f);
    float opacity = 1.0f;
    bool doubleSided = false;

    // Appended to preserve existing aggregate material initializers.
    float transmission = 0.0f; // fraction of dielectric diffuse light transmitted
    float ior = 1.5f;
    float thickness = 0.5f; // approximate path length in scene units
    glm::vec3 attenuationColor{1.0f}; // transmittance at attenuationDistance
    float attenuationDistance = 1.0f;
    float dispersion = 0.0f; // red/blue IOR offset around green

    bool planarReflection = false; // opt-in horizontal reflector at world y=0
    float clearcoat = 0.0f;
    float clearcoatRoughness = 0.12f;
    float anisotropy = 0.0f;
    float anisotropyRotation = 0.0f; // radians
    glm::vec3 sheenColor{0.0f};
    float sheenRoughness = 0.5f;
    float iridescence = 0.0f;
    float iridescenceIOR = 1.3f;
    float iridescenceThickness = 400.0f; // nanometers

    float alphaCutoff = -1.0f; // negative disables alpha testing
    float parallaxScale = 0.0f; // requires a height/displacement texture
    float subsurface = 0.0f; // thin-material wrap-light approximation
    float interiorMapping = 0.0f; // procedural room-box effect for window surfaces
    float interiorDepth = 3.0f;
    float textureSplatting = 0.0f; // terrain height/slope blend
    float proceduralRoughness = 0.0f;

    bool isTransmissive() const { return transmission > 0.0f; }
    bool isTransparent() const { return opacity < 0.999f || isTransmissive(); }
};
