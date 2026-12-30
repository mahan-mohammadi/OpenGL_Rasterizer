#pragma once

#include "renderer/Camera.hpp"
#include "renderer/GLResource.hpp"
#include "renderer/RenderConfig.hpp"
#include "renderer/Shader.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct WorldStats
{
    std::size_t heightmapSize = 0;
    std::size_t erosionDroplets = 0;
    std::size_t clipmapLevels = 0;
    std::size_t cityBuildings = 0;
    std::size_t treeInstances = 0;
    std::size_t grassInstances = 0;
    std::size_t smokeParticles = 0;
    std::size_t sparkParticles = 0;
    std::size_t totalInstances() const
    {
        return cityBuildings + treeInstances + grassInstances + smokeParticles + sparkParticles;
    }
};

class WorldShowcase
{
public:
    explicit WorldShowcase(const std::string& assetDirectory);
    ~WorldShowcase() = default;

    WorldShowcase(const WorldShowcase&) = delete;
    WorldShowcase& operator=(const WorldShowcase&) = delete;

    void initialize();
    bool isInitialized() const { return m_initialized; }

    void update(float dt);
    void render(
        const Camera& camera,
        const glm::mat4& view,
        const glm::mat4& projection,
        const glm::vec3& sunDirection,
        const glm::vec3& sunColor,
        float sunIntensity,
        const RenderConfig& config,
        GLuint shadowMapTex,
        const std::array<glm::mat4, 3>& cascadeMatrices,
        const std::array<float, 3>& cascadeSplits
    );

    float sampleTerrainHeight(float worldX, float worldZ) const;
    float waterLevel() const { return m_waterLevel; }
    const WorldStats& stats() const { return m_stats; }
    bool showClipmapLOD = false;

private:
    struct Particle
    {
        glm::vec3 pos{0.0f};
        glm::vec3 vel{0.0f};
        glm::vec3 color{1.0f};
        float size = 1.0f;
        float life = 0.0f;
        float maxLife = 1.0f;
        float seed = 0.0f;
        float kind = 0.0f; // 0 = smoke, 1 = spark/spray
        int emitter = 0;
    };

    void generateRidgedTerrainAndErode();
    void buildClipmapRingMeshes();
    void buildOceanMesh();
    void buildCityMeshes();
    void buildFoliageMeshes();
    void buildParticleBuffers();
    void resetParticle(Particle& p, bool randomAge);

    static constexpr int kHeightRes = 256;
    static constexpr float kTerrainWorldSize = 240.0f;
    static constexpr float kHeightScale = 44.0f;
    static constexpr int kClipmapLevels = 4;
    static constexpr float kGridStep = 1.0f;
    static constexpr int kClipRingHalf = 32; // inner 64x64 grid, rings extend to 64x64

    float m_waterLevel = 4.2f;
    glm::vec2 m_cityCenter{-26.0f, 38.0f};
    float m_cityRadius = 34.0f;

    std::vector<float> m_heights;     // kHeightRes * kHeightRes normalized [0..1]
    std::vector<float> m_erosionFlow; // R = erosion flow, G = deposition
    std::vector<glm::vec3> m_smokeEmitters;
    std::vector<Particle> m_particles;
    float m_time = 0.0f;
    bool m_initialized = false;
    WorldStats m_stats{};

    Shader m_terrainShader;
    Shader m_oceanShader;
    Shader m_buildingShader;
    Shader m_foliageShader;
    Shader m_particleShader;

    ScopedTexture m_heightTex;
    ScopedTexture m_erosionTex;

    // Geometry clipmap ring meshes (0 = solid center patch, 1 = hollow ring)
    GLuint m_clipCenterVao = 0, m_clipCenterVbo = 0, m_clipCenterEbo = 0;
    GLsizei m_clipCenterIndices = 0;
    GLuint m_clipRingVao = 0, m_clipRingVbo = 0, m_clipRingEbo = 0;
    GLsizei m_clipRingIndices = 0;

    // Ocean grid
    GLuint m_oceanVao = 0, m_oceanVbo = 0, m_oceanEbo = 0;
    GLsizei m_oceanIndices = 0;

    // City buildings (unit cube instanced)
    GLuint m_cityVao = 0, m_cityVbo = 0, m_cityEbo = 0, m_cityInstVbo = 0;
    GLsizei m_cityIndices = 0;
    GLsizei m_cityCount = 0;

    // Multi-faceted weathered coastal/cliff boulders (instanced)
    GLuint m_rockVao = 0, m_rockVbo = 0, m_rockEbo = 0, m_rockInstVbo = 0;
    GLsizei m_rockIndices = 0;
    GLsizei m_rockCount = 0;

    // Foliage: trees + grass
    GLuint m_treeVao = 0, m_treeVbo = 0, m_treeEbo = 0, m_treeInstVbo = 0;
    GLsizei m_treeIndices = 0;
    GLsizei m_treeCount = 0;

    GLuint m_grassVao = 0, m_grassVbo = 0, m_grassEbo = 0, m_grassInstVbo = 0;
    GLsizei m_grassIndices = 0;
    GLsizei m_grassCount = 0;

    // Particles (billboard quad instanced)
    GLuint m_partVao = 0, m_partQuadVbo = 0, m_partInstVbo = 0;
    GLsizei m_partCount = 0;
};
