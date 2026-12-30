#pragma once

#include "renderer/Mesh.hpp"

#include <glm/glm.hpp>

#include <memory>
#include <vector>

struct TerrainConfig
{
    float worldSize = 128.0f;       // Total width/depth in meters (centered at origin)
    int resolution = 128;           // Grid quads per axis (resolution + 1 vertices per axis)
    float clearingRadius = 14.0f;   // Flat central clearing around origin
    float maxHeight = 14.0f;        // Approximate maximum elevation in meters
    float uvTiling = 1.0f;          // UV range [0, uvTiling] across terrain
};

class Terrain
{
public:
    explicit Terrain(const TerrainConfig& config = TerrainConfig{});

    float worldSize() const { return m_config.worldSize; }
    float halfSize() const { return m_config.worldSize * 0.5f; }
    int resolution() const { return m_config.resolution; }
    const TerrainConfig& config() const { return m_config; }

    // Clamps (x, z) to terrain bounds and returns exact rendered surface height.
    float heightAt(float x, float z) const;

    // Returns exact unit surface normal of the rendered triangle at (x, z).
    glm::vec3 normalAt(float x, float z) const;

    // Builds the OpenGL mesh matching the exact triangle layout used by heightAt/normalAt.
    std::unique_ptr<Mesh> buildMesh(const std::vector<Texture>& textures = {}) const;

    // Generates a world-mapped procedural RGB albedo texture (meadow, dirt path, rock slopes, peaks).
    std::vector<unsigned char> generateAlbedoTexture(int size = 512) const;

    // Generates a world-mapped procedural RGB roughness texture (0=shiny, 255=matte).
    std::vector<unsigned char> generateMetallicRoughnessTexture(int size = 256) const;

    // Generates a world-mapped procedural tangent-space normal map.
    std::vector<unsigned char> generateNormalTexture(int size = 256) const;

private:
    float sampleAnalyticHeight(float x, float z) const;
    float gridHeight(int gx, int gz) const;
    void sampleTriangle(float x, float z, float& outHeight, glm::vec3& outNormal) const;

    TerrainConfig m_config{};
    int m_stride = 0; // resolution + 1
    float m_cellSize = 1.0f;
    std::vector<float> m_heights;
};
