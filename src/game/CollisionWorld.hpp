#pragma once

#include "Terrain.hpp"

#include <glm/glm.hpp>

#include <vector>

struct AABBCollider
{
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

struct CylinderCollider
{
    glm::vec3 baseCenter{0.0f}; // Bottom center (x, y_bottom, z)
    float radius = 0.5f;
    float height = 1.0f;
};

struct SupportSample
{
    bool valid = false;
    float height = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
};

class CollisionWorld
{
public:
    void clear();

    void setTerrain(const Terrain* terrain, float boundaryMargin = 2.0f);
    const Terrain* terrain() const { return m_terrain; }
    bool hasTerrain() const { return m_terrain != nullptr; }
    bool hasGeometry() const
    {
        return m_terrain != nullptr || !m_aabbs.empty() || !m_cylinders.empty();
    }

    void addAABB(const glm::vec3& min, const glm::vec3& max);
    void addBoxFromCenter(const glm::vec3& center, const glm::vec3& halfExtents);
    void addCylinder(const glm::vec3& baseCenter, float radius, float height);

    const std::vector<AABBCollider>& aabbs() const { return m_aabbs; }
    const std::vector<CylinderCollider>& cylinders() const { return m_cylinders; }

    float worldHalfExtent() const;

    // Clamps player XZ position inside playable terrain bounds (if terrain is attached).
    void clampToWorldBounds(glm::vec3& feetPos, float playerRadius) const;

    // Resolves horizontal overlap against solid AABBs and cylinders for a vertical player capsule/cylinder.
    // Colliders whose top is at or below (feetPos.y + stepHeight) are treated as step-up/walkable surfaces.
    void resolveHorizontal(
        glm::vec3& feetPos,
        float playerRadius,
        float playerHeight,
        float stepHeight
    ) const;

    // Finds the highest walkable surface beneath the player's footprint that is <= (feetPos.y + maxStepUp).
    SupportSample sampleSupport(
        const glm::vec3& feetPos,
        float playerRadius,
        float maxStepUp
    ) const;

    // Returns true if the player's head hits the underside of an overhead AABB.
    // outCeilingY is set to the lowest blocking ceiling bottom Y.
    bool checkCeiling(
        const glm::vec3& feetPos,
        float playerRadius,
        float playerHeight,
        float& outCeilingY
    ) const;

private:
    const Terrain* m_terrain = nullptr;
    float m_boundaryMargin = 2.0f;
    std::vector<AABBCollider> m_aabbs;
    std::vector<CylinderCollider> m_cylinders;
};
