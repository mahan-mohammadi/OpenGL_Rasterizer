#pragma once

#include "Frustum.hpp"
#include "GLResource.hpp"
#include "Mesh.hpp"
#include "Model.hpp"
#include "RenderConfig.hpp"
#include "game/CollisionWorld.hpp"
#include "game/Terrain.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class ThreadPool;

struct DirectionalLight
{
    glm::vec3 direction = glm::normalize(glm::vec3(-0.3f, -1.0f, -0.2f));
    glm::vec3 color = glm::vec3(1.0f, 0.96f, 0.9f);
    float intensity = 2.5f;

    glm::vec3 shadowCenter = glm::vec3(0.0f);
    float shadowOrthoHalfExtent = 12.0f;
    float shadowDistance = 15.0f;
    float shadowNearPlane = 1.0f;
    float shadowFarPlane = 30.0f;
    float cascadeMaxDistance = 75.0f;

    glm::mat4 lightSpaceMatrix(unsigned int shadowResolution = 2048) const;

    void computeCascades(
        const glm::mat4& cameraView,
        float fovDegrees,
        float aspectRatio,
        float nearPlane,
        unsigned int shadowResolution,
        std::array<float, 3>& outSplits,
        std::array<glm::mat4, 3>& outMatrices
    ) const;
};

struct PointLight
{
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    bool castsShadow = false;
};

struct ReflectionProbe
{
    glm::vec3 center{0.0f, 1.5f, -1.0f};
    glm::vec3 boxMin{-6.0f, -0.1f, -5.0f};
    glm::vec3 boxMax{6.0f, 5.0f, 6.0f};
    float blendDistance = 1.0f;
};

struct RenderItem
{
    const Mesh* mesh = nullptr;
    const Model* model = nullptr;
    glm::mat4 transform{1.0f};
    glm::mat3 normalMatrix{1.0f};
    MaterialParams material{};
    BoundingSphere localBounds{glm::vec3(0.0f), 0.8660254f};
    BoundingSphere worldBounds{glm::vec3(0.0f), 0.8660254f};
    bool castsShadow = true;
    bool isStatic = true;
    bool excludeFromProbe = false; // avoid capturing the reflective receiver itself

    // Simple built-in animation parameters for non-static items.
    glm::vec3 basePosition{0.0f};
    glm::vec3 rotationAxis{0.5f, 1.0f, 0.0f};
    float initialAngleDeg = 0.0f;
    float angularSpeedDeg = 0.0f;
    float bobAmplitude = 0.0f;
    float bobFrequency = 0.0f;
    float bobPhase = 0.0f;
};

class Scene
{
public:
    Scene() = default;

    void clear();
    void replaceWith(Scene&& replacement);
    void loadDefaultDemo();
    void loadSurvivalWorld();
    void loadShowcaseRealistic();
    void loadShowcaseStylized();
    void loadGallery(bool neon);
    void loadCrystalCavern();
    void loadAncientTemple();
    void loadOpticsLab();
    void loadReflectionLab();
    void loadAdvancedMaterialLab();
    void loadModel(const std::string& path);
    void configureImportedView(float aspect);
    void useImportedProbe();
    void loadBenchmarkScene(std::size_t objectCount);

    void update(float elapsedTime, ThreadPool* threadPool = nullptr);

    void setDirectionalLight(const DirectionalLight& light);
    const DirectionalLight& directionalLight() const;

    void addPointLight(const PointLight& light);
    const std::vector<PointLight>& pointLights() const;

    void addRenderItem(const RenderItem& item);
    const std::vector<RenderItem>& items() const;

    void setReflectionProbe(const ReflectionProbe& probe);
    const std::optional<ReflectionProbe>& reflectionProbe() const { return m_reflectionProbe; }
    void markShadowsDirty();
    std::uint64_t shadowVersion() const;

    const glm::vec3& suggestedCameraPosition() const;
    const glm::vec3& suggestedCameraTarget() const;
    void setSuggestedCamera(const glm::vec3& pos, const glm::vec3& target, float farPlane = 600.0f)
    {
        m_suggestedCameraPos = pos;
        m_suggestedCameraTarget = target;
        m_suggestedFarPlane = farPlane;
    }
    const glm::vec3& spawnPosition() const { return m_spawnPosition; }
    float suggestedFarPlane() const;
    float suggestedNearPlane() const { return m_suggestedNearPlane; }

    bool hasCollision() const { return m_collisionWorld.hasGeometry(); }
    const CollisionWorld& collisionWorld() const { return m_collisionWorld; }
    const Terrain* terrain() const { return m_terrain.get(); }

private:
    void addDefaultPointLights(const glm::vec3& center, float scale);

    std::optional<ReflectionProbe> m_reflectionProbe;
    DirectionalLight m_directionalLight{};
    std::vector<PointLight> m_pointLights;
    std::vector<std::unique_ptr<Mesh>> m_ownedMeshes;
    std::vector<std::unique_ptr<Model>> m_ownedModels;
    std::vector<ScopedTexture> m_ownedTextures;
    std::vector<RenderItem> m_items;
    std::unique_ptr<Terrain> m_terrain;
    CollisionWorld m_collisionWorld;

    glm::vec3 m_spawnPosition{0.0f, 0.0f, 0.0f};
    glm::vec3 m_suggestedCameraPos{0.0f, 0.0f, 5.0f};
    glm::vec3 m_suggestedCameraTarget{0.0f, 0.0f, 0.0f};
    float m_suggestedFarPlane = 200.0f;
    float m_suggestedNearPlane = 0.1f;
    std::optional<ReflectionProbe> m_importedBounds;
    std::uint64_t m_shadowVersion = 1;
};
