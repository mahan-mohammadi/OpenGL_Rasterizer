#pragma once

#include <glm/glm.hpp>

enum class ShadingMode : int
{
    PBR = 0,
    Toon = 1
};

struct RenderConfig
{
    ShadingMode shadingMode = ShadingMode::PBR;
    float exposure = 1.0f;
    bool enableBloom = true;
    float bloomThreshold = 1.0f;
    float bloomStrength = 0.12f;
    bool enableOutlines = false;
    float outlineWidth = 0.025f;
    glm::vec3 outlineColor = glm::vec3(0.04f, 0.04f, 0.07f);
    int toonBands = 4;
    bool enablePosterize = false;
    float posterizeLevels = 10.0f;

    static RenderConfig realisticPreset()
    {
        RenderConfig cfg;
        cfg.shadingMode = ShadingMode::PBR;
        cfg.exposure = 1.0f;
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
        cfg.enableBloom = false;
        cfg.enableOutlines = true;
        cfg.outlineWidth = 0.005f;
cfg.outlineColor = glm::vec3(0.01f, 0.01f, 0.02f);
        cfg.toonBands = 3;
        cfg.enablePosterize = true;
        cfg.posterizeLevels = 10.0f;
        return cfg;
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
};
