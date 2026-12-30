#include "world/WorldShowcase.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <random>

namespace
{
    inline float hash2(int x, int y)
    {
        std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u +
                          static_cast<std::uint32_t>(y) * 668265263u;
        h = (h ^ (h >> 13u)) * 1274126177u;
        return static_cast<float>(h ^ (h >> 16u)) / 4294967295.0f;
    }

    inline float smoothstepf(float edge0, float edge1, float x)
    {
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    float valueNoise(float x, float y)
    {
        const int ix = static_cast<int>(std::floor(x));
        const int iy = static_cast<int>(std::floor(y));
        const float fx = x - static_cast<float>(ix);
        const float fy = y - static_cast<float>(iy);
        const float ux = fx * fx * (3.0f - 2.0f * fx);
        const float uy = fy * fy * (3.0f - 2.0f * fy);

        const float a = hash2(ix, iy);
        const float b = hash2(ix + 1, iy);
        const float c = hash2(ix, iy + 1);
        const float d = hash2(ix + 1, iy + 1);
        return (a + (b - a) * ux) + ((c - a) + (a - b - c + d) * ux) * uy;
    }

    float fbm(float x, float y, int octaves)
    {
        float val = 0.0f;
        float amp = 0.5f;
        float freq = 1.0f;
        for (int i = 0; i < octaves; ++i)
        {
            val += amp * valueNoise(x * freq, y * freq);
            const float nx = 0.8f * x - 0.6f * y;
            const float ny = 0.6f * x + 0.8f * y;
            x = nx;
            y = ny;
            freq *= 2.03f;
            amp *= 0.5f;
        }
        return val;
    }

    float ridgedFbm(float x, float y, int octaves)
    {
        float sum = 0.0f;
        float amp = 0.5f;
        float weight = 1.0f;
        float freq = 1.0f;
        for (int i = 0; i < octaves; ++i)
        {
            float n = 1.0f - std::abs(valueNoise(x * freq, y * freq) * 2.0f - 1.0f);
            n = n * n * weight;
            weight = std::clamp(n * 1.9f, 0.0f, 1.0f);
            sum += n * amp;
            const float nx = 0.8f * x - 0.6f * y;
            const float ny = 0.6f * x + 0.8f * y;
            x = nx;
            y = ny;
            freq *= 2.12f;
            amp *= 0.48f;
        }
        return sum;
    }

    struct VertexPNU
    {
        glm::vec3 pos;
        glm::vec3 normal;
        glm::vec2 uv;
    };

    struct InstanceMatColor
    {
        glm::mat4 model;
        glm::vec4 colorMeta;
    };

    struct ParticleGPU
    {
        glm::vec4 posSize;
        glm::vec4 colorLife;
        glm::vec2 seedKind;
    };

    void uploadTexture2D(GLuint tex, int w, int h, GLenum internalFmt, GLenum fmt, const float* data)
    {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, fmt, GL_FLOAT, data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

WorldShowcase::WorldShowcase(const std::string& assetDirectory)
    : m_terrainShader(assetDirectory + "/shaders/terrain_clipmap.vert", assetDirectory + "/shaders/terrain_clipmap.frag"),
      m_oceanShader(assetDirectory + "/shaders/ocean.vert", assetDirectory + "/shaders/ocean.frag"),
      m_buildingShader(assetDirectory + "/shaders/building_interior.vert", assetDirectory + "/shaders/building_interior.frag"),
      m_foliageShader(assetDirectory + "/shaders/foliage.vert", assetDirectory + "/shaders/foliage.frag"),
      m_particleShader(assetDirectory + "/shaders/smoke_particle.vert", assetDirectory + "/shaders/smoke_particle.frag")
{
}

void WorldShowcase::initialize()
{
    if (m_initialized) return;

    generateRidgedTerrainAndErode();
    buildClipmapRingMeshes();
    buildOceanMesh();
    buildCityMeshes();
    buildFoliageMeshes();
    buildParticleBuffers();

    m_initialized = true;
    std::cout << "[WorldShowcase] Initialized: "
              << m_stats.heightmapSize << "x" << m_stats.heightmapSize << " eroded terrain ("
              << m_stats.erosionDroplets << " droplets), "
              << m_stats.clipmapLevels << " clipmap rings, "
              << m_stats.cityBuildings << " city buildings, "
              << m_stats.treeInstances << " trees, "
              << m_stats.grassInstances << " grass tufts, "
              << (m_stats.smokeParticles + m_stats.sparkParticles) << " particles\n";
}

float WorldShowcase::sampleTerrainHeight(float worldX, float worldZ) const
{
    if (m_heights.empty()) return 0.0f;
    const float u = worldX / kTerrainWorldSize + 0.5f;
    const float v = worldZ / kTerrainWorldSize + 0.5f;
    if (u <= 0.0f || u >= 1.0f || v <= 0.0f || v >= 1.0f)
        return -12.0f;
    const float fx = u * static_cast<float>(kHeightRes - 1);
    const float fz = v * static_cast<float>(kHeightRes - 1);
    const int x0 = std::clamp(static_cast<int>(fx), 0, kHeightRes - 2);
    const int z0 = std::clamp(static_cast<int>(fz), 0, kHeightRes - 2);
    const float tx = fx - static_cast<float>(x0);
    const float tz = fz - static_cast<float>(z0);
    const float h00 = m_heights[z0 * kHeightRes + x0];
    const float h10 = m_heights[z0 * kHeightRes + x0 + 1];
    const float h01 = m_heights[(z0 + 1) * kHeightRes + x0];
    const float h11 = m_heights[(z0 + 1) * kHeightRes + x0 + 1];
    const float hx0 = h00 + (h10 - h00) * tx;
    const float hx1 = h01 + (h11 - h01) * tx;
    return (hx0 + (hx1 - hx0) * tz) * kHeightScale;
}

void WorldShowcase::generateRidgedTerrainAndErode()
{
    constexpr int N = kHeightRes;
    m_heights.assign(N * N, 0.0f);
    m_erosionFlow.assign(N * N * 2, 0.0f);

    // 1. Ridged fractal mountain island with domain warp & coastal city plateau.
    for (int z = 0; z < N; ++z)
    {
        for (int x = 0; x < N; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(N - 1);
            const float v = static_cast<float>(z) / static_cast<float>(N - 1);
            const float wx = (u - 0.5f) * kTerrainWorldSize;
            const float wz = (v - 0.5f) * kTerrainWorldSize;

            // Domain warp for organic ridges and valleys.
            const float warpX = (fbm(wx * 0.015f + 3.1f, wz * 0.015f + 1.7f, 3) - 0.5f) * 28.0f;
            const float warpZ = (fbm(wx * 0.015f + 7.3f, wz * 0.015f + 5.9f, 3) - 0.5f) * 28.0f;

            const float base = fbm((wx + warpX) * 0.012f, (wz + warpZ) * 0.012f, 5);
            const float ridge = ridgedFbm((wx + warpX * 0.5f) * 0.019f + 11.0f, (wz + warpZ * 0.5f) * 0.019f + 4.0f, 5);

            // Shift main mountain peak toward north-east so coastal city & bay sit in foreground.
            const float dxM = (wx - 22.0f) / 88.0f;
            const float dzM = (wz + 26.0f) / 84.0f;
            const float distM = std::sqrt(dxM * dxM + dzM * dzM);
            const float islandMask = 1.0f - smoothstepf(0.45f, 1.18f, std::sqrt((wx * wx + wz * wz) / (108.0f * 108.0f)));
            const float mountainMask = std::clamp(1.0f - smoothstepf(0.15f, 0.98f, distM), 0.0f, 1.0f);

            float h = 0.04f + islandMask * (0.14f + base * 0.28f) + mountainMask * ridge * 0.88f;

            // Flatten a crisp reclaimed harbor plateau for the procedural city & hardscape.
            const float distCity = glm::length(glm::vec2(wx, wz) - m_cityCenter);
            const float cityFlat = 1.0f - smoothstepf(m_cityRadius * 0.90f, m_cityRadius * 1.15f, distCity);
            const float harborHeight = (m_waterLevel + 1.85f) / kHeightScale;
            h = h + (harborHeight - h) * cityFlat;

            // Carve a scenic bay on the south-west edge.
            const float distBay = glm::length(glm::vec2(wx - 42.0f, wz - 58.0f));
            const float bayCut = 1.0f - smoothstepf(14.0f, 54.0f, distBay);
            h -= bayCut * 0.24f;

            m_heights[z * N + x] = std::clamp(h, 0.0f, 1.0f);
        }
    }

    // 2. Particle-based Hydraulic Erosion simulation (Beyer / Lague style).
    constexpr int numDroplets = 55000;
    constexpr int maxLifetime = 36;
    constexpr float inertia = 0.06f;
    constexpr float sedimentCapacityFactor = 4.0f;
    constexpr float minSedimentCapacity = 0.008f;
    constexpr float erodeSpeed = 0.30f;
    constexpr float depositSpeed = 0.28f;
    constexpr float evaporateSpeed = 0.015f;
    constexpr float gravity = 4.0f;

    std::mt19937 rng(1337u);
    std::uniform_real_distribution<float> distPos(2.0f, static_cast<float>(N - 3));

    for (int i = 0; i < numDroplets; ++i)
    {
        float px = distPos(rng);
        float py = distPos(rng);
        float dirX = 0.0f, dirY = 0.0f;
        float speed = 1.0f;
        float water = 1.0f;
        float sediment = 0.0f;

        for (int step = 0; step < maxLifetime; ++step)
        {
            const int nodeX = static_cast<int>(px);
            const int nodeY = static_cast<int>(py);
            if (nodeX < 1 || nodeX >= N - 2 || nodeY < 1 || nodeY >= N - 2) break;

            // Skip eroding the flat city harbor plateau.
            const float wx = (px / static_cast<float>(N - 1) - 0.5f) * kTerrainWorldSize;
            const float wz = (py / static_cast<float>(N - 1) - 0.5f) * kTerrainWorldSize;
            if (glm::length(glm::vec2(wx, wz) - m_cityCenter) < m_cityRadius * 0.92f) break;

            const float cellX = px - static_cast<float>(nodeX);
            const float cellY = py - static_cast<float>(nodeY);

            const int idx00 = nodeY * N + nodeX;
            const float h00 = m_heights[idx00];
            const float h10 = m_heights[idx00 + 1];
            const float h01 = m_heights[idx00 + N];
            const float h11 = m_heights[idx00 + N + 1];

            const float gradX = (h10 - h00) * (1.0f - cellY) + (h11 - h01) * cellY;
            const float gradY = (h01 - h00) * (1.0f - cellX) + (h11 - h10) * cellX;
            const float oldH = (h00 + (h10 - h00) * cellX) * (1.0f - cellY) +
                               (h01 + (h11 - h01) * cellX) * cellY;

            dirX = dirX * inertia - gradX * (1.0f - inertia);
            dirY = dirY * inertia - gradY * (1.0f - inertia);
            const float len = std::sqrt(dirX * dirX + dirY * dirY);
            if (len < 1e-6f) break;
            dirX /= len;
            dirY /= len;

            px += dirX;
            py += dirY;
            if (px < 1.0f || px >= static_cast<float>(N - 2) || py < 1.0f || py >= static_cast<float>(N - 2))
                break;

            const int nx = static_cast<int>(px);
            const int ny = static_cast<int>(py);
            const float fx = px - static_cast<float>(nx);
            const float fy = py - static_cast<float>(ny);
            const int nidx = ny * N + nx;
            const float newH = (m_heights[nidx] + (m_heights[nidx + 1] - m_heights[nidx]) * fx) * (1.0f - fy) +
                               (m_heights[nidx + N] + (m_heights[nidx + N + 1] - m_heights[nidx + N]) * fx) * fy;

            const float deltaH = newH - oldH;
            const float capacity = std::max(-deltaH * speed * water * sedimentCapacityFactor, minSedimentCapacity);

            if (sediment > capacity || deltaH > 0.0f)
            {
                const float depositAmt = (deltaH > 0.0f)
                    ? std::min(deltaH, sediment)
                    : (sediment - capacity) * depositSpeed;
                sediment -= depositAmt;
                m_heights[idx00] += depositAmt * (1.0f - cellX) * (1.0f - cellY);
                m_heights[idx00 + 1] += depositAmt * cellX * (1.0f - cellY);
                m_heights[idx00 + N] += depositAmt * (1.0f - cellX) * cellY;
                m_heights[idx00 + N + 1] += depositAmt * cellX * cellY;
                m_erosionFlow[idx00 * 2 + 1] += depositAmt * 24.0f;
            }
            else
            {
                const float erodeAmt = std::min((capacity - sediment) * erodeSpeed, -deltaH);
                // Smooth 3x3 weighted erosion brush.
                float totalW = 0.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        totalW += std::max(0.0f, 1.5f - std::sqrt(static_cast<float>(dx * dx + dy * dy)));
                for (int dy = -1; dy <= 1; ++dy)
                {
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        const float w = std::max(0.0f, 1.5f - std::sqrt(static_cast<float>(dx * dx + dy * dy))) / totalW;
                        const int ex = std::clamp(nodeX + dx, 0, N - 1);
                        const int ey = std::clamp(nodeY + dy, 0, N - 1);
                        const int eidx = ey * N + ex;
                        const float take = std::min(erodeAmt * w, m_heights[eidx]);
                        m_heights[eidx] -= take;
                        sediment += take;
                        m_erosionFlow[eidx * 2 + 0] += take * 22.0f;
                    }
                }
            }

            speed = std::sqrt(std::max(0.01f, speed * speed + deltaH * gravity));
            water *= (1.0f - evaporateSpeed);
        }
    }

    // Clamp erosion map to [0..1]
    for (float& e : m_erosionFlow) e = std::clamp(e, 0.0f, 1.0f);

    glGenTextures(1, m_heightTex.ptr());
    uploadTexture2D(m_heightTex.get(), N, N, GL_R32F, GL_RED, m_heights.data());

    glGenTextures(1, m_erosionTex.ptr());
    uploadTexture2D(m_erosionTex.get(), N, N, GL_RG32F, GL_RG, m_erosionFlow.data());

    m_stats.heightmapSize = N;
    m_stats.erosionDroplets = numDroplets;
}

void WorldShowcase::buildClipmapRingMeshes()
{
    struct ClipVert { glm::vec3 pos; glm::vec2 morph; };
    auto buildPatch = [](bool hollow, int halfN, GLuint& vao, GLuint& vbo, GLuint& ebo, GLsizei& idxCount)
    {
        std::vector<ClipVert> verts;
        std::vector<unsigned int> indices;
        const int innerHalf = halfN / 2;
        const int grid = halfN * 2 + 1;
        verts.reserve(grid * grid);

        for (int z = -halfN; z <= halfN; ++z)
        {
            for (int x = -halfN; x <= halfN; ++x)
            {
                const float mx = (std::abs(x) == halfN) ? 1.0f : 0.0f;
                const float mz = (std::abs(z) == halfN) ? 1.0f : 0.0f;
                verts.push_back({glm::vec3(static_cast<float>(x) * kGridStep, 0.0f, static_cast<float>(z) * kGridStep),
                                 glm::vec2(mx, mz)});
            }
        }

        for (int z = 0; z < halfN * 2; ++z)
        {
            for (int x = 0; x < halfN * 2; ++x)
            {
                const int cx = x - halfN;
                const int cz = z - halfN;
                if (hollow && cx >= -innerHalf && cx < innerHalf && cz >= -innerHalf && cz < innerHalf)
                    continue;
                const unsigned int i0 = static_cast<unsigned int>(z * grid + x);
                const unsigned int i1 = i0 + 1;
                const unsigned int i2 = i0 + static_cast<unsigned int>(grid);
                const unsigned int i3 = i2 + 1;
                indices.push_back(i0);
                indices.push_back(i2);
                indices.push_back(i1);
                indices.push_back(i1);
                indices.push_back(i2);
                indices.push_back(i3);
            }
        }

        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(ClipVert), verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ClipVert), reinterpret_cast<void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ClipVert), reinterpret_cast<void*>(offsetof(ClipVert, morph)));
        glBindVertexArray(0);
        idxCount = static_cast<GLsizei>(indices.size());
    };

    buildPatch(false, kClipRingHalf, m_clipCenterVao, m_clipCenterVbo, m_clipCenterEbo, m_clipCenterIndices);
    buildPatch(true, kClipRingHalf, m_clipRingVao, m_clipRingVbo, m_clipRingEbo, m_clipRingIndices);
    m_stats.clipmapLevels = kClipmapLevels;
}

void WorldShowcase::buildOceanMesh()
{
    constexpr int half = 64;
    constexpr int grid = half * 2 + 1;
    std::vector<glm::vec3> verts;
    std::vector<unsigned int> indices;
    verts.reserve(grid * grid);
    for (int z = -half; z <= half; ++z)
        for (int x = -half; x <= half; ++x)
            verts.emplace_back(static_cast<float>(x), 0.0f, static_cast<float>(z));
    for (int z = 0; z < half * 2; ++z)
    {
        for (int x = 0; x < half * 2; ++x)
        {
            const unsigned int i0 = static_cast<unsigned int>(z * grid + x);
            const unsigned int i1 = i0 + 1;
            const unsigned int i2 = i0 + static_cast<unsigned int>(grid);
            const unsigned int i3 = i2 + 1;
            indices.push_back(i0); indices.push_back(i2); indices.push_back(i1);
            indices.push_back(i1); indices.push_back(i2); indices.push_back(i3);
        }
    }

    glGenVertexArrays(1, &m_oceanVao);
    glGenBuffers(1, &m_oceanVbo);
    glGenBuffers(1, &m_oceanEbo);
    glBindVertexArray(m_oceanVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_oceanVbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(glm::vec3), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_oceanEbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glBindVertexArray(0);
    m_oceanIndices = static_cast<GLsizei>(indices.size());
}

void WorldShowcase::buildCityMeshes()
{
    // Unit cube centered at origin with crisp face normals.
    const std::vector<VertexPNU> verts = {
        // +Z
        {{-0.5f,-0.5f, 0.5f}, {0,0,1}, {0,0}}, {{ 0.5f,-0.5f, 0.5f}, {0,0,1}, {1,0}},
        {{ 0.5f, 0.5f, 0.5f}, {0,0,1}, {1,1}}, {{-0.5f, 0.5f, 0.5f}, {0,0,1}, {0,1}},
        // -Z
        {{ 0.5f,-0.5f,-0.5f}, {0,0,-1}, {0,0}}, {{-0.5f,-0.5f,-0.5f}, {0,0,-1}, {1,0}},
        {{-0.5f, 0.5f,-0.5f}, {0,0,-1}, {1,1}}, {{ 0.5f, 0.5f,-0.5f}, {0,0,-1}, {0,1}},
        // +X
        {{ 0.5f,-0.5f, 0.5f}, {1,0,0}, {0,0}}, {{ 0.5f,-0.5f,-0.5f}, {1,0,0}, {1,0}},
        {{ 0.5f, 0.5f,-0.5f}, {1,0,0}, {1,1}}, {{ 0.5f, 0.5f, 0.5f}, {1,0,0}, {0,1}},
        // -X
        {{-0.5f,-0.5f,-0.5f}, {-1,0,0}, {0,0}}, {{-0.5f,-0.5f, 0.5f}, {-1,0,0}, {1,0}},
        {{-0.5f, 0.5f, 0.5f}, {-1,0,0}, {1,1}}, {{-0.5f, 0.5f,-0.5f}, {-1,0,0}, {0,1}},
        // +Y
        {{-0.5f, 0.5f, 0.5f}, {0,1,0}, {0,0}}, {{ 0.5f, 0.5f, 0.5f}, {0,1,0}, {1,0}},
        {{ 0.5f, 0.5f,-0.5f}, {0,1,0}, {1,1}}, {{-0.5f, 0.5f,-0.5f}, {0,1,0}, {0,1}},
        // -Y
        {{-0.5f,-0.5f,-0.5f}, {0,-1,0}, {0,0}}, {{ 0.5f,-0.5f,-0.5f}, {0,-1,0}, {1,0}},
        {{ 0.5f,-0.5f, 0.5f}, {0,-1,0}, {1,1}}, {{-0.5f,-0.5f, 0.5f}, {0,-1,0}, {0,1}},
    };
    std::vector<unsigned int> indices;
    for (unsigned int f = 0; f < 6; ++f)
    {
        const unsigned int b = f * 4;
        indices.insert(indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
    }

    // Procedural city layout on coastal harbor plateau with rich multi-part architectural massing.
    // Encode material/part kind in fractional part of colorMeta.a (seed):
    //   .0 = curtain-wall tower shaft   .1 = ground-floor retail podium
    //   .2 = concrete trim/parapet/core .3 = anodized metal/HVAC/mullions
    std::mt19937 rng(2026u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    std::vector<InstanceMatColor> instances;
    m_smokeEmitters.clear();

    const std::array<glm::vec3, 6> palettes = {
        glm::vec3(0.36f, 0.38f, 0.41f), // cool architectural precast concrete
        glm::vec3(0.42f, 0.39f, 0.35f), // warm travertine / limestone
        glm::vec3(0.24f, 0.28f, 0.33f), // dark anodized slate
        glm::vec3(0.46f, 0.44f, 0.40f), // muted architectural concrete
        glm::vec3(0.30f, 0.33f, 0.37f), // brushed grey steel
        glm::vec3(0.38f, 0.34f, 0.30f)  // muted terracotta/granite
    };

    auto pushBox = [&](const glm::vec3& center, const glm::vec3& size,
                       const glm::vec3& tint, float intSeed, float partCode)
    {
        glm::mat4 m(1.0f);
        m = glm::translate(m, center);
        m = glm::scale(m, size);
        instances.push_back({m, glm::vec4(tint, std::floor(intSeed) + partCode)});
    };

    for (int gz = -3; gz <= 3; ++gz)
    {
        for (int gx = -3; gx <= 3; ++gx)
        {
            if (gx == 0 && gz == 0) continue; // central plaza
            const float bx = m_cityCenter.x + static_cast<float>(gx) * 8.6f + (u01(rng) - 0.5f) * 1.4f;
            const float bz = m_cityCenter.y + static_cast<float>(gz) * 8.6f + (u01(rng) - 0.5f) * 1.4f;
            const float dist = glm::length(glm::vec2(bx, bz) - m_cityCenter);
            if (dist > m_cityRadius * 0.85f) continue;

            const float groundY = sampleTerrainHeight(bx, bz);
            if (groundY < m_waterLevel + 0.6f) continue;

            const float w = 4.6f + u01(rng) * 3.0f;
            const float d = 4.6f + u01(rng) * 3.0f;
            const float coreBoost = 1.0f - std::clamp(dist / (m_cityRadius * 0.9f), 0.0f, 1.0f);
            const float h = 9.0f + u01(rng) * 16.0f + coreBoost * 24.0f;

            const glm::vec3 tint = palettes[static_cast<std::size_t>(rng() % palettes.size())];
            const glm::vec3 trimTint = tint * 0.82f;
            const glm::vec3 metalTint(0.24f, 0.26f, 0.29f);
            const float seed = std::floor(u01(rng) * 200.0f);
            const float baseY = groundY - 0.5f;

            // 1. Podium base / ground-floor retail storefront
            const float podH = 2.6f + u01(rng) * 1.2f;
            const float podW = w * 1.08f;
            const float podD = d * 1.08f;
            pushBox({bx, baseY + podH * 0.5f, bz}, {podW, podH, podD}, tint * 0.78f, seed, 0.1f);
            // Podium cornice / overhang canopy ledge
            pushBox({bx, baseY + podH + 0.16f, bz}, {podW + 0.35f, 0.32f, podD + 0.35f}, trimTint, seed + 1.0f, 0.2f);

            // 2. Main tower shaft rising from podium
            const float shaftH = std::max(5.0f, h - podH);
            const float shaftCenterY = baseY + podH + shaftH * 0.5f;
            pushBox({bx, shaftCenterY, bz}, {w, shaftH, d}, tint, seed, 0.0f);

            // 3. Occasional offset stepped wing for varied architectural silhouettes
            if (u01(rng) > 0.38f)
            {
                const float ox = (u01(rng) > 0.5f ? 1.0f : -1.0f) * w * 0.24f;
                const float oz = (u01(rng) > 0.5f ? 1.0f : -1.0f) * d * 0.18f;
                const float wh = shaftH * (0.45f + u01(rng) * 0.38f);
                pushBox({bx + ox, baseY + podH + wh * 0.5f, bz + oz},
                        {w * 0.62f, wh, d * 0.66f}, tint * 0.94f, seed + 3.0f, 0.0f);
            }

            // 4. Subtle floor-slab edges / vertical architectural fins (sleek, never chunky stripes)
            if (h < 28.0f && u01(rng) > 0.30f)
            {
                const float bandStep = 3.2f;
                for (float yOff = podH + bandStep; yOff < h - 1.5f; yOff += bandStep)
                {
                    pushBox({bx, baseY + yOff, bz}, {w + 0.14f, 0.12f, d + 0.14f},
                            trimTint * 0.96f, seed + 5.0f, 0.2f);
                }
            }
            else
            {
                // Slim anodized vertical architectural pilasters / structural fins on tall towers
                for (int side = -1; side <= 1; side += 2)
                {
                    pushBox({bx + side * w * 0.505f, shaftCenterY, bz},
                            {0.14f, shaftH, d * 0.10f}, metalTint, seed + 11.0f, 0.3f);
                    pushBox({bx, shaftCenterY, bz + side * d * 0.505f},
                            {w * 0.10f, shaftH, 0.14f}, metalTint, seed + 12.0f, 0.3f);
                }
            }

            // 5. Roofline parapet lip (4 walls around roof perimeter)
            const float roofY = baseY + h;
            const float paraH = 0.52f;
            const float paraT = 0.20f;
            pushBox({bx, roofY + paraH * 0.5f, bz + d * 0.5f - paraT * 0.5f}, {w + 0.08f, paraH, paraT}, trimTint, seed + 2.0f, 0.2f);
            pushBox({bx, roofY + paraH * 0.5f, bz - d * 0.5f + paraT * 0.5f}, {w + 0.08f, paraH, paraT}, trimTint, seed + 2.0f, 0.2f);
            pushBox({bx + w * 0.5f - paraT * 0.5f, roofY + paraH * 0.5f, bz}, {paraT, paraH, d}, trimTint, seed + 2.0f, 0.2f);
            pushBox({bx - w * 0.5f + paraT * 0.5f, roofY + paraH * 0.5f, bz}, {paraT, paraH, d}, trimTint, seed + 2.0f, 0.2f);

            // 6. Low, stepped, louvered rooftop mechanical penthouse & HVAC units (realistic proportions)
            if (h > 13.0f && u01(rng) > 0.25f)
            {
                const float ph = 1.05f + u01(rng) * 1.15f;
                const float px = bx + (u01(rng) - 0.5f) * w * 0.22f;
                const float pz = bz + (u01(rng) - 0.5f) * d * 0.22f;
                const float pw = w * (0.42f + u01(rng) * 0.22f);
                const float pd = d * (0.42f + u01(rng) * 0.22f);
                // Louvered dark metal mechanical screen enclosure
                pushBox({px, roofY + ph * 0.5f, pz}, {pw, ph, pd}, metalTint * 1.12f, seed + 7.0f, 0.3f);
                // Subtle thin concrete roof cap on mechanical room
                pushBox({px, roofY + ph + 0.09f, pz}, {pw + 0.14f, 0.18f, pd + 0.14f}, trimTint * 0.85f, seed + 8.0f, 0.2f);

                // HVAC chiller box + short vent stack next to penthouse
                const float hx = bx - (px - bx) * 0.78f;
                const float hz = bz - (pz - bz) * 0.78f;
                pushBox({hx, roofY + 0.45f, hz}, {1.05f, 0.90f, 0.80f}, metalTint * 1.25f, seed + 17.0f, 0.3f);
                pushBox({hx + 0.45f, roofY + 0.75f, hz}, {0.28f, 1.50f, 0.28f}, metalTint * 0.95f, seed + 19.0f, 0.3f);
                // Rooftop connecting duct run
                pushBox({(px + hx) * 0.5f, roofY + 0.32f, (pz + hz) * 0.5f},
                        {std::max(0.40f, std::abs(px - hx)), 0.30f, 0.38f}, metalTint * 1.32f, seed + 23.0f, 0.3f);
            }

            if (m_smokeEmitters.size() < 5 && h > 14.0f && h < 32.0f && u01(rng) > 0.40f)
                m_smokeEmitters.emplace_back(bx, roofY + 2.6f, bz);
        }
    }

    if (m_smokeEmitters.empty())
        m_smokeEmitters.emplace_back(m_cityCenter.x, m_waterLevel + 18.0f, m_cityCenter.y);

    // 7. Grounded Urban Hardscape: asphalt road grid, concrete sidewalks, central plaza,
    //    perimeter retaining walls, planter beds, streetlights, bollards & benches.
    const float plateauY = m_waterLevel + 1.85f;
    const float roadY = plateauY + 0.04f;
    const float sidewalkY = plateauY + 0.16f;
    const float gridSpacing = 8.6f;
    const float roadHalfW = 1.25f;
    const glm::vec3 asphaltCol(0.11f, 0.115f, 0.125f);
    const glm::vec3 sidewalkCol(0.48f, 0.47f, 0.45f);
    const glm::vec3 wallCol(0.42f, 0.41f, 0.39f);
    const glm::vec3 steelDark(0.18f, 0.20f, 0.23f);

    // Asphalt road corridors between blocks (indices -2..2 half-way lines)
    for (int g = -2; g <= 3; ++g)
    {
        const float offset = (static_cast<float>(g) - 0.5f) * gridSpacing;
        const float span = gridSpacing * 6.2f;
        // East-West avenue
        pushBox({m_cityCenter.x, roadY, m_cityCenter.y + offset},
                {span, 0.18f, roadHalfW * 2.0f}, asphaltCol, 300.0f + g, 0.4f);
        // North-South avenue
        pushBox({m_cityCenter.x + offset, roadY, m_cityCenter.y},
                {roadHalfW * 2.0f, 0.18f, span}, asphaltCol, 310.0f + g, 0.4f);
    }

    // Concrete sidewalk aprons beneath every city block & central paved plaza
    for (int gz = -3; gz <= 3; ++gz)
    {
        for (int gx = -3; gx <= 3; ++gx)
        {
            const float bx = m_cityCenter.x + static_cast<float>(gx) * gridSpacing;
            const float bz = m_cityCenter.y + static_cast<float>(gz) * gridSpacing;
            const float dist = glm::length(glm::vec2(bx, bz) - m_cityCenter);
            if (dist > m_cityRadius * 0.90f) continue;

            const float padSize = gridSpacing - roadHalfW * 2.0f + 0.15f;
            const float padH = (gx == 0 && gz == 0) ? 0.30f : 0.24f;
            const glm::vec3 padCol = (gx == 0 && gz == 0) ? glm::vec3(0.54f, 0.52f, 0.49f) : sidewalkCol;
            pushBox({bx, sidewalkY - 0.04f, bz}, {padSize, padH, padSize}, padCol, 350.0f + gx * 7 + gz, 0.5f);

            // Human-scale urban furniture along central plaza
            if (gx == 0 && gz == 0)
            {
                for (int side = -1; side <= 1; side += 2)
                {
                    // Low concrete seating/planter walls framing the plaza
                    pushBox({bx + side * 2.4f, sidewalkY + 0.26f, bz}, {0.42f, 0.52f, 3.6f}, wallCol, 380.0f + side, 0.2f);
                    // Plaza benches
                    pushBox({bx + side * 1.4f, sidewalkY + 0.24f, bz - 1.2f}, {0.45f, 0.22f, 1.45f}, glm::vec3(0.32f, 0.23f, 0.16f), 385.0f, 0.2f);
                    pushBox({bx + side * 1.4f, sidewalkY + 0.24f, bz + 1.2f}, {0.45f, 0.22f, 1.45f}, glm::vec3(0.32f, 0.23f, 0.16f), 386.0f, 0.2f);
                }
                // Corner bollards around plaza
                for (int sx = -1; sx <= 1; sx += 2)
                {
                    for (int sz = -1; sz <= 1; sz += 2)
                    {
                        pushBox({bx + sx * 2.8f, sidewalkY + 0.32f, bz + sz * 2.8f},
                                {0.20f, 0.64f, 0.20f}, steelDark, 390.0f, 0.3f);
                    }
                }
            }
            else if (std::abs(gx) <= 2 && std::abs(gz) <= 2 && ((gx + gz) & 1) == 0)
            {
                // Streetlights at alternating intersections
                const float lx = bx + padSize * 0.45f;
                const float lz = bz + padSize * 0.45f;
                pushBox({lx, sidewalkY + 1.6f, lz}, {0.10f, 3.2f, 0.10f}, steelDark, 400.0f + gx, 0.3f);
                pushBox({lx + 0.32f, sidewalkY + 3.15f, lz}, {0.70f, 0.10f, 0.18f}, steelDark * 1.2f, 401.0f + gz, 0.3f);
                // Sidewalk corner bollards
                pushBox({lx - 0.35f, sidewalkY + 0.28f, lz + 0.25f}, {0.16f, 0.56f, 0.16f}, wallCol * 0.9f, 405.0f, 0.2f);
            }
        }
    }

    // Perimeter concrete harbor seawall / retaining wall where the city meets the water & slope
    const int segs = 28;
    for (int i = 0; i < segs; ++i)
    {
        const float a = static_cast<float>(i) / static_cast<float>(segs) * 6.2831853f;
        const float r = m_cityRadius * 0.93f;
        const float wx = m_cityCenter.x + std::cos(a) * r;
        const float wz = m_cityCenter.y + std::sin(a) * r;
        const float segLen = (6.2831853f * r / static_cast<float>(segs)) * 1.12f;
        glm::mat4 wm(1.0f);
        wm = glm::translate(wm, glm::vec3(wx, plateauY - 0.85f, wz));
        wm = glm::rotate(wm, -a, glm::vec3(0.0f, 1.0f, 0.0f));
        wm = glm::scale(wm, glm::vec3(0.95f, 2.3f, segLen));
        instances.push_back({wm, glm::vec4(wallCol, 420.0f + i + 0.2f)});
    }

    // 8. Multi-faceted weathered geological boulders & coastal rock outcrops anchored deeply into terrain
    //    (Dedicated displaced sphere/icosahedron mesh + partCode 0.6 => natural rock strata shader, zero floating slabs!)
    std::vector<VertexPNU> rockVerts;
    std::vector<unsigned int> rockIndices;
    {
        constexpr int latSegs = 6;
        constexpr int lonSegs = 10;
        for (int lat = 0; lat <= latSegs; ++lat)
        {
            const float v = static_cast<float>(lat) / static_cast<float>(latSegs);
            const float phi = v * 3.14159265f;
            for (int lon = 0; lon <= lonSegs; ++lon)
            {
                const float u = static_cast<float>(lon) / static_cast<float>(lonSegs);
                const float theta = u * 6.2831853f;
                glm::vec3 d(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
                const float n1 = fbm(d.x * 1.9f + 2.3f, d.z * 1.9f - d.y * 1.4f + 4.1f, 3);
                const float n2 = valueNoise(d.x * 4.5f + d.y * 3.7f, d.z * 4.5f + 1.2f);
                const float rad = 0.72f + n1 * 0.42f + (n2 - 0.5f) * 0.16f;
                glm::vec3 p = d * rad;
                // Slightly flatten underside & upper ridge for grounded geological ledge silhouette
                if (p.y < -0.2f) p.y *= 0.68f;
                if (p.y > 0.35f) p.y *= 0.80f;
                rockVerts.push_back({p, glm::normalize(d), {u, v}});
            }
        }
        const int stride = lonSegs + 1;
        for (int lat = 0; lat < latSegs; ++lat)
        {
            for (int lon = 0; lon < lonSegs; ++lon)
            {
                const unsigned int i0 = static_cast<unsigned int>(lat * stride + lon);
                const unsigned int i1 = i0 + 1;
                const unsigned int i2 = i0 + stride;
                const unsigned int i3 = i2 + 1;
                rockIndices.insert(rockIndices.end(), {i0, i2, i1, i1, i2, i3});
            }
        }
        // Recompute crisp faceted/weathered vertex normals
        std::vector<glm::vec3> nAccum(rockVerts.size(), glm::vec3(0.0f));
        for (std::size_t t = 0; t + 2 < rockIndices.size(); t += 3)
        {
            const unsigned int ia = rockIndices[t], ib = rockIndices[t + 1], ic = rockIndices[t + 2];
            const glm::vec3 fn = glm::cross(rockVerts[ib].pos - rockVerts[ia].pos, rockVerts[ic].pos - rockVerts[ia].pos);
            nAccum[ia] += fn; nAccum[ib] += fn; nAccum[ic] += fn;
        }
        for (std::size_t i = 0; i < rockVerts.size(); ++i)
        {
            const float len = glm::length(nAccum[i]);
            if (len > 1e-5f) rockVerts[i].normal = nAccum[i] / len;
        }
    }

    std::vector<InstanceMatColor> rockInstances;
    std::mt19937 rockRng(5512u);
    std::uniform_real_distribution<float> rCoord(-kTerrainWorldSize * 0.42f, kTerrainWorldSize * 0.42f);
    std::uniform_real_distribution<float> r01(0.0f, 1.0f);
    for (int attempt = 0; attempt < 1100 && rockInstances.size() < 78; ++attempt)
    {
        const float rx = rCoord(rockRng);
        const float rz = rCoord(rockRng);
        if (glm::length(glm::vec2(rx, rz) - m_cityCenter) < m_cityRadius * 1.10f) continue;

        const float rh = sampleTerrainHeight(rx, rz);
        const float hx = sampleTerrainHeight(rx + 1.0f, rz) - sampleTerrainHeight(rx - 1.0f, rz);
        const float hz = sampleTerrainHeight(rx, rz + 1.0f) - sampleTerrainHeight(rx, rz - 1.0f);
        const float slope = std::sqrt(hx * hx + hz * hz) * 0.5f;
        const bool isCoast = (rh > m_waterLevel - 0.5f && rh < m_waterLevel + 2.2f);
        // Cap cliff boulders below razor-sharp mountain peaks so coarse clipmap rings never leave them floating
        const bool isCliff = (slope > 0.34f && slope < 0.72f && rh > m_waterLevel + 1.5f && rh < m_waterLevel + 19.0f);
        if (!isCoast && !isCliff) continue;

        // Require all 4 neighbor heights to be near rh (reject sharp knife ridges / pinches)
        const float hMin = std::min({
            sampleTerrainHeight(rx + 1.5f, rz), sampleTerrainHeight(rx - 1.5f, rz),
            sampleTerrainHeight(rx, rz + 1.5f), sampleTerrainHeight(rx, rz - 1.5f)
        });
        if (rh - hMin > 1.6f) continue;

        const float sx = 1.2f + r01(rockRng) * 2.2f;
        const float sy = 0.65f + r01(rockRng) * 1.15f;
        const float sz = 1.1f + r01(rockRng) * 2.1f;
        glm::mat4 rm(1.0f);
        // Anchor deeply into terrain so boulders always seat firmly in soil/sand/cliff
        rm = glm::translate(rm, glm::vec3(rx, rh - sy * 0.42f, rz));
        rm = glm::rotate(rm, r01(rockRng) * 6.2831853f, glm::vec3(0.0f, 1.0f, 0.0f));
        rm = glm::rotate(rm, (r01(rockRng) - 0.5f) * 0.28f, glm::vec3(1.0f, 0.0f, 0.0f));
        rm = glm::rotate(rm, (r01(rockRng) - 0.5f) * 0.28f, glm::vec3(0.0f, 0.0f, 1.0f));
        rm = glm::scale(rm, glm::vec3(sx, sy, sz));
        const glm::vec3 rockTint = glm::mix(glm::vec3(0.16f, 0.155f, 0.15f), glm::vec3(0.27f, 0.245f, 0.215f), r01(rockRng));
        rockInstances.push_back({rm, glm::vec4(rockTint, 500.0f + static_cast<float>(rockInstances.size()) + 0.6f)});
    }

    glGenVertexArrays(1, &m_rockVao);
    glGenBuffers(1, &m_rockVbo);
    glGenBuffers(1, &m_rockEbo);
    glGenBuffers(1, &m_rockInstVbo);
    glBindVertexArray(m_rockVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_rockVbo);
    glBufferData(GL_ARRAY_BUFFER, rockVerts.size() * sizeof(VertexPNU), rockVerts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_rockEbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, rockIndices.size() * sizeof(unsigned int), rockIndices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(offsetof(VertexPNU, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(offsetof(VertexPNU, uv)));
    glBindBuffer(GL_ARRAY_BUFFER, m_rockInstVbo);
    glBufferData(GL_ARRAY_BUFFER, rockInstances.size() * sizeof(InstanceMatColor), rockInstances.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 4; ++i)
    {
        glEnableVertexAttribArray(5 + i);
        glVertexAttribPointer(5 + i, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceMatColor),
                              reinterpret_cast<void*>(sizeof(glm::vec4) * i));
        glVertexAttribDivisor(5 + i, 1);
    }
    glEnableVertexAttribArray(9);
    glVertexAttribPointer(9, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceMatColor),
                          reinterpret_cast<void*>(offsetof(InstanceMatColor, colorMeta)));
    glVertexAttribDivisor(9, 1);
    glBindVertexArray(0);
    m_rockIndices = static_cast<GLsizei>(rockIndices.size());
    m_rockCount = static_cast<GLsizei>(rockInstances.size());

    glGenVertexArrays(1, &m_cityVao);
    glGenBuffers(1, &m_cityVbo);
    glGenBuffers(1, &m_cityEbo);
    glGenBuffers(1, &m_cityInstVbo);

    glBindVertexArray(m_cityVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_cityVbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(VertexPNU), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_cityEbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(offsetof(VertexPNU, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(offsetof(VertexPNU, uv)));

    glBindBuffer(GL_ARRAY_BUFFER, m_cityInstVbo);
    glBufferData(GL_ARRAY_BUFFER, instances.size() * sizeof(InstanceMatColor), instances.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 4; ++i)
    {
        glEnableVertexAttribArray(5 + i);
        glVertexAttribPointer(5 + i, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceMatColor),
                              reinterpret_cast<void*>(sizeof(glm::vec4) * i));
        glVertexAttribDivisor(5 + i, 1);
    }
    glEnableVertexAttribArray(9);
    glVertexAttribPointer(9, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceMatColor),
                          reinterpret_cast<void*>(offsetof(InstanceMatColor, colorMeta)));
    glVertexAttribDivisor(9, 1);
    glBindVertexArray(0);

    m_cityIndices = static_cast<GLsizei>(indices.size());
    m_cityCount = static_cast<GLsizei>(instances.size());
    m_stats.cityBuildings = instances.size();
}

void WorldShowcase::buildFoliageMeshes()
{
    // Build botanically believable multi-branching conifer mesh:
    // - Tapered rough bark trunk (uv.x = -1.0 sentinel)
    // - Irregular drooping whorls of layered branch cards (alpha-tested needle sprays in shader)
    std::vector<VertexPNU> treeVerts;
    std::vector<unsigned int> treeIdx;
    std::mt19937 meshRng(7711u);
    std::uniform_real_distribution<float> m01(0.0f, 1.0f);

    // Tapered 6-sided bark trunk from y=0.0 to y=0.92
    {
        constexpr int trunkSegs = 6;
        constexpr int trunkRings = 4;
        for (int r = 0; r <= trunkRings; ++r)
        {
            const float t = static_cast<float>(r) / static_cast<float>(trunkRings);
            const float y = t * 0.92f;
            const float rad = glm::mix(0.055f, 0.014f, t);
            for (int i = 0; i <= trunkSegs; ++i)
            {
                const float a = static_cast<float>(i) / static_cast<float>(trunkSegs) * 6.2831853f;
                const float ca = std::cos(a), sa = std::sin(a);
                treeVerts.push_back({{ca * rad, y, sa * rad}, glm::normalize(glm::vec3(ca, 0.1f, sa)), {-1.0f, t}});
            }
        }
        const int stride = trunkSegs + 1;
        for (int r = 0; r < trunkRings; ++r)
        {
            for (int i = 0; i < trunkSegs; ++i)
            {
                const unsigned int i0 = static_cast<unsigned int>(r * stride + i);
                const unsigned int i1 = i0 + 1;
                const unsigned int i2 = i0 + stride;
                const unsigned int i3 = i2 + 1;
                treeIdx.insert(treeIdx.end(), {i0, i2, i1, i1, i2, i3});
            }
        }
    }

    // Irregular drooping whorls of needle-spray branch cards
    auto addBranchCard = [&](float yAttach, float yaw, float length, float width, float droop)
    {
        const glm::vec3 fwd(std::cos(yaw), -droop, std::sin(yaw));
        const glm::vec3 right(-std::sin(yaw), 0.0f, std::cos(yaw));
        const glm::vec3 up = glm::normalize(glm::cross(right, fwd));

        // Slight V-fold camber gives each branch card volume from side views
        const unsigned int base = static_cast<unsigned int>(treeVerts.size());
        const glm::vec3 p0 = glm::vec3(0.0f, yAttach, 0.0f);
        const glm::vec3 pMid = p0 + fwd * (length * 0.52f) + up * (width * 0.12f);
        const glm::vec3 pTip = p0 + fwd * length - glm::vec3(0.0f, width * 0.18f, 0.0f);

        const glm::vec3 nLeft = glm::normalize(up * 0.85f - right * 0.35f + fwd * 0.18f);
        const glm::vec3 nRight = glm::normalize(up * 0.85f + right * 0.35f + fwd * 0.18f);
        const glm::vec3 nCenter = glm::normalize(up + fwd * 0.25f);

        treeVerts.push_back({p0 - right * (width * 0.35f), nLeft,   {0.0f, 0.0f}});
        treeVerts.push_back({p0 + right * (width * 0.35f), nRight,  {1.0f, 0.0f}});
        treeVerts.push_back({pMid - right * (width * 0.50f), nLeft, {0.0f, 0.52f}});
        treeVerts.push_back({pMid,                         nCenter, {0.5f, 0.52f}});
        treeVerts.push_back({pMid + right * (width * 0.50f), nRight,{1.0f, 0.52f}});
        treeVerts.push_back({pTip,                         nCenter, {0.5f, 1.0f}});

        treeIdx.insert(treeIdx.end(), {
            base + 0, base + 2, base + 3,
            base + 0, base + 3, base + 1,
            base + 1, base + 3, base + 4,
            base + 2, base + 5, base + 3,
            base + 3, base + 5, base + 4
        });
    };

    constexpr int numWhorls = 8;
    for (int w = 0; w < numWhorls; ++w)
    {
        const float wt = static_cast<float>(w) / static_cast<float>(numWhorls - 1);
        const float yWhorl = glm::mix(0.20f, 0.94f, wt);
        const float maxLen = glm::mix(0.42f, 0.11f, wt * 0.88f);
        const int branches = (w < 5) ? 6 : 5;
        const float baseYaw = wt * 5.1f;

        for (int b = 0; b < branches; ++b)
        {
            const float yaw = baseYaw + (static_cast<float>(b) / static_cast<float>(branches)) * 6.2831853f + (m01(meshRng) - 0.5f) * 0.45f;
            const float len = maxLen * (0.78f + m01(meshRng) * 0.36f);
            const float wid = len * (0.68f + m01(meshRng) * 0.24f);
            const float droop = glm::mix(0.32f, -0.22f, wt) + (m01(meshRng) - 0.5f) * 0.16f;
            addBranchCard(yWhorl + (m01(meshRng) - 0.5f) * 0.04f, yaw, len, wid, droop);
        }
    }
    // Leader crown tip
    addBranchCard(0.92f, 0.0f, 0.14f, 0.09f, -1.2f);
    addBranchCard(0.92f, 1.57f, 0.14f, 0.09f, -1.2f);

    // Build grass tuft mesh (3 crossed tapered blades).
    std::vector<VertexPNU> grassVerts;
    std::vector<unsigned int> grassIdx;
    for (int b = 0; b < 3; ++b)
    {
        const float a = static_cast<float>(b) * 1.0472f;
        const float ca = std::cos(a), sa = std::sin(a);
        const glm::vec3 n(-sa, 0.35f, ca);
        const unsigned int base = static_cast<unsigned int>(grassVerts.size());
        grassVerts.push_back({{-ca * 0.18f, 0.0f, -sa * 0.18f}, glm::normalize(n), {0.1f, 0.0f}});
        grassVerts.push_back({{ ca * 0.18f, 0.0f,  sa * 0.18f}, glm::normalize(n), {0.9f, 0.0f}});
        grassVerts.push_back({{ 0.0f,        1.0f,  0.0f},       {0, 1, 0},          {0.5f, 1.0f}});
        grassIdx.insert(grassIdx.end(), {base, base + 1, base + 2});
    }

    std::mt19937 rng(9001u);
    std::uniform_real_distribution<float> uRange(-kTerrainWorldSize * 0.45f, kTerrainWorldSize * 0.45f);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    std::vector<InstanceMatColor> trees;
    std::vector<InstanceMatColor> grasses;
    trees.reserve(950);
    grasses.reserve(2800);

    // Organic forest clustering driven by multi-octave density map.
    for (int i = 0; i < 8000 && trees.size() < 950; ++i)
    {
        const float wx = uRange(rng);
        const float wz = uRange(rng);
        if (glm::length(glm::vec2(wx, wz) - m_cityCenter) < m_cityRadius * 1.12f) continue;

        const float h = sampleTerrainHeight(wx, wz);
        if (h < m_waterLevel + 1.5f || h > m_waterLevel + 24.0f) continue;

        const float hx = sampleTerrainHeight(wx + 0.8f, wz) - sampleTerrainHeight(wx - 0.8f, wz);
        const float hz = sampleTerrainHeight(wx, wz + 0.8f) - sampleTerrainHeight(wx, wz - 0.8f);
        const float slope = std::sqrt(hx * hx + hz * hz) / 1.6f;
        if (slope > 0.58f) continue;

        // Cluster trees naturally into groves & clearings
        const float density = fbm(wx * 0.042f + 13.7f, wz * 0.042f - 6.1f, 3);
        if (u01(rng) > smoothstepf(0.32f, 0.72f, density)) continue;

        // Dramatic age/height variation: saplings to mature alpine conifers
        const float age = u01(rng);
        const float s = (age < 0.22f)
            ? (1.6f + u01(rng) * 1.2f)   // sapling
            : (3.4f + age * 4.4f);       // mature conifer
        const float aspectVar = 0.72f + u01(rng) * 0.36f;

        glm::mat4 m(1.0f);
        m = glm::translate(m, glm::vec3(wx, h - 0.22f, wz));
        m = glm::rotate(m, u01(rng) * 6.283185f, glm::vec3(0, 1, 0));
        m = glm::rotate(m, (u01(rng) - 0.5f) * 0.08f, glm::vec3(1, 0, 0)); // subtle natural lean
        m = glm::scale(m, glm::vec3(s * aspectVar, s, s * aspectVar));

        // Natural muted spruce/olive needle palette (readable green-olive detail in sunlit & shadowed crowns)
        const glm::vec3 spruceDark(0.105f, 0.185f, 0.102f);
        const glm::vec3 spruceOlive(0.185f, 0.255f, 0.125f);
        const glm::vec3 dryNeedle(0.215f, 0.195f, 0.105f);
        glm::vec3 col = glm::mix(spruceDark, spruceOlive, u01(rng));
        if (u01(rng) > 0.80f) col = glm::mix(col, dryNeedle, 0.42f);
        trees.push_back({m, glm::vec4(col, u01(rng))});
    }

    // Patchy dry meadow grass, scrub & fallen-needle ground cover (low & muted so they never read as yellow cones)
    for (int i = 0; i < 12000 && grasses.size() < 2800; ++i)
    {
        const float wx = uRange(rng);
        const float wz = uRange(rng);
        if (glm::length(glm::vec2(wx, wz) - m_cityCenter) < m_cityRadius * 1.08f) continue;

        const float h = sampleTerrainHeight(wx, wz);
        if (h < m_waterLevel + 0.9f || h > m_waterLevel + 18.0f) continue;

        const float patch = fbm(wx * 0.065f - 4.2f, wz * 0.065f + 9.3f, 3);
        if (patch < 0.36f) continue;

        const float s = 0.42f + u01(rng) * 0.58f;
        glm::mat4 m(1.0f);
        m = glm::translate(m, glm::vec3(wx, h - 0.06f, wz));
        m = glm::rotate(m, u01(rng) * 6.283185f, glm::vec3(0, 1, 0));
        m = glm::scale(m, glm::vec3(s * 1.65f, s * 0.42f, s * 1.65f));
        // Muted olive-green to earthy dry straw tones blending naturally into terrain_clipmap
        const glm::vec3 col = glm::mix(glm::vec3(0.08f, 0.125f, 0.048f), glm::vec3(0.18f, 0.165f, 0.078f), u01(rng));
        grasses.push_back({m, glm::vec4(col, u01(rng))});
    }

    auto uploadInstanced = [](const std::vector<VertexPNU>& v, const std::vector<unsigned int>& idx,
                              const std::vector<InstanceMatColor>& inst,
                              GLuint& vao, GLuint& vbo, GLuint& ebo, GLuint& instVbo,
                              GLsizei& outIdx, GLsizei& outCount)
    {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
        glGenBuffers(1, &instVbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(VertexPNU), v.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned int), idx.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(offsetof(VertexPNU, normal)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(VertexPNU), reinterpret_cast<void*>(offsetof(VertexPNU, uv)));
        glBindBuffer(GL_ARRAY_BUFFER, instVbo);
        glBufferData(GL_ARRAY_BUFFER, inst.size() * sizeof(InstanceMatColor), inst.data(), GL_STATIC_DRAW);
        for (int i = 0; i < 4; ++i)
        {
            glEnableVertexAttribArray(5 + i);
            glVertexAttribPointer(5 + i, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceMatColor),
                                  reinterpret_cast<void*>(sizeof(glm::vec4) * i));
            glVertexAttribDivisor(5 + i, 1);
        }
        glEnableVertexAttribArray(9);
        glVertexAttribPointer(9, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceMatColor),
                              reinterpret_cast<void*>(offsetof(InstanceMatColor, colorMeta)));
        glVertexAttribDivisor(9, 1);
        glBindVertexArray(0);
        outIdx = static_cast<GLsizei>(idx.size());
        outCount = static_cast<GLsizei>(inst.size());
    };

    uploadInstanced(treeVerts, treeIdx, trees, m_treeVao, m_treeVbo, m_treeEbo, m_treeInstVbo, m_treeIndices, m_treeCount);
    uploadInstanced(grassVerts, grassIdx, grasses, m_grassVao, m_grassVbo, m_grassEbo, m_grassInstVbo, m_grassIndices, m_grassCount);
    m_stats.treeInstances = trees.size();
    m_stats.grassInstances = grasses.size();
}

void WorldShowcase::resetParticle(Particle& p, bool randomAge)
{
    static std::mt19937 rng(4242u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    if (p.kind < 0.5f)
    {
        // Volumetric smoke puff rising from city rooftop emitters.
        const glm::vec3 base = m_smokeEmitters[static_cast<std::size_t>(p.emitter) % m_smokeEmitters.size()];
        p.maxLife = 7.0f + u01(rng) * 4.5f;
        p.life = randomAge ? u01(rng) * p.maxLife : 0.0f;
        p.pos = base + glm::vec3((u01(rng) - 0.5f) * 1.2f, p.life * 2.2f, (u01(rng) - 0.5f) * 1.2f);
        p.vel = glm::vec3(1.1f + (u01(rng) - 0.5f) * 0.7f, 2.0f + u01(rng) * 1.2f, 0.6f + (u01(rng) - 0.5f) * 0.6f);
        p.size = 1.15f + p.life * 0.40f;
        const float tone = 0.72f + u01(rng) * 0.16f;
        p.color = glm::vec3(tone, tone * 0.99f, tone * 1.03f);
        p.seed = u01(rng) * 50.0f;
    }
    else
    {
        // Subtle sunlit atmospheric dust motes / sea spray (tiny, non-distracting)
        p.maxLife = 5.0f + u01(rng) * 5.0f;
        p.life = randomAge ? u01(rng) * p.maxLife : 0.0f;
        p.pos = glm::vec3((u01(rng) - 0.5f) * 120.0f, m_waterLevel + 1.5f + u01(rng) * 28.0f, (u01(rng) - 0.5f) * 120.0f);
        p.vel = glm::vec3((u01(rng) - 0.5f) * 1.6f, 0.35f + u01(rng) * 0.55f, (u01(rng) - 0.5f) * 1.6f);
        p.size = 0.10f + u01(rng) * 0.14f;
        p.color = glm::vec3(0.95f, 0.93f, 0.88f);
        p.seed = u01(rng) * 50.0f;
    }
}

void WorldShowcase::buildParticleBuffers()
{
    constexpr int numSmoke = 120;
    constexpr int numSparks = 220;
    m_particles.resize(numSmoke + numSparks);

    for (int i = 0; i < numSmoke; ++i)
    {
        m_particles[i].kind = 0.0f;
        m_particles[i].emitter = i % static_cast<int>(std::max<std::size_t>(1, m_smokeEmitters.size()));
        resetParticle(m_particles[i], true);
    }
    for (int i = 0; i < numSparks; ++i)
    {
        m_particles[numSmoke + i].kind = 1.0f;
        resetParticle(m_particles[numSmoke + i], true);
    }

    const float quad[12] = {
        -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f,
        -0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f
    };

    glGenVertexArrays(1, &m_partVao);
    glGenBuffers(1, &m_partQuadVbo);
    glGenBuffers(1, &m_partInstVbo);

    glBindVertexArray(m_partVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_partQuadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glBindBuffer(GL_ARRAY_BUFFER, m_partInstVbo);
    glBufferData(GL_ARRAY_BUFFER, m_particles.size() * sizeof(ParticleGPU), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleGPU), reinterpret_cast<void*>(offsetof(ParticleGPU, posSize)));
    glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleGPU), reinterpret_cast<void*>(offsetof(ParticleGPU, colorLife)));
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ParticleGPU), reinterpret_cast<void*>(offsetof(ParticleGPU, seedKind)));
    glVertexAttribDivisor(3, 1);
    glBindVertexArray(0);

    m_partCount = static_cast<GLsizei>(m_particles.size());
    m_stats.smokeParticles = numSmoke;
    m_stats.sparkParticles = numSparks;
}

void WorldShowcase::update(float dt)
{
    if (!m_initialized) return;
    dt = std::clamp(dt, 0.0f, 0.05f);
    m_time += dt;

    for (Particle& p : m_particles)
    {
        p.life += dt;
        if (p.life >= p.maxLife)
        {
            resetParticle(p, false);
            continue;
        }
        p.pos += p.vel * dt;
        if (p.kind < 0.5f)
        {
            p.size += dt * 0.28f;
            p.pos.x += std::sin(m_time * 0.8f + p.seed) * dt * 0.45f;
        }
        else
        {
            p.pos.y += std::sin(m_time * 1.7f + p.seed) * dt * 0.4f;
        }
    }
}

void WorldShowcase::render(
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
)
{
    if (!m_initialized) return;

    const glm::vec3 camPos = camera.getPosition();
    const glm::vec2 camXZ(camPos.x, camPos.z);

    // 1. Geometry Clipmap Eroded Terrain with Texture Splatting & Aerial Perspective
    if (m_terrainShader.isValid())
    {
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        m_terrainShader.use();
        m_terrainShader.setMat4("uView", view);
        m_terrainShader.setMat4("uProjection", projection);
        m_terrainShader.setVec2("uCamPosXZ", camXZ);
        m_terrainShader.setFloat("uGridStep", kGridStep);
        m_terrainShader.setFloat("uTerrainWorldSize", kTerrainWorldSize);
        m_terrainShader.setFloat("uHeightScale", kHeightScale);
        m_terrainShader.setFloat("uWaterLevel", m_waterLevel);
        m_terrainShader.setVec3("uCameraPos", camPos);
        m_terrainShader.setVec3("uSunDirection", sunDirection);
        m_terrainShader.setVec3("uSunColor", sunColor);
        m_terrainShader.setFloat("uSunIntensity", sunIntensity);
        m_terrainShader.setFloat("uBloomThreshold", config.bloomThreshold);
        m_terrainShader.setFloat("uRayleighScale", config.rayleighScale);
        m_terrainShader.setFloat("uMieScale", config.mieScale);
        m_terrainShader.setFloat("uAerialPerspective", config.aerialPerspective);
        m_terrainShader.setInt("uEnableAtmosphere", config.enableAtmosphere ? 1 : 0);
        m_terrainShader.setInt("uShowClipmapLOD", showClipmapLOD ? 1 : 0);

        for (int i = 0; i < 3; ++i)
        {
            m_terrainShader.setMat4("uCascadeLightSpaces[" + std::to_string(i) + "]", cascadeMatrices[i]);
            m_terrainShader.setFloat("uCascadeSplits[" + std::to_string(i) + "]", cascadeSplits[i]);
        }

        m_terrainShader.setInt("uHeightMap", 0);
        m_terrainShader.setInt("uErosionMap", 1);
        m_terrainShader.setInt("uShadowMap", 2);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_heightTex.get());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_erosionTex.get());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D_ARRAY, shadowMapTex);

        for (int level = 0; level < kClipmapLevels; ++level)
        {
            const float scale = static_cast<float>(1 << level);
            m_terrainShader.setFloat("uScale", scale);
            m_terrainShader.setInt("uClipLevel", level);
            if (level == 0)
            {
                glBindVertexArray(m_clipCenterVao);
                glDrawElements(GL_TRIANGLES, m_clipCenterIndices, GL_UNSIGNED_INT, nullptr);
            }
            else
            {
                glBindVertexArray(m_clipRingVao);
                glDrawElements(GL_TRIANGLES, m_clipRingIndices, GL_UNSIGNED_INT, nullptr);
            }
        }
        glBindVertexArray(0);
    }

    // 2. Procedural City with Interior Mapping, Architectural Glazing & Shadow Reception
    if (m_buildingShader.isValid() && m_cityCount > 0)
    {
        m_buildingShader.use();
        m_buildingShader.setMat4("uView", view);
        m_buildingShader.setMat4("uProjection", projection);
        m_buildingShader.setVec3("uCameraPos", camPos);
        m_buildingShader.setVec3("uSunDirection", sunDirection);
        m_buildingShader.setVec3("uSunColor", sunColor);
        m_buildingShader.setFloat("uSunIntensity", sunIntensity);
        m_buildingShader.setFloat("uBloomThreshold", config.bloomThreshold);
        m_buildingShader.setFloat("uRayleighScale", config.rayleighScale);
        m_buildingShader.setFloat("uMieScale", config.mieScale);
        m_buildingShader.setFloat("uAerialPerspective", config.aerialPerspective);
        m_buildingShader.setInt("uEnableAtmosphere", config.enableAtmosphere ? 1 : 0);
        m_buildingShader.setFloat("uWaterLevel", m_waterLevel);
        for (int i = 0; i < 3; ++i)
        {
            m_buildingShader.setMat4("uCascadeLightSpaces[" + std::to_string(i) + "]", cascadeMatrices[i]);
            m_buildingShader.setFloat("uCascadeSplits[" + std::to_string(i) + "]", cascadeSplits[i]);
        }
        m_buildingShader.setInt("uShadowMap", 2);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D_ARRAY, shadowMapTex);

        glBindVertexArray(m_cityVao);
        glDrawElementsInstanced(GL_TRIANGLES, m_cityIndices, GL_UNSIGNED_INT, nullptr, m_cityCount);
        if (m_rockCount > 0)
        {
            glBindVertexArray(m_rockVao);
            glDrawElementsInstanced(GL_TRIANGLES, m_rockIndices, GL_UNSIGNED_INT, nullptr, m_rockCount);
        }
        glBindVertexArray(0);
    }

    // 3. Procedural Foliage (instanced trees + wind-swayed grass with SSS)
    if (m_foliageShader.isValid())
    {
        glDisable(GL_CULL_FACE);
        m_foliageShader.use();
        m_foliageShader.setMat4("uView", view);
        m_foliageShader.setMat4("uProjection", projection);
        m_foliageShader.setFloat("uTime", m_time);
        m_foliageShader.setFloat("uWindStrength", 1.0f);
        m_foliageShader.setVec3("uCameraPos", camPos);
        m_foliageShader.setVec3("uSunDirection", sunDirection);
        m_foliageShader.setVec3("uSunColor", sunColor);
        m_foliageShader.setFloat("uSunIntensity", sunIntensity);
        m_foliageShader.setFloat("uBloomThreshold", config.bloomThreshold);
        m_foliageShader.setFloat("uRayleighScale", config.rayleighScale);
        m_foliageShader.setFloat("uMieScale", config.mieScale);
        m_foliageShader.setFloat("uAerialPerspective", config.aerialPerspective);
        m_foliageShader.setInt("uEnableAtmosphere", config.enableAtmosphere ? 1 : 0);

        if (m_treeCount > 0)
        {
            glBindVertexArray(m_treeVao);
            glDrawElementsInstanced(GL_TRIANGLES, m_treeIndices, GL_UNSIGNED_INT, nullptr, m_treeCount);
        }
        if (m_grassCount > 0)
        {
            glBindVertexArray(m_grassVao);
            glDrawElementsInstanced(GL_TRIANGLES, m_grassIndices, GL_UNSIGNED_INT, nullptr, m_grassCount);
        }
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
    }

    // 4. Ocean Wave Spectrum
    if (m_oceanShader.isValid())
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_CULL_FACE);
        m_oceanShader.use();
        m_oceanShader.setMat4("uView", view);
        m_oceanShader.setMat4("uProjection", projection);
        m_oceanShader.setFloat("uTime", m_time);
        m_oceanShader.setVec2("uCamPosXZ", camXZ);
        m_oceanShader.setFloat("uWaterLevel", m_waterLevel);
        m_oceanShader.setFloat("uGridScale", 4.0f);
        m_oceanShader.setFloat("uTerrainWorldSize", kTerrainWorldSize);
        m_oceanShader.setFloat("uHeightScale", kHeightScale);
        m_oceanShader.setVec3("uCameraPos", camPos);
        m_oceanShader.setVec3("uSunDirection", sunDirection);
        m_oceanShader.setVec3("uSunColor", sunColor);
        m_oceanShader.setFloat("uSunIntensity", sunIntensity);
        m_oceanShader.setFloat("uBloomThreshold", config.bloomThreshold);
        m_oceanShader.setFloat("uRayleighScale", config.rayleighScale);
        m_oceanShader.setFloat("uMieScale", config.mieScale);
        m_oceanShader.setFloat("uAerialPerspective", config.aerialPerspective);
        m_oceanShader.setInt("uEnableAtmosphere", config.enableAtmosphere ? 1 : 0);
        m_oceanShader.setInt("uHeightMap", 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_heightTex.get());

        glBindVertexArray(m_oceanVao);
        glDrawElements(GL_TRIANGLES, m_oceanIndices, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
        glDisable(GL_BLEND);
    }

    // 5. Volumetric Smoke & Particle Simulation
    if (m_particleShader.isValid() && m_partCount > 0 && (config.enableVolumetricSmoke || config.enableParticles))
    {
        std::vector<ParticleGPU> gpuData;
        gpuData.reserve(m_particles.size());
        for (const Particle& p : m_particles)
        {
            if (p.kind < 0.5f && !config.enableVolumetricSmoke) continue;
            if (p.kind >= 0.5f && !config.enableParticles) continue;
            const float normLife = std::clamp(p.life / std::max(p.maxLife, 1e-4f), 0.0f, 1.0f);
            const float fade = smoothstepf(0.0f, 0.16f, normLife) * (1.0f - smoothstepf(0.65f, 1.0f, normLife));
            gpuData.push_back({glm::vec4(p.pos, p.size), glm::vec4(p.color, fade), glm::vec2(p.seed, p.kind)});
        }

        if (!gpuData.empty())
        {
            glBindBuffer(GL_ARRAY_BUFFER, m_partInstVbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, gpuData.size() * sizeof(ParticleGPU), gpuData.data());

            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            glDisable(GL_CULL_FACE);

            const glm::vec3 camRight = glm::vec3(view[0][0], view[1][0], view[2][0]);
            const glm::vec3 camUp = glm::vec3(view[0][1], view[1][1], view[2][1]);

            m_particleShader.use();
            m_particleShader.setMat4("uView", view);
            m_particleShader.setMat4("uProjection", projection);
            m_particleShader.setVec3("uCamRight", camRight);
            m_particleShader.setVec3("uCamUp", camUp);
            m_particleShader.setFloat("uTime", m_time);
            m_particleShader.setVec3("uSunDirection", sunDirection);
            m_particleShader.setVec3("uSunColor", sunColor);
            m_particleShader.setFloat("uSunIntensity", sunIntensity);
            m_particleShader.setFloat("uBloomThreshold", config.bloomThreshold);

            glBindVertexArray(m_partVao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(gpuData.size()));
            glBindVertexArray(0);

            glEnable(GL_CULL_FACE);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }
}
