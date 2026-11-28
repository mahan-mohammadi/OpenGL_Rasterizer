#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>

struct BoundingSphere
{
    glm::vec3 center{0.0f};
    float radius = 0.0f;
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
};
