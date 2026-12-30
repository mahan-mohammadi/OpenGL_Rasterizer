#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <string>

enum class ShadingMode : int
{
    PBR = 0,
    Toon = 1
};

enum class ToneMapMode : int
{
    ACES = 0,
    AgX = 1
};

enum class ColorGradePreset : int
{
    Neutral = 0,
    TealOrange = 1,
    MoodyFilm = 2,
    GoldenHour = 3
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
    ShadingMode shadingMode = ShadingMode::PBR;
    ToneMapMode toneMapMode = ToneMapMode::ACES;
    float exposure = 0.88f;
    float iblIntensity = 0.62f;
    bool enableMultiScatterIBL = true;
    bool enableVSync = false;

    // Shadows
    int shadowResolution = 2048;
    int pointShadowResolution = 512;
    float pointShadowFarPlane = 30.0f;
    bool enablePCSS = false;
    float shadowLightAngle = 0.55f; // physical solar angular diameter (~0.53 deg)
    float cascadeBlend = 0.12f;     // fraction of cascade range blended across seam
    bool enableContactShadows = true;
    float contactShadowLength = 0.45f;

    // SSAO
    bool enableSSAO = true;
    int ssaoPercent = 100;
    int ssaoSamples = 16;
    float ssaoRadius = 1.65f;
    float ssaoStrength = 1.45f;

    // Reflections & Transmission
    bool profileGPU = false;
    bool enableTransmission = true;
    bool enableSSR = false;
    int ssrSteps = 32;
    bool enableDedicatedSSR = false;
    bool enableTemporalSSR = false;
    bool enableProbes = false;
    int probeSize = 128;
    bool enablePlanar = false;
    int planarPercent = 100;

    // Post-processing
    bool enableFXAA = false;
    bool enableSkybox = true;
    bool enableBloom = true;
    bool bloomPyramid = false;
    int bloomLevels = 5;
    float bloomThreshold = 1.35f;
    float bloomStrength = 0.06f;
    bool enableGodRays = false;
    float godRayIntensity = 0.25f;
    float godRayDecay = 0.94f;
    bool enableAnamorphic = false;
    float anamorphicStrength = 0.35f;
    bool enableMotionBloom = false;
    float motionBloomStrength = 0.25f;

    // Color grading
    ColorGradePreset colorGradePreset = ColorGradePreset::Neutral;
    float contrast = 1.08f;
    float saturation = 0.94f;
    float colorTemp = 0.04f; // -1 cool .. +1 warm
    float vignette = 0.12f;

    // Atmosphere & Volumetric Clouds
    bool enableAtmosphere = false;
    float rayleighScale = 1.05f;
    float mieScale = 0.72f;
    float aerialPerspective = 0.22f;
    bool enableClouds = false;
    float cloudCoverage = 0.50f;
    float cloudDensity = 0.65f;
    int cloudSteps = 24;

    // Volumetric Smoke & Particles
    bool enableVolumetricSmoke = true;
    bool enableParticles = true;

    // Stylized / Debug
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
        cfg.toneMapMode = ToneMapMode::ACES;
        cfg.exposure = 0.88f;
        cfg.iblIntensity = 0.62f;
        cfg.enableSSAO = true;
        cfg.ssaoRadius = 1.65f;
        cfg.ssaoStrength = 1.45f;
        cfg.shadowLightAngle = 0.55f;
        cfg.enableContactShadows = true;
        cfg.contactShadowLength = 0.45f;
        cfg.enableSkybox = true;
        cfg.enableBloom = true;
        cfg.bloomThreshold = 1.35f;
        cfg.bloomStrength = 0.06f;
        cfg.contrast = 1.08f;
        cfg.saturation = 0.94f;
        cfg.colorTemp = 0.04f;
        cfg.vignette = 0.12f;
        cfg.aerialPerspective = 0.22f;
        cfg.rayleighScale = 1.05f;
        cfg.mieScale = 0.72f;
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
        if (name == "low") {
            ssaoPercent = 50; ssaoSamples = 8; ssrSteps = 8; planarPercent = 50; probeSize = 64; bloomLevels = 3;
            shadowResolution = 1024; pointShadowResolution = 256; cloudSteps = 12;
        }
        else if (name == "medium") {
            ssaoPercent = 75; ssaoSamples = 12; ssrSteps = 16; planarPercent = 75; probeSize = 128; bloomLevels = 4;
            shadowResolution = 2048; pointShadowResolution = 512; cloudSteps = 20;
        }
        else if (name == "high") {
            ssaoPercent = 100; ssaoSamples = 16; ssrSteps = 32; planarPercent = 100; probeSize = 256; bloomLevels = 5;
            shadowResolution = 2048; pointShadowResolution = 512; cloudSteps = 32;
        }
        else if (name == "ultra") {
            ssaoPercent = 100; ssaoSamples = 16; ssrSteps = 64; planarPercent = 100; probeSize = 256; bloomLevels = 6;
            shadowResolution = 4096; pointShadowResolution = 1024; cloudSteps = 48;
        }
        else return false;
        return true;
    }

    void applyStylePreset(ShadingMode mode)
    {
        const RenderConfig prev = *this;
        *this = (mode == ShadingMode::Toon) ? stylizedPreset() : realisticPreset();
        toneMapMode = prev.toneMapMode;
        enableMultiScatterIBL = prev.enableMultiScatterIBL;
        enableVSync = prev.enableVSync;
        shadowResolution = prev.shadowResolution;
        pointShadowResolution = prev.pointShadowResolution;
        pointShadowFarPlane = prev.pointShadowFarPlane;
        cascadeBlend = prev.cascadeBlend;
        enableContactShadows = prev.enableContactShadows;
        contactShadowLength = prev.contactShadowLength;
        enableWireframe = prev.enableWireframe;
        enableSSAO = prev.enableSSAO;
        ssaoPercent = prev.ssaoPercent; ssaoSamples = prev.ssaoSamples;
        ssaoRadius = prev.ssaoRadius; ssaoStrength = prev.ssaoStrength;
        profileGPU = prev.profileGPU;
        enableTransmission = prev.enableTransmission;
        enableSSR = prev.enableSSR; ssrSteps = prev.ssrSteps;
        enableDedicatedSSR = prev.enableDedicatedSSR; enableTemporalSSR = prev.enableTemporalSSR;
        enableProbes = prev.enableProbes; probeSize = prev.probeSize;
        enablePlanar = prev.enablePlanar; planarPercent = prev.planarPercent;
        enableFXAA = prev.enableFXAA;
        enablePCSS = prev.enablePCSS; shadowLightAngle = prev.shadowLightAngle;
        bloomPyramid = prev.bloomPyramid; bloomLevels = prev.bloomLevels;
        enableGodRays = prev.enableGodRays; godRayIntensity = prev.godRayIntensity; godRayDecay = prev.godRayDecay;
        enableAnamorphic = prev.enableAnamorphic; anamorphicStrength = prev.anamorphicStrength;
        enableMotionBloom = prev.enableMotionBloom; motionBloomStrength = prev.motionBloomStrength;
        colorGradePreset = prev.colorGradePreset;
        contrast = prev.contrast; saturation = prev.saturation; colorTemp = prev.colorTemp; vignette = prev.vignette;
        enableAtmosphere = prev.enableAtmosphere;
        rayleighScale = prev.rayleighScale; mieScale = prev.mieScale; aerialPerspective = prev.aerialPerspective;
        enableClouds = prev.enableClouds; cloudCoverage = prev.cloudCoverage; cloudDensity = prev.cloudDensity; cloudSteps = prev.cloudSteps;
        enableVolumetricSmoke = prev.enableVolumetricSmoke;
        enableParticles = prev.enableParticles;
        debugView = prev.debugView;
    }

    bool validate(std::string* outReason = nullptr) const
    {
        if (ssaoPercent < 50 || ssaoPercent > 100 || ssaoSamples < 4 || ssaoSamples > 16 ||
            (probeSize != 64 && probeSize != 128 && probeSize != 256) ||
            planarPercent < 25 || planarPercent > 100 || ssrSteps < 8 || ssrSteps > 64 ||
            !(shadowLightAngle >= 0.1f && shadowLightAngle <= 8.0f) ||
            bloomLevels < 1 || bloomLevels > 6 || ssaoRadius <= 0.0f || ssaoStrength < 0.0f ||
            exposure <= 0.0f || bloomThreshold < 0.0f || bloomStrength < 0.0f ||
            outlineWidth < 0.0f || toonBands < 1 || posterizeLevels < 1.0f ||
            shadowResolution < 256 || shadowResolution > 8192 ||
            pointShadowResolution < 128 || pointShadowResolution > 2048 ||
            pointShadowFarPlane < 1.0f || cloudSteps < 4 || cloudSteps > 96)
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
        ssaoPercent = std::clamp(ssaoPercent, 50, 100);
        ssaoSamples = std::clamp(ssaoSamples, 4, 16);
        probeSize = probeSize <= 64 ? 64 : (probeSize <= 128 ? 128 : 256);
        planarPercent = std::clamp(planarPercent, 25, 100);
        shadowResolution = std::clamp(shadowResolution, 256, 8192);
        pointShadowResolution = std::clamp(pointShadowResolution, 128, 2048);
        pointShadowFarPlane = std::clamp(pointShadowFarPlane, 1.0f, 500.0f);
        shadowLightAngle = (shadowLightAngle >= 0.1f && shadowLightAngle <= 8.0f) ? shadowLightAngle : 2.0f;
        cascadeBlend = std::clamp(cascadeBlend, 0.0f, 0.4f);
        contactShadowLength = std::clamp(contactShadowLength, 0.05f, 2.0f);
        bloomLevels = std::clamp(bloomLevels, 1, 6);
        ssaoRadius = std::clamp(ssaoRadius, 0.01f, 10.0f);
        ssaoStrength = std::clamp(ssaoStrength, 0.0f, 3.0f);
        exposure = std::clamp(exposure, 0.05f, 10.0f);
        iblIntensity = std::max(0.0f, iblIntensity);
        bloomThreshold = std::max(0.0f, bloomThreshold);
        bloomStrength = std::clamp(bloomStrength, 0.0f, 1.0f);
        godRayIntensity = std::clamp(godRayIntensity, 0.0f, 2.0f);
        godRayDecay = std::clamp(godRayDecay, 0.5f, 0.995f);
        anamorphicStrength = std::clamp(anamorphicStrength, 0.0f, 2.0f);
        motionBloomStrength = std::clamp(motionBloomStrength, 0.0f, 2.0f);
        contrast = std::clamp(contrast, 0.5f, 2.0f);
        saturation = std::clamp(saturation, 0.0f, 2.5f);
        colorTemp = std::clamp(colorTemp, -1.0f, 1.0f);
        vignette = std::clamp(vignette, 0.0f, 1.0f);
        rayleighScale = std::clamp(rayleighScale, 0.1f, 3.0f);
        mieScale = std::clamp(mieScale, 0.0f, 4.0f);
        aerialPerspective = std::clamp(aerialPerspective, 0.0f, 1.5f);
        cloudCoverage = std::clamp(cloudCoverage, 0.0f, 1.0f);
        cloudDensity = std::clamp(cloudDensity, 0.0f, 2.0f);
        cloudSteps = std::clamp(cloudSteps, 4, 96);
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
    float transmission = 0.0f;
    float ior = 1.5f;
    float thickness = 0.5f;
    glm::vec3 attenuationColor{1.0f};
    float attenuationDistance = 1.0f;
    float dispersion = 0.0f;

    bool planarReflection = false;
    float clearcoat = 0.0f;
    float clearcoatRoughness = 0.12f;
    float anisotropy = 0.0f;
    float anisotropyRotation = 0.0f;
    glm::vec3 sheenColor{0.0f};
    float sheenRoughness = 0.5f;
    float iridescence = 0.0f;
    float iridescenceIOR = 1.3f;
    float iridescenceThickness = 400.0f;

    float alphaCutoff = -1.0f;

    // M11 / advanced shading parameters.
    float subsurface = 0.0f;
    glm::vec3 subsurfaceColor{1.0f, 0.35f, 0.2f};
    float subsurfaceThickness = 0.5f;
    float parallaxScale = 0.0f;      // > 0 enables steep POM parallax occlusion mapping
    float interiorMapping = 0.0f;    // > 0 enables pseudo-3D window interior mapping
    glm::vec3 interiorRooms{3.0f, 3.0f, 1.0f};

    bool isTransmissive() const { return transmission > 0.0f; }
    bool isTransparent() const { return opacity < 0.999f || isTransmissive(); }
};
