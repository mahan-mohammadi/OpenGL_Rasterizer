#include "Terrain.hpp"

#include <algorithm>
#include <cmath>

namespace
{
    float smoothstep(float edge0, float edge1, float x)
    {
        const float t = std::clamp((x - edge0) / std::max(1e-5f, edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    float hash2D(int x, int z)
    {
        unsigned int n = static_cast<unsigned int>(x) * 374761393u +
                         static_cast<unsigned int>(z) * 668265263u;
        n = (n ^ (n >> 13u)) * 1274126177u;
        n = n ^ (n >> 16u);
        return static_cast<float>(n & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    }

    float valueNoise(float x, float z)
    {
        const int ix = static_cast<int>(std::floor(x));
        const int iz = static_cast<int>(std::floor(z));
        const float fx = x - static_cast<float>(ix);
        const float fz = z - static_cast<float>(iz);

        const float ux = fx * fx * (3.0f - 2.0f * fx);
        const float uz = fz * fz * (3.0f - 2.0f * fz);

        const float a = hash2D(ix, iz);
        const float b = hash2D(ix + 1, iz);
        const float c = hash2D(ix, iz + 1);
        const float d = hash2D(ix + 1, iz + 1);

        return a + (b - a) * ux + (c - a) * uz + (a - b - c + d) * ux * uz;
    }

    float fbm(float x, float z)
    {
        float sum = 0.0f;
        float amp = 0.5f;
        float freq = 1.0f;
        for (int i = 0; i < 4; ++i)
        {
            sum += amp * valueNoise(x * freq, z * freq);
            freq *= 2.03f;
            amp *= 0.5f;
        }
        return sum;
    }

    float clampByte(float v)
    {
        return std::clamp(v, 0.0f, 1.0f) * 255.0f;
    }
}

Terrain::Terrain(const TerrainConfig& config)
    : m_config(config)
{
    m_config.worldSize = std::max(8.0f, m_config.worldSize);
    m_config.resolution = std::max(4, m_config.resolution);
    m_stride = m_config.resolution + 1;
    m_cellSize = m_config.worldSize / static_cast<float>(m_config.resolution);

    m_heights.resize(static_cast<std::size_t>(m_stride * m_stride), 0.0f);
    const float half = halfSize();

    for (int gz = 0; gz < m_stride; ++gz)
    {
        const float z = -half + static_cast<float>(gz) * m_cellSize;
        for (int gx = 0; gx < m_stride; ++gx)
        {
            const float x = -half + static_cast<float>(gx) * m_cellSize;
            m_heights[static_cast<std::size_t>(gz * m_stride + gx)] = sampleAnalyticHeight(x, z);
        }
    }
}

float Terrain::sampleAnalyticHeight(float x, float z) const
{
    const float distFromCenter = std::hypot(x, z);
    const float clearingBlend = smoothstep(m_config.clearingRadius * 0.65f, m_config.clearingRadius * 1.45f, distFromCenter);

    // Gentle rolling hills across the open world
    const float n = fbm(x * 0.028f + 11.3f, z * 0.028f - 7.1f);
    const float hills = (n - 0.25f) * m_config.maxHeight * 0.62f;

    // A dedicated navigable northern hill/ridge leading to the monolith landmark at (0, -34)
    const float hillDx = x - 0.0f;
    const float hillDz = z + 34.0f;
    const float hillDist = std::hypot(hillDx, hillDz);
    const float ridgeMask = std::exp(-(hillDist * hillDist) / (2.0f * 13.5f * 13.5f));
    const float northRidge = 6.8f * ridgeMask;

    // A soft eastern rise and western valley depression for varied terrain traversal
    const float eastDist = std::hypot(x - 32.0f, z - 8.0f);
    const float eastKnoll = 4.2f * std::exp(-(eastDist * eastDist) / (2.0f * 14.0f * 14.0f));

    // Gentle natural basin rim near the outer boundary so the world feels enclosed
    const float rimFactor = smoothstep(halfSize() * 0.68f, halfSize() * 0.98f, std::max(std::abs(x), std::abs(z)));
    const float rimHeight = rimFactor * m_config.maxHeight * 0.55f;

    // Micro undulation for organic ground outside the central clearing
    const float detail = (valueNoise(x * 0.16f + 3.7f, z * 0.16f + 5.2f) - 0.5f) * 0.65f;

    // Flatten the path noise slightly so the northern slope stays smooth and walkable
    const float noiseDamp = 1.0f - 0.65f * ridgeMask;
    return (hills + detail) * clearingBlend * noiseDamp + northRidge + eastKnoll + rimHeight;
}

float Terrain::gridHeight(int gx, int gz) const
{
    const int cx = std::clamp(gx, 0, m_config.resolution);
    const int cz = std::clamp(gz, 0, m_config.resolution);
    return m_heights[static_cast<std::size_t>(cz * m_stride + cx)];
}

void Terrain::sampleTriangle(float x, float z, float& outHeight, glm::vec3& outNormal) const
{
    const float half = halfSize();
    const float fx = std::clamp((x + half) / m_cellSize, 0.0f, static_cast<float>(m_config.resolution) - 1e-4f);
    const float fz = std::clamp((z + half) / m_cellSize, 0.0f, static_cast<float>(m_config.resolution) - 1e-4f);

    const int gx = static_cast<int>(std::floor(fx));
    const int gz = static_cast<int>(std::floor(fz));
    const float u = fx - static_cast<float>(gx);
    const float v = fz - static_cast<float>(gz);

    const float h00 = gridHeight(gx, gz);
    const float h10 = gridHeight(gx + 1, gz);
    const float h01 = gridHeight(gx, gz + 1);
    const float h11 = gridHeight(gx + 1, gz + 1);

    // Matches buildMesh() triangle split: (00, 01, 10) and (10, 01, 11)
    if (u + v <= 1.0f)
    {
        const glm::vec3 p0(0.0f, h00, 0.0f);
        const glm::vec3 p1(0.0f, h01, m_cellSize);
        const glm::vec3 p2(m_cellSize, h10, 0.0f);
        outHeight = h00 + u * (h10 - h00) + v * (h01 - h00);
        outNormal = glm::normalize(glm::cross(p1 - p0, p2 - p0));
    }
    else
    {
        const glm::vec3 p0(m_cellSize, h10, 0.0f);
        const glm::vec3 p1(0.0f, h01, m_cellSize);
        const glm::vec3 p2(m_cellSize, h11, m_cellSize);
        const float iu = 1.0f - u;
        const float iv = 1.0f - v;
        outHeight = h11 + iu * (h01 - h11) + iv * (h10 - h11);
        outNormal = glm::normalize(glm::cross(p1 - p0, p2 - p0));
    }
}

float Terrain::heightAt(float x, float z) const
{
    float h = 0.0f;
    glm::vec3 n(0.0f, 1.0f, 0.0f);
    sampleTriangle(x, z, h, n);
    return h;
}

glm::vec3 Terrain::normalAt(float x, float z) const
{
    float h = 0.0f;
    glm::vec3 n(0.0f, 1.0f, 0.0f);
    sampleTriangle(x, z, h, n);
    return n;
}

std::unique_ptr<Mesh> Terrain::buildMesh(const std::vector<Texture>& textures) const
{
    std::vector<Vertex> vertices;
    vertices.reserve(static_cast<std::size_t>(m_stride * m_stride));

    const float half = halfSize();
    const float invRes = 1.0f / static_cast<float>(m_config.resolution);

    for (int gz = 0; gz < m_stride; ++gz)
    {
        const float z = -half + static_cast<float>(gz) * m_cellSize;
        const float v = static_cast<float>(gz) * invRes * m_config.uvTiling;
        for (int gx = 0; gx < m_stride; ++gx)
        {
            const float x = -half + static_cast<float>(gx) * m_cellSize;
            const float u = static_cast<float>(gx) * invRes * m_config.uvTiling;
            const float y = gridHeight(gx, gz);

            const float hL = gridHeight(gx - 1, gz);
            const float hR = gridHeight(gx + 1, gz);
            const float hD = gridHeight(gx, gz - 1);
            const float hU = gridHeight(gx, gz + 1);

            const glm::vec3 normal = glm::normalize(glm::vec3(
                (hL - hR) / (2.0f * m_cellSize),
                1.0f,
                (hD - hU) / (2.0f * m_cellSize)
            ));
            const glm::vec3 rawTangent(1.0f, 0.0f, 0.0f);
            glm::vec3 tangent = rawTangent - normal * glm::dot(normal, rawTangent);
            if (glm::dot(tangent, tangent) < 1e-6f)
                tangent = glm::vec3(1.0f, 0.0f, 0.0f);
            tangent = glm::normalize(tangent);
            const glm::vec3 bitangent = glm::normalize(glm::cross(normal, tangent));

            Vertex vert{};
            vert.position = glm::vec3(x, y, z);
            vert.normal = normal;
            vert.texCoords = glm::vec2(u, v);
            vert.tangent = tangent;
            vert.bitangent = bitangent;
            vertices.push_back(vert);
        }
    }

    std::vector<unsigned int> indices;
    indices.reserve(static_cast<std::size_t>(m_config.resolution * m_config.resolution * 6));

    for (int gz = 0; gz < m_config.resolution; ++gz)
    {
        for (int gx = 0; gx < m_config.resolution; ++gx)
        {
            const unsigned int i00 = static_cast<unsigned int>(gz * m_stride + gx);
            const unsigned int i10 = i00 + 1u;
            const unsigned int i01 = static_cast<unsigned int>((gz + 1) * m_stride + gx);
            const unsigned int i11 = i01 + 1u;

            // CCW upward-facing triangles matching sampleTriangle()
            indices.push_back(i00);
            indices.push_back(i01);
            indices.push_back(i10);

            indices.push_back(i10);
            indices.push_back(i01);
            indices.push_back(i11);
        }
    }

    return std::make_unique<Mesh>(vertices, indices, textures);
}

std::vector<unsigned char> Terrain::generateAlbedoTexture(int size) const
{
    std::vector<unsigned char> rgb(static_cast<std::size_t>(size * size * 3), 0);
    const float half = halfSize();
    const float invSize = 1.0f / static_cast<float>(std::max(1, size - 1));

    // Stored as sRGB and uploaded with GL_SRGB8 for hardware sRGB-to-linear decoding.
    const glm::vec3 meadowGrass(0.42f, 0.56f, 0.27f);
    const glm::vec3 lushMoss(0.32f, 0.45f, 0.21f);
    const glm::vec3 dirtPath(0.56f, 0.44f, 0.30f);
    const glm::vec3 dryRock(0.54f, 0.52f, 0.48f);
    const glm::vec3 highStone(0.68f, 0.66f, 0.62f);

    for (int py = 0; py < size; ++py)
    {
        const float z = -half + static_cast<float>(py) * invSize * m_config.worldSize;
        for (int px = 0; px < size; ++px)
        {
            const float x = -half + static_cast<float>(px) * invSize * m_config.worldSize;
            float h = 0.0f;
            glm::vec3 n(0.0f, 1.0f, 0.0f);
            sampleTriangle(x, z, h, n);

            const float slope = 1.0f - std::clamp(n.y, 0.0f, 1.0f);
            const float patch = valueNoise(x * 0.25f + 9.1f, z * 0.25f - 4.3f);
            const float micro = valueNoise(x * 1.4f, z * 1.4f);

            glm::vec3 color = glm::mix(lushMoss, meadowGrass, patch);

            // Clearing dirt around the campfire and north trail to the monolith
            const float campDist = std::hypot(x, z);
            const float campDirt = 1.0f - smoothstep(2.2f, 5.2f, campDist);
            const float trailFactor = (z < -1.0f && z > -35.0f)
                ? (1.0f - smoothstep(1.1f, 2.8f, std::abs(x - std::sin(z * 0.12f) * 0.8f)))
                : 0.0f;
            color = glm::mix(color, dirtPath, std::clamp(std::max(campDirt * 0.9f, trailFactor * 0.72f), 0.0f, 1.0f));

            // Steep slopes expose rock
            const float rockBlend = smoothstep(0.08f, 0.24f, slope);
            color = glm::mix(color, dryRock, rockBlend);

            // Higher elevations mix in lighter stone
            const float alpineBlend = smoothstep(4.5f, 9.0f, h);
            color = glm::mix(color, highStone, alpineBlend * 0.6f);

            // Subtle micro-contrast so motion perception is crystal clear while walking
            color *= (0.88f + 0.24f * micro);

            const std::size_t idx = static_cast<std::size_t>((py * size + px) * 3);
            rgb[idx + 0] = static_cast<unsigned char>(clampByte(color.r));
            rgb[idx + 1] = static_cast<unsigned char>(clampByte(color.g));
            rgb[idx + 2] = static_cast<unsigned char>(clampByte(color.b));
        }
    }

    return rgb;
}

std::vector<unsigned char> Terrain::generateMetallicRoughnessTexture(int size) const
{
    std::vector<unsigned char> rgb(static_cast<std::size_t>(size * size * 3), 0);
    const float half = halfSize();
    const float invSize = 1.0f / static_cast<float>(std::max(1, size - 1));

    for (int py = 0; py < size; ++py)
    {
        const float z = -half + static_cast<float>(py) * invSize * m_config.worldSize;
        for (int px = 0; px < size; ++px)
        {
            const float x = -half + static_cast<float>(px) * invSize * m_config.worldSize;
            const float rough = 0.82f + 0.14f * valueNoise(x * 0.45f, z * 0.45f);
            const std::size_t idx = static_cast<std::size_t>((py * size + px) * 3);
            rgb[idx + 0] = 255; // AO = 1
            rgb[idx + 1] = static_cast<unsigned char>(clampByte(rough));
            rgb[idx + 2] = 0;   // dielectric
        }
    }
    return rgb;
}

std::vector<unsigned char> Terrain::generateNormalTexture(int size) const
{
    std::vector<unsigned char> rgb(static_cast<std::size_t>(size * size * 3), 0);
    const float half = halfSize();
    const float invSize = 1.0f / static_cast<float>(std::max(1, size - 1));

    for (int py = 0; py < size; ++py)
    {
        const float z = -half + static_cast<float>(py) * invSize * m_config.worldSize;
        for (int px = 0; px < size; ++px)
        {
            const float x = -half + static_cast<float>(px) * invSize * m_config.worldSize;
            const float step = 0.25f;
            const float hL = valueNoise((x - step) * 1.1f, z * 1.1f);
            const float hR = valueNoise((x + step) * 1.1f, z * 1.1f);
            const float hD = valueNoise(x * 1.1f, (z - step) * 1.1f);
            const float hU = valueNoise(x * 1.1f, (z + step) * 1.1f);
            const glm::vec3 n = glm::normalize(glm::vec3((hL - hR) * 0.55f, (hD - hU) * 0.55f, 1.0f));
            const std::size_t idx = static_cast<std::size_t>((py * size + px) * 3);
            rgb[idx + 0] = static_cast<unsigned char>(clampByte(n.x * 0.5f + 0.5f));
            rgb[idx + 1] = static_cast<unsigned char>(clampByte(n.y * 0.5f + 0.5f));
            rgb[idx + 2] = static_cast<unsigned char>(clampByte(n.z * 0.5f + 0.5f));
        }
    }
    return rgb;
}
