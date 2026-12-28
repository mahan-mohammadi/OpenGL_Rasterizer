#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <cstddef>
#include <vector>

namespace WorldFeatures {

// CPU-side deterministic terrain and world simulation primitives. They are
// deliberately independent of OpenGL so games can generate/cache data off-thread.
struct HeightField {
    int width = 0, height = 0;
    float spacing = 1.0f;
    std::vector<float> samples;
    float& at(int x, int z) { return samples[static_cast<std::size_t>(z) * width + x]; }
    float at(int x, int z) const { return samples[static_cast<std::size_t>(z) * width + x]; }
};

HeightField generateRidgedTerrain(int width, int height, float spacing, std::uint32_t seed,
                                  int octaves = 6, float amplitude = 18.0f);
void applyHydraulicErosion(HeightField& field, std::uint32_t seed, int dropletCount = 12000,
                           int maxLifetime = 48, float inertia = 0.05f,
                           float sedimentCapacity = 4.0f, float erosionRate = 0.25f,
                           float depositionRate = 0.3f);

struct ClipmapLevel { int level = 0; float cellSize = 1.0f; std::vector<glm::vec2> xz; std::vector<std::uint32_t> indices; };
std::vector<ClipmapLevel> buildGeometryClipmaps(int resolution = 64, int levels = 5, float baseCellSize = 1.0f);

struct FoliageInstance { glm::vec3 position{0}; float scale = 1.0f; float yaw = 0.0f; };
std::vector<FoliageInstance> scatterFoliage(const HeightField& terrain, std::uint32_t seed,
                                            int count, float minHeight, float maxHeight,
                                            float minSpacing = 1.5f);
struct CityBuilding { glm::vec3 position{0}; glm::vec3 size{1}; float yaw = 0.0f; };
std::vector<CityBuilding> generateProceduralCity(std::uint32_t seed, int blocksX, int blocksZ,
                                                 float blockSize, float streetWidth);

struct GerstnerWave { glm::vec2 direction{1,0}; float amplitude = 0.2f; float wavelength = 8.0f; float speed = 1.0f; float steepness = 0.5f; };
glm::vec3 displaceOcean(const glm::vec2& xz, float time, const std::vector<GerstnerWave>& waves);
glm::vec3 oceanNormal(const glm::vec2& xz, float time, const std::vector<GerstnerWave>& waves, float epsilon = 0.05f);

struct Particle { glm::vec3 position{0}, velocity{0}; float age = 0, lifetime = 1, size = 1; glm::vec4 color{1}; };
class ParticleSystem {
public:
    explicit ParticleSystem(std::size_t capacity = 4096);
    void emit(const Particle& particle);
    void update(float deltaSeconds, const glm::vec3& acceleration = glm::vec3(0,-9.81f,0));
    const std::vector<Particle>& particles() const { return m_particles; }
    std::size_t capacity() const { return m_capacity; }
private:
    std::size_t m_capacity;
    std::vector<Particle> m_particles;
};

} // namespace WorldFeatures
