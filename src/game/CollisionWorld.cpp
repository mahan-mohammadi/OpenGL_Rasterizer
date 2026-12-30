#include "CollisionWorld.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

void CollisionWorld::clear()
{
    m_terrain = nullptr;
    m_boundaryMargin = 2.0f;
    m_aabbs.clear();
    m_cylinders.clear();
}

void CollisionWorld::setTerrain(const Terrain* terrain, float boundaryMargin)
{
    m_terrain = terrain;
    m_boundaryMargin = std::max(0.0f, boundaryMargin);
}

void CollisionWorld::addAABB(const glm::vec3& min, const glm::vec3& max)
{
    m_aabbs.push_back(AABBCollider{
        glm::min(min, max),
        glm::max(min, max)
    });
}

void CollisionWorld::addBoxFromCenter(const glm::vec3& center, const glm::vec3& halfExtents)
{
    const glm::vec3 absExt = glm::abs(halfExtents);
    m_aabbs.push_back(AABBCollider{
        center - absExt,
        center + absExt
    });
}

void CollisionWorld::addCylinder(const glm::vec3& baseCenter, float radius, float height)
{
    m_cylinders.push_back(CylinderCollider{
        baseCenter,
        std::max(0.0f, radius),
        std::max(0.0f, height)
    });
}

float CollisionWorld::worldHalfExtent() const
{
    if (!m_terrain)
        return std::numeric_limits<float>::infinity();
    return std::max(1.0f, m_terrain->halfSize() - m_boundaryMargin);
}

void CollisionWorld::clampToWorldBounds(glm::vec3& feetPos, float playerRadius) const
{
    if (!m_terrain)
        return;

    const float limit = std::max(0.5f, worldHalfExtent() - playerRadius);
    feetPos.x = std::clamp(feetPos.x, -limit, limit);
    feetPos.z = std::clamp(feetPos.z, -limit, limit);
}

void CollisionWorld::resolveHorizontal(
    glm::vec3& feetPos,
    float playerRadius,
    float playerHeight,
    float stepHeight
) const
{
    const float safeRadius = std::max(0.01f, playerRadius);
    const float bodyBottom = feetPos.y + std::max(0.0f, stepHeight);
    const float bodyTop = feetPos.y + std::max(0.1f, playerHeight);

    // Multiple iterations handle corners between adjacent walls/trunks cleanly.
    for (int iter = 0; iter < 4; ++iter)
    {
        bool adjusted = false;

        // 1. Cylinder colliders (tree trunks, pillars, round boulders)
        for (const CylinderCollider& cyl : m_cylinders)
        {
            const float cylBottom = cyl.baseCenter.y;
            const float cylTop = cyl.baseCenter.y + cyl.height;
            if (bodyTop <= cylBottom || bodyBottom >= cylTop)
                continue;

            const float dx = feetPos.x - cyl.baseCenter.x;
            const float dz = feetPos.z - cyl.baseCenter.z;
            const float minDist = safeRadius + cyl.radius;
            const float distSq = dx * dx + dz * dz;

            if (distSq < minDist * minDist)
            {
                const float dist = std::sqrt(distSq);
                if (dist > 1e-5f)
                {
                    const float push = minDist - dist;
                    feetPos.x += (dx / dist) * push;
                    feetPos.z += (dz / dist) * push;
                }
                else
                {
                    feetPos.x += minDist;
                }
                adjusted = true;
            }
        }

        // 2. Axis-aligned box colliders (walls, shelter, crates, ledges)
        for (const AABBCollider& box : m_aabbs)
        {
            if (bodyTop <= box.min.y || bodyBottom >= box.max.y)
                continue;

            const float closestX = std::clamp(feetPos.x, box.min.x, box.max.x);
            const float closestZ = std::clamp(feetPos.z, box.min.z, box.max.z);
            const float dx = feetPos.x - closestX;
            const float dz = feetPos.z - closestZ;
            const float distSq = dx * dx + dz * dz;

            if (distSq < safeRadius * safeRadius)
            {
                if (distSq > 1e-8f)
                {
                    const float dist = std::sqrt(distSq);
                    const float push = safeRadius - dist;
                    feetPos.x += (dx / dist) * push;
                    feetPos.z += (dz / dist) * push;
                }
                else
                {
                    // Player center is inside the box XZ rectangle; push out along minimum penetration axis.
                    const float penLeft = std::abs(feetPos.x - box.min.x);
                    const float penRight = std::abs(box.max.x - feetPos.x);
                    const float penFront = std::abs(feetPos.z - box.min.z);
                    const float penBack = std::abs(box.max.z - feetPos.z);
                    const float minPen = std::min({penLeft, penRight, penFront, penBack});

                    if (minPen == penLeft)
                        feetPos.x = box.min.x - safeRadius;
                    else if (minPen == penRight)
                        feetPos.x = box.max.x + safeRadius;
                    else if (minPen == penFront)
                        feetPos.z = box.min.z - safeRadius;
                    else
                        feetPos.z = box.max.z + safeRadius;
                }
                adjusted = true;
            }
        }

        clampToWorldBounds(feetPos, safeRadius);
        if (!adjusted)
            break;
    }
}

SupportSample CollisionWorld::sampleSupport(
    const glm::vec3& feetPos,
    float playerRadius,
    float maxStepUp
) const
{
    SupportSample best;
    const float maxAllowedY = feetPos.y + std::max(0.0f, maxStepUp);
    const float safeRadius = std::max(0.01f, playerRadius);

    // 1. Terrain support (center exact height & normal)
    if (m_terrain)
    {
        best.valid = true;
        best.height = m_terrain->heightAt(feetPos.x, feetPos.z);
        best.normal = m_terrain->normalAt(feetPos.x, feetPos.z);
    }

    // 2. Top faces of AABBs overlapping the player's horizontal footprint
    for (const AABBCollider& box : m_aabbs)
    {
        if (box.max.y > maxAllowedY)
            continue;

        const float closestX = std::clamp(feetPos.x, box.min.x, box.max.x);
        const float closestZ = std::clamp(feetPos.z, box.min.z, box.max.z);
        const float dx = feetPos.x - closestX;
        const float dz = feetPos.z - closestZ;
        if (dx * dx + dz * dz <= safeRadius * safeRadius)
        {
            if (!best.valid || box.max.y > best.height)
            {
                best.valid = true;
                best.height = box.max.y;
                best.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }
    }

    // 3. Top faces of cylinders overlapping the player's horizontal footprint
    for (const CylinderCollider& cyl : m_cylinders)
    {
        const float cylTop = cyl.baseCenter.y + cyl.height;
        if (cylTop > maxAllowedY)
            continue;

        const float dx = feetPos.x - cyl.baseCenter.x;
        const float dz = feetPos.z - cyl.baseCenter.z;
        const float rSum = safeRadius + cyl.radius;
        if (dx * dx + dz * dz <= rSum * rSum)
        {
            if (!best.valid || cylTop > best.height)
            {
                best.valid = true;
                best.height = cylTop;
                best.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }
    }

    return best;
}

bool CollisionWorld::checkCeiling(
    const glm::vec3& feetPos,
    float playerRadius,
    float playerHeight,
    float& outCeilingY
) const
{
    const float safeRadius = std::max(0.01f, playerRadius);
    const float headTop = feetPos.y + std::max(0.1f, playerHeight);
    bool hit = false;
    float lowestCeiling = std::numeric_limits<float>::infinity();

    for (const AABBCollider& box : m_aabbs)
    {
        // Only treat box underside as ceiling if player's body is below the box center/top
        if (feetPos.y >= box.min.y || headTop <= box.min.y)
            continue;

        const float closestX = std::clamp(feetPos.x, box.min.x, box.max.x);
        const float closestZ = std::clamp(feetPos.z, box.min.z, box.max.z);
        const float dx = feetPos.x - closestX;
        const float dz = feetPos.z - closestZ;
        if (dx * dx + dz * dz < safeRadius * safeRadius)
        {
            if (box.min.y < lowestCeiling)
            {
                lowestCeiling = box.min.y;
                hit = true;
            }
        }
    }

    if (hit)
        outCeilingY = lowestCeiling;
    return hit;
}
