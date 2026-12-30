#include "Geometry.hpp"

#include <glm/gtc/constants.hpp>

#include <cmath>

namespace Geometry
{
    namespace
    {
        void computeOrthogonalTangent(
            const glm::vec3& normal,
            const glm::vec3& rawTangent,
            glm::vec3& outTangent,
            glm::vec3& outBitangent
        )
        {
            glm::vec3 t = rawTangent - normal * glm::dot(normal, rawTangent);
            if (glm::dot(t, t) < 1e-6f)
            {
                const glm::vec3 up = (std::abs(normal.y) < 0.99f)
                    ? glm::vec3(0.0f, 1.0f, 0.0f)
                    : glm::vec3(1.0f, 0.0f, 0.0f);
                t = glm::cross(up, normal);
            }
            outTangent = glm::normalize(t);
            outBitangent = glm::normalize(glm::cross(normal, outTangent));
        }
    }

    std::unique_ptr<Mesh> createSphere(
        float radius,
        unsigned int rings,
        unsigned int sectors,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        vertices.reserve((rings + 1) * (sectors + 1));
        indices.reserve(rings * sectors * 6);

        const float pi = glm::pi<float>();
        const float twoPi = glm::two_pi<float>();

        for (unsigned int r = 0; r <= rings; ++r)
        {
            const float v = static_cast<float>(r) / static_cast<float>(rings);
            const float phi = v * pi;
            const float sinPhi = std::sin(phi);
            const float cosPhi = std::cos(phi);

            for (unsigned int s = 0; s <= sectors; ++s)
            {
                const float u = static_cast<float>(s) / static_cast<float>(sectors);
                const float theta = u * twoPi;
                const float sinTheta = std::sin(theta);
                const float cosTheta = std::cos(theta);

                const glm::vec3 normal(cosTheta * sinPhi, cosPhi, sinTheta * sinPhi);
                const glm::vec3 rawTangent(-sinTheta, 0.0f, cosTheta);

                Vertex vert{};
                vert.position = normal * radius;
                vert.normal = glm::normalize(normal);
                vert.texCoords = glm::vec2(u, 1.0f - v);
                computeOrthogonalTangent(vert.normal, rawTangent, vert.tangent, vert.bitangent);
                vertices.push_back(vert);
            }
        }

        const unsigned int stride = sectors + 1;
        for (unsigned int r = 0; r < rings; ++r)
        {
            for (unsigned int s = 0; s < sectors; ++s)
            {
                const unsigned int i0 = r * stride + s;
                const unsigned int i1 = i0 + 1;
                const unsigned int i2 = (r + 1) * stride + s;
                const unsigned int i3 = i2 + 1;

                indices.push_back(i0);
                indices.push_back(i1);
                indices.push_back(i2);

                indices.push_back(i1);
                indices.push_back(i3);
                indices.push_back(i2);
            }
        }

        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }

    std::unique_ptr<Mesh> createTorus(
        float majorRadius,
        float minorRadius,
        unsigned int majorSegments,
        unsigned int minorSegments,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        vertices.reserve((majorSegments + 1) * (minorSegments + 1));
        indices.reserve(majorSegments * minorSegments * 6);

        const float twoPi = glm::two_pi<float>();

        for (unsigned int i = 0; i <= majorSegments; ++i)
        {
            const float u = static_cast<float>(i) / static_cast<float>(majorSegments);
            const float theta = u * twoPi;
            const float cosT = std::cos(theta);
            const float sinT = std::sin(theta);

            for (unsigned int j = 0; j <= minorSegments; ++j)
            {
                const float v = static_cast<float>(j) / static_cast<float>(minorSegments);
                const float phi = v * twoPi;
                const float cosP = std::cos(phi);
                const float sinP = std::sin(phi);

                const float ringRadius = majorRadius + minorRadius * cosP;
                const glm::vec3 pos(ringRadius * cosT, minorRadius * sinP, ringRadius * sinT);
                const glm::vec3 normal(cosP * cosT, sinP, cosP * sinT);
                const glm::vec3 rawTangent(-sinT, 0.0f, cosT);

                Vertex vert{};
                vert.position = pos;
                vert.normal = glm::normalize(normal);
                vert.texCoords = glm::vec2(u * 4.0f, v);
                computeOrthogonalTangent(vert.normal, rawTangent, vert.tangent, vert.bitangent);
                vertices.push_back(vert);
            }
        }

        const unsigned int stride = minorSegments + 1;
        for (unsigned int i = 0; i < majorSegments; ++i)
        {
            for (unsigned int j = 0; j < minorSegments; ++j)
            {
                const unsigned int i0 = i * stride + j;
                const unsigned int i1 = i0 + 1;
                const unsigned int i2 = (i + 1) * stride + j;
                const unsigned int i3 = i2 + 1;

                indices.push_back(i0);
                indices.push_back(i2);
                indices.push_back(i1);

                indices.push_back(i1);
                indices.push_back(i2);
                indices.push_back(i3);
            }
        }

        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }

    std::unique_ptr<Mesh> createCylinder(
        float radius,
        float height,
        unsigned int segments,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        const float halfH = 0.5f * height;
        const float twoPi = glm::two_pi<float>();

        // Side vertices (two rings)
        for (unsigned int yIdx = 0; yIdx <= 1; ++yIdx)
        {
            const float y = (yIdx == 0) ? -halfH : halfH;
            const float v = static_cast<float>(yIdx);
            for (unsigned int s = 0; s <= segments; ++s)
            {
                const float u = static_cast<float>(s) / static_cast<float>(segments);
                const float angle = u * twoPi;
                const float c = std::cos(angle);
                const float sn = std::sin(angle);

                Vertex vert{};
                vert.position = glm::vec3(radius * c, y, radius * sn);
                vert.normal = glm::normalize(glm::vec3(c, 0.0f, sn));
                vert.texCoords = glm::vec2(u * 2.0f, v);
                computeOrthogonalTangent(vert.normal, glm::vec3(-sn, 0.0f, c), vert.tangent, vert.bitangent);
                vertices.push_back(vert);
            }
        }

        const unsigned int stride = segments + 1;
        for (unsigned int s = 0; s < segments; ++s)
        {
            const unsigned int i0 = s;
            const unsigned int i1 = s + 1;
            const unsigned int i2 = stride + s;
            const unsigned int i3 = stride + s + 1;

            indices.push_back(i0);
            indices.push_back(i2);
            indices.push_back(i1);

            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i3);
        }

        // Top and bottom caps
        auto addCap = [&](float y, float normalY, bool flipWinding)
        {
            const unsigned int centerIdx = static_cast<unsigned int>(vertices.size());
            Vertex center{};
            center.position = glm::vec3(0.0f, y, 0.0f);
            center.normal = glm::vec3(0.0f, normalY, 0.0f);
            center.texCoords = glm::vec2(0.5f, 0.5f);
            center.tangent = glm::vec3(1.0f, 0.0f, 0.0f);
            center.bitangent = glm::vec3(0.0f, 0.0f, normalY > 0.0f ? -1.0f : 1.0f);
            vertices.push_back(center);

            const unsigned int ringStart = static_cast<unsigned int>(vertices.size());
            for (unsigned int s = 0; s <= segments; ++s)
            {
                const float u = static_cast<float>(s) / static_cast<float>(segments);
                const float angle = u * twoPi;
                const float c = std::cos(angle);
                const float sn = std::sin(angle);

                Vertex vert{};
                vert.position = glm::vec3(radius * c, y, radius * sn);
                vert.normal = center.normal;
                vert.texCoords = glm::vec2(0.5f + 0.5f * c, 0.5f + 0.5f * sn);
                vert.tangent = center.tangent;
                vert.bitangent = center.bitangent;
                vertices.push_back(vert);
            }

            for (unsigned int s = 0; s < segments; ++s)
            {
                if (flipWinding)
                {
                    indices.push_back(centerIdx);
                    indices.push_back(ringStart + s);
                    indices.push_back(ringStart + s + 1);
                }
                else
                {
                    indices.push_back(centerIdx);
                    indices.push_back(ringStart + s + 1);
                    indices.push_back(ringStart + s);
                }
            }
        };

        addCap(halfH, 1.0f, false);
        addCap(-halfH, -1.0f, true);

        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }

    std::unique_ptr<Mesh> createCrystal(
        float radius,
        float height,
        unsigned int sides,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        const float halfH = 0.5f * height;
        const float twoPi = glm::two_pi<float>();

        auto addTriangle = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
        {
            const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
            glm::vec3 t{};
            glm::vec3 bt{};
            computeOrthogonalTangent(n, b - a, t, bt);

            const unsigned int base = static_cast<unsigned int>(vertices.size());
            vertices.push_back({a, n, {0.5f, 1.0f}, t, bt});
            vertices.push_back({b, n, {0.0f, 0.0f}, t, bt});
            vertices.push_back({c, n, {1.0f, 0.0f}, t, bt});
            indices.push_back(base);
            indices.push_back(base + 1);
            indices.push_back(base + 2);
        };

        const glm::vec3 top(0.0f, halfH, 0.0f);
        const glm::vec3 bottom(0.0f, -halfH, 0.0f);

        for (unsigned int i = 0; i < sides; ++i)
        {
            const float a0 = (static_cast<float>(i) / static_cast<float>(sides)) * twoPi;
            const float a1 = (static_cast<float>(i + 1) / static_cast<float>(sides)) * twoPi;
            const glm::vec3 p0(radius * std::cos(a0), 0.0f, radius * std::sin(a0));
            const glm::vec3 p1(radius * std::cos(a1), 0.0f, radius * std::sin(a1));

            addTriangle(top, p1, p0);
            addTriangle(bottom, p0, p1);
        }

        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }

    std::unique_ptr<Mesh> createPlane(
        float width,
        float depth,
        float uvTiling,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        const float hw = 0.5f * width;
        const float hd = 0.5f * depth;

        const glm::vec3 normal(0.0f, 1.0f, 0.0f);
        const glm::vec3 tangent(1.0f, 0.0f, 0.0f);
        const glm::vec3 bitangent(0.0f, 0.0f, -1.0f);

        const std::vector<Vertex> vertices = {
            {{-hw, 0.0f,  hd}, normal, {0.0f,     0.0f},     tangent, bitangent},
            {{ hw, 0.0f,  hd}, normal, {uvTiling, 0.0f},     tangent, bitangent},
            {{ hw, 0.0f, -hd}, normal, {uvTiling, uvTiling}, tangent, bitangent},
            {{-hw, 0.0f, -hd}, normal, {0.0f,     uvTiling}, tangent, bitangent}
        };

        const std::vector<unsigned int> indices = {0, 1, 2, 2, 3, 0};
        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }

    std::unique_ptr<Mesh> createSmoothBox(
        const glm::vec3& halfExtents,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        std::vector<Vertex> vertices = {
            {{-halfExtents.x, -halfExtents.y,  halfExtents.z}, {-1, -1,  1}, {0, 0}, {}, {}},
            {{ halfExtents.x, -halfExtents.y,  halfExtents.z}, { 1, -1,  1}, {1, 0}, {}, {}},
            {{ halfExtents.x,  halfExtents.y,  halfExtents.z}, { 1,  1,  1}, {1, 1}, {}, {}},
            {{-halfExtents.x,  halfExtents.y,  halfExtents.z}, {-1,  1,  1}, {0, 1}, {}, {}},
            {{-halfExtents.x, -halfExtents.y, -halfExtents.z}, {-1, -1, -1}, {0, 0}, {}, {}},
            {{ halfExtents.x, -halfExtents.y, -halfExtents.z}, { 1, -1, -1}, {1, 0}, {}, {}},
            {{ halfExtents.x,  halfExtents.y, -halfExtents.z}, { 1,  1, -1}, {1, 1}, {}, {}},
            {{-halfExtents.x,  halfExtents.y, -halfExtents.z}, {-1,  1, -1}, {0, 1}, {}, {}}
        };

        for (Vertex& v : vertices)
            v.normal = glm::normalize(v.normal);

        const std::vector<unsigned int> indices = {
            0,1,2, 2,3,0,
            5,4,7, 7,6,5,
            4,0,3, 3,7,4,
            1,5,6, 6,2,1,
            3,2,6, 6,7,3,
            4,5,1, 1,0,4
        };

        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }

    std::unique_ptr<Mesh> createBox(
        const glm::vec3& halfExtents,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material
    )
    {
        const float hx = halfExtents.x;
        const float hy = halfExtents.y;
        const float hz = halfExtents.z;

        std::vector<Vertex> vertices;
        vertices.reserve(24);
        std::vector<unsigned int> indices;
        indices.reserve(36);

        auto addFace = [&](const glm::vec3& p0, const glm::vec3& p1,
                           const glm::vec3& p2, const glm::vec3& p3,
                           const glm::vec3& normal)
        {
            glm::vec3 tangent{};
            glm::vec3 bitangent{};
            computeOrthogonalTangent(normal, p1 - p0, tangent, bitangent);

            const unsigned int base = static_cast<unsigned int>(vertices.size());
            vertices.push_back({p0, normal, {0.0f, 0.0f}, tangent, bitangent});
            vertices.push_back({p1, normal, {1.0f, 0.0f}, tangent, bitangent});
            vertices.push_back({p2, normal, {1.0f, 1.0f}, tangent, bitangent});
            vertices.push_back({p3, normal, {0.0f, 1.0f}, tangent, bitangent});

            indices.push_back(base + 0);
            indices.push_back(base + 1);
            indices.push_back(base + 2);
            indices.push_back(base + 2);
            indices.push_back(base + 3);
            indices.push_back(base + 0);
        };

        // +Z front
        addFace({-hx, -hy,  hz}, { hx, -hy,  hz}, { hx,  hy,  hz}, {-hx,  hy,  hz}, { 0.0f,  0.0f,  1.0f});
        // -Z back
        addFace({ hx, -hy, -hz}, {-hx, -hy, -hz}, {-hx,  hy, -hz}, { hx,  hy, -hz}, { 0.0f,  0.0f, -1.0f});
        // -X left
        addFace({-hx, -hy, -hz}, {-hx, -hy,  hz}, {-hx,  hy,  hz}, {-hx,  hy, -hz}, {-1.0f,  0.0f,  0.0f});
        // +X right
        addFace({ hx, -hy,  hz}, { hx, -hy, -hz}, { hx,  hy, -hz}, { hx,  hy,  hz}, { 1.0f,  0.0f,  0.0f});
        // +Y top
        addFace({-hx,  hy,  hz}, { hx,  hy,  hz}, { hx,  hy, -hz}, {-hx,  hy, -hz}, { 0.0f,  1.0f,  0.0f});
        // -Y bottom
        addFace({-hx, -hy, -hz}, { hx, -hy, -hz}, { hx, -hy,  hz}, {-hx, -hy,  hz}, { 0.0f, -1.0f,  0.0f});

        return std::make_unique<Mesh>(vertices, indices, textures, material);
    }
}
