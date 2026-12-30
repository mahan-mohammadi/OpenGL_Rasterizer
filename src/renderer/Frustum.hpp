#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

struct BoundingSphere
{
    glm::vec3 center{0.0f};
    float radius = 0.0f;
};

struct AABB
{
    glm::vec3 min{-0.5f};
    glm::vec3 max{0.5f};

    bool valid() const
    {
        return min.x <= max.x && min.y <= max.y && min.z <= max.z;
    }

    glm::vec3 center() const { return (min + max) * 0.5f; }
    glm::vec3 extents() const { return (max - min) * 0.5f; }

    static AABB fromSphere(const BoundingSphere& s)
    {
        return {s.center - glm::vec3(s.radius), s.center + glm::vec3(s.radius)};
    }

    AABB transformed(const glm::mat4& m) const
    {
        const glm::vec3 c = center();
        const glm::vec3 e = extents();
        const glm::vec3 worldCenter = glm::vec3(m * glm::vec4(c, 1.0f));
        const glm::vec3 worldExtent(
            std::abs(m[0][0]) * e.x + std::abs(m[1][0]) * e.y + std::abs(m[2][0]) * e.z,
            std::abs(m[0][1]) * e.x + std::abs(m[1][1]) * e.y + std::abs(m[2][1]) * e.z,
            std::abs(m[0][2]) * e.x + std::abs(m[1][2]) * e.y + std::abs(m[2][2]) * e.z
        );
        return {worldCenter - worldExtent, worldCenter + worldExtent};
    }

    void expand(const glm::vec3& p)
    {
        min = glm::min(min, p);
        max = glm::max(max, p);
    }

    static AABB empty()
    {
        constexpr float inf = std::numeric_limits<float>::max();
        return {glm::vec3(inf), glm::vec3(-inf)};
    }
};

struct Frustum
{
    std::array<glm::vec4, 6> planes{};

    static Frustum fromViewProjection(const glm::mat4& vp)
    {
        const glm::vec4 r0(vp[0][0], vp[1][0], vp[2][0], vp[3][0]);
        const glm::vec4 r1(vp[0][1], vp[1][1], vp[2][1], vp[3][1]);
        const glm::vec4 r2(vp[0][2], vp[1][2], vp[2][2], vp[3][2]);
        const glm::vec4 r3(vp[0][3], vp[1][3], vp[2][3], vp[3][3]);

        Frustum frustum;
        frustum.planes = {
            r3 + r0, // Left
            r3 - r0, // Right
            r3 + r1, // Bottom
            r3 - r1, // Top
            r3 + r2, // Near
            r3 - r2  // Far
        };

        for (glm::vec4& plane : frustum.planes)
        {
            const float len = glm::length(glm::vec3(plane));
            if (len > 1e-6f)
                plane /= len;
        }

        return frustum;
    }

    bool intersectsSphere(const BoundingSphere& sphere) const
    {
        for (const glm::vec4& plane : planes)
        {
            const float distance = glm::dot(glm::vec3(plane), sphere.center) + plane.w;
            if (distance < -sphere.radius)
                return false;
        }
        return true;
    }

    bool intersectsAABB(const AABB& box) const
    {
        for (const glm::vec4& plane : planes)
        {
            const glm::vec3 p(
                plane.x >= 0.0f ? box.max.x : box.min.x,
                plane.y >= 0.0f ? box.max.y : box.min.y,
                plane.z >= 0.0f ? box.max.z : box.min.z
            );
            if (glm::dot(glm::vec3(plane), p) + plane.w < 0.0f)
                return false;
        }
        return true;
    }
};
