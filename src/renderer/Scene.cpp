#include "Scene.hpp"
#include "Geometry.hpp"
#include "ThreadPool.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace
{
    void updateItemTransform(RenderItem& item, float elapsedTime)
    {
        glm::vec3 pos = item.basePosition;
        if (item.bobAmplitude != 0.0f)
            pos.y += item.bobAmplitude * std::sin(elapsedTime * item.bobFrequency + item.bobPhase);

        glm::mat4 modelMatrix(1.0f);
        modelMatrix = glm::translate(modelMatrix, pos);
        const float angle = item.initialAngleDeg + elapsedTime * item.angularSpeedDeg;
        if (angle != 0.0f)
        {
            modelMatrix = glm::rotate(
                modelMatrix,
                glm::radians(angle),
                glm::normalize(item.rotationAxis)
            );
        }
        item.transform = modelMatrix;
        item.normalMatrix = glm::mat3(glm::transpose(glm::inverse(modelMatrix)));

        const glm::vec3 scaleX(item.transform[0]);
        const glm::vec3 scaleY(item.transform[1]);
        const glm::vec3 scaleZ(item.transform[2]);
        const float maxScale = std::max({glm::length(scaleX), glm::length(scaleY), glm::length(scaleZ)});

        item.worldBounds.center = glm::vec3(item.transform * glm::vec4(item.localBounds.center, 1.0f));
        item.worldBounds.radius = item.localBounds.radius * maxScale;
    }

    ScopedTexture createRGBTexture2D(int size, const std::vector<unsigned char>& rgb, bool srgb = false)
    {
        ScopedTexture tex;
        glGenTextures(1, tex.ptr());
        glBindTexture(GL_TEXTURE_2D, tex.get());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        const GLint internalFormat = srgb ? GL_SRGB8 : GL_RGB;
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
        return tex;
    }
}

glm::mat4 DirectionalLight::lightSpaceMatrix(unsigned int shadowResolution) const
{
    const glm::vec3 dir = glm::normalize(direction);
    const glm::vec3 up = (std::abs(dir.y) < 0.99f)
        ? glm::vec3(0.0f, 1.0f, 0.0f)
        : glm::vec3(0.0f, 0.0f, 1.0f);

    const glm::mat4 lightView = glm::lookAt(
        shadowCenter - dir * shadowDistance,
        shadowCenter,
        up
    );

    const float texelSize = (2.0f * shadowOrthoHalfExtent) /
                            static_cast<float>(std::max(1u, shadowResolution));
    const glm::vec3 centerLightSpace = glm::vec3(lightView * glm::vec4(shadowCenter, 1.0f));
    const float snappedX = std::floor(centerLightSpace.x / texelSize) * texelSize;
    const float snappedY = std::floor(centerLightSpace.y / texelSize) * texelSize;

    const glm::mat4 lightProjection = glm::ortho(
        snappedX - shadowOrthoHalfExtent, snappedX + shadowOrthoHalfExtent,
        snappedY - shadowOrthoHalfExtent, snappedY + shadowOrthoHalfExtent,
        shadowNearPlane, shadowFarPlane
    );

    return lightProjection * lightView;
}

void DirectionalLight::computeCascades(
    const glm::mat4& cameraView,
    float fovDegrees,
    float aspectRatio,
    float nearPlane,
    unsigned int shadowResolution,
    std::array<float, 3>& outSplits,
    std::array<glm::mat4, 3>& outMatrices
) const
{
    constexpr std::size_t kCascades = 3;
    constexpr float lambda = 0.65f;
    const float safeNear = std::max(0.001f, nearPlane);
    const float safeFar = std::max(safeNear * 2.0f, cascadeMaxDistance);
    const float safeAspect = (aspectRatio > 0.0f) ? aspectRatio : 1.0f;

    const glm::vec3 dir = glm::normalize(direction);
    const glm::vec3 up = (std::abs(dir.y) < 0.99f)
        ? glm::vec3(0.0f, 1.0f, 0.0f)
        : glm::vec3(0.0f, 0.0f, 1.0f);

    float prevSplit = safeNear;
    for (std::size_t c = 0; c < kCascades; ++c)
    {
        const float p = static_cast<float>(c + 1) / static_cast<float>(kCascades);
        const float logSplit = safeNear * std::pow(safeFar / safeNear, p);
        const float uniSplit = safeNear + (safeFar - safeNear) * p;
        const float splitDist = lambda * logSplit + (1.0f - lambda) * uniSplit;
        outSplits[c] = splitDist;

        const glm::mat4 sliceProj = glm::perspective(
            glm::radians(fovDegrees),
            safeAspect,
            prevSplit,
            splitDist
        );
        const glm::mat4 invViewProj = glm::inverse(sliceProj * cameraView);

        std::array<glm::vec3, 8> corners{};
        glm::vec3 center(0.0f);
        std::size_t idx = 0;
        for (int x = 0; x < 2; ++x)
        {
            for (int y = 0; y < 2; ++y)
            {
                for (int z = 0; z < 2; ++z)
                {
                    const glm::vec4 pt = invViewProj * glm::vec4(
                        2.0f * static_cast<float>(x) - 1.0f,
                        2.0f * static_cast<float>(y) - 1.0f,
                        2.0f * static_cast<float>(z) - 1.0f,
                        1.0f
                    );
                    corners[idx] = glm::vec3(pt) / pt.w;
                    center += corners[idx];
                    ++idx;
                }
            }
        }
        center /= 8.0f;

        float radius = 0.0f;
        for (const glm::vec3& corner : corners)
            radius = std::max(radius, glm::length(corner - center));
        radius = std::max(2.0f, std::ceil(radius * 16.0f) / 16.0f);

        const float zBackup = std::max(25.0f, radius * 2.0f);
        const glm::mat4 lightView = glm::lookAt(
            center - dir * (radius + zBackup),
            center,
            up
        );

        const float texelSize = (2.0f * radius) / static_cast<float>(std::max(1u, shadowResolution));
        const glm::vec3 centerLight = glm::vec3(lightView * glm::vec4(center, 1.0f));
        const float snappedX = std::floor(centerLight.x / texelSize) * texelSize;
        const float snappedY = std::floor(centerLight.y / texelSize) * texelSize;

        const glm::mat4 lightProj = glm::ortho(
            snappedX - radius, snappedX + radius,
            snappedY - radius, snappedY + radius,
            0.1f, radius * 2.0f + zBackup
        );

        outMatrices[c] = lightProj * lightView;
        prevSplit = splitDist;
    }
}

void Scene::replaceWith(Scene&& replacement)
{
    const auto previous = m_shadowVersion;
    *this = std::move(replacement);
    m_collisionWorld.setTerrain(m_terrain.get());
    m_shadowVersion = previous + 1;
}

void Scene::clear()
{
    m_reflectionProbe.reset();
    m_importedBounds.reset();
    m_collisionWorld.clear();
    m_terrain.reset();
    m_spawnPosition = glm::vec3(0.0f);
    m_suggestedNearPlane = 0.1f;
    m_items.clear();
    m_pointLights.clear();
    m_ownedMeshes.clear();
    m_ownedModels.clear();
    m_ownedTextures.clear();
    m_directionalLight = DirectionalLight{};
    m_suggestedCameraPos = glm::vec3(0.0f, 0.0f, 5.0f);
    m_suggestedCameraTarget = glm::vec3(0.0f, 0.0f, 0.0f);
    m_suggestedFarPlane = 200.0f;
    markShadowsDirty();
}

void Scene::addDefaultPointLights(const glm::vec3& center, float scale)
{
    m_pointLights = {
        {center + glm::vec3( 2.0f,  1.5f,  2.0f) * scale, {1.0f, 0.25f, 0.18f}, 6.0f * scale, true},
        {center + glm::vec3(-2.0f,  1.0f,  1.0f) * scale, {0.2f, 0.45f, 1.0f},  6.0f * scale, false},
        {center + glm::vec3( 0.0f,  2.5f, -3.0f) * scale, {0.25f, 1.0f, 0.45f}, 5.0f * scale, false},
        {center + glm::vec3( 2.0f, -1.5f, -2.0f) * scale, {1.0f, 0.65f, 0.2f},  5.0f * scale, false}
    };
}

void Scene::loadDefaultDemo()
{
    clear();

    std::vector<Vertex> vertices = {
        {{-0.5f,-0.5f, 0.5f}, {-1,-1, 1}, {0,0}, {}, {}},
        {{ 0.5f,-0.5f, 0.5f}, { 1,-1, 1}, {1,0}, {}, {}},
        {{ 0.5f, 0.5f, 0.5f}, { 1, 1, 1}, {1,1}, {}, {}},
        {{-0.5f, 0.5f, 0.5f}, {-1, 1, 1}, {0,1}, {}, {}},
        {{-0.5f,-0.5f,-0.5f}, {-1,-1,-1}, {0,0}, {}, {}},
        {{ 0.5f,-0.5f,-0.5f}, { 1,-1,-1}, {1,0}, {}, {}},
        {{ 0.5f, 0.5f,-0.5f}, { 1, 1,-1}, {1,1}, {}, {}},
        {{-0.5f, 0.5f,-0.5f}, {-1, 1,-1}, {0,1}, {}, {}}
    };

    for (Vertex& vertex : vertices)
        vertex.normal = glm::normalize(vertex.normal);

    const std::vector<unsigned int> indices = {
        0,1,2, 2,3,0,
        5,4,7, 7,6,5,
        4,0,3, 3,7,4,
        1,5,6, 6,2,1,
        3,2,6, 6,7,3,
        4,5,1, 1,0,4
    };

    auto cube = std::make_unique<Mesh>(vertices, indices, std::vector<Texture>{});
    const Mesh* cubePtr = cube.get();
    m_ownedMeshes.push_back(std::move(cube));

    const std::vector<glm::vec3> cubePositions = {
        { 0.0f,  0.0f,  0.0f},
        { 2.0f,  0.0f, -2.0f},
        {-2.0f,  0.0f, -2.0f},
        { 0.0f,  2.0f, -4.0f},
        { 0.0f, -2.0f, -4.0f}
    };

    const std::vector<MaterialParams> cubeMaterials = {
        {{0.85f, 0.25f, 0.2f}, 0.0f, 0.25f, 1.0f, {1.0f, 0.9f, 0.7f}, 0.4f},
        {{0.9f,  0.75f, 0.3f}, 0.9f, 0.2f,  1.0f, {1.0f, 0.95f, 0.8f}, 0.4f},
        {{0.25f, 0.55f, 0.9f}, 0.1f, 0.65f, 1.0f, {0.7f, 0.9f, 1.0f}, 0.4f},
        {{0.8f,  0.8f,  0.85f}, 1.0f, 0.15f, 1.0f, {1.0f, 1.0f, 1.0f}, 0.4f},
        {{0.3f,  0.8f,  0.45f}, 0.0f, 0.85f, 1.0f, {0.8f, 1.0f, 0.85f}, 0.4f}
    };

    for (std::size_t i = 0; i < cubePositions.size(); ++i)
    {
        RenderItem item;
        item.mesh = cubePtr;
        item.material = cubeMaterials[i];
        item.castsShadow = true;
        item.isStatic = false;
        item.basePosition = cubePositions[i];
        item.initialAngleDeg = 20.0f * static_cast<float>(i);
        item.angularSpeedDeg = 30.0f;

        glm::mat4 modelMatrix(1.0f);
        modelMatrix = glm::translate(modelMatrix, item.basePosition);
        modelMatrix = glm::rotate(
            modelMatrix,
            glm::radians(item.initialAngleDeg),
            glm::vec3(0.5f, 1.0f, 0.0f)
        );
        item.transform = modelMatrix;
        item.normalMatrix = glm::mat3(glm::transpose(glm::inverse(modelMatrix)));

        m_items.push_back(item);
    }

    addDefaultPointLights(glm::vec3(0.0f), 1.0f);
    markShadowsDirty();
}

void Scene::loadSurvivalWorld()
{
    clear();

    TerrainConfig terrainCfg;
    terrainCfg.worldSize = 128.0f;
    terrainCfg.resolution = 128;
    terrainCfg.clearingRadius = 14.0f;
    terrainCfg.maxHeight = 14.0f;
    terrainCfg.uvTiling = 1.0f;
    m_terrain = std::make_unique<Terrain>(terrainCfg);
    m_collisionWorld.setTerrain(m_terrain.get(), 3.0f);

    // Build procedural terrain PBR textures (clamped edges so world map doesn't seam)
    auto createTerrainTex = [](int size, const std::vector<unsigned char>& rgb, bool srgb = false) -> ScopedTexture
    {
        ScopedTexture tex = createRGBTexture2D(size, rgb, srgb);
        glBindTexture(GL_TEXTURE_2D, tex.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        return tex;
    };

    ScopedTexture terrainAlbedo = createTerrainTex(512, m_terrain->generateAlbedoTexture(512), true);
    ScopedTexture terrainMR = createTerrainTex(256, m_terrain->generateMetallicRoughnessTexture(256), false);
    ScopedTexture terrainNormal = createTerrainTex(256, m_terrain->generateNormalTexture(256), false);

    const std::vector<Texture> terrainTextures = {
        {terrainAlbedo.get(), "texture_diffuse"},
        {terrainNormal.get(), "texture_normal"},
        {terrainMR.get(), "texture_metallicRoughness"}
    };
    m_ownedTextures.push_back(std::move(terrainAlbedo));
    m_ownedTextures.push_back(std::move(terrainNormal));
    m_ownedTextures.push_back(std::move(terrainMR));

    auto registerMesh = [&](std::unique_ptr<Mesh> m) -> const Mesh*
    {
        const Mesh* ptr = m.get();
        m_ownedMeshes.push_back(std::move(m));
        return ptr;
    };

    auto addStatic = [&](const Mesh* mesh, const glm::vec3& pos, const MaterialParams& mat,
                         float radius, bool castsShadow = true,
                         const glm::vec3& rotAxis = {0.0f, 1.0f, 0.0f}, float rotDeg = 0.0f)
    {
        RenderItem item;
        item.mesh = mesh;
        item.basePosition = pos;
        item.rotationAxis = rotAxis;
        item.initialAngleDeg = rotDeg;
        item.material = mat;
        item.localBounds = BoundingSphere{glm::vec3(0.0f), radius};
        item.castsShadow = castsShadow;
        item.isStatic = true;
        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    };

    auto addStaticScaled = [&](const Mesh* mesh, const glm::vec3& pos, const glm::vec3& scale,
                               const MaterialParams& mat, float localRadius, bool castsShadow = true,
                               float rotYDeg = 0.0f)
    {
        RenderItem item;
        item.mesh = mesh;
        item.material = mat;
        item.castsShadow = castsShadow;
        item.isStatic = true;

        glm::mat4 model(1.0f);
        model = glm::translate(model, pos);
        if (rotYDeg != 0.0f)
            model = glm::rotate(model, glm::radians(rotYDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, scale);
        item.transform = model;
        item.normalMatrix = glm::mat3(glm::transpose(glm::inverse(model)));
        item.localBounds = BoundingSphere{glm::vec3(0.0f), localRadius};
        const float maxScale = std::max({scale.x, scale.y, scale.z});
        item.worldBounds = BoundingSphere{pos, localRadius * maxScale};
        m_items.push_back(item);
    };

    // Terrain mesh
    const Mesh* terrainMesh = registerMesh(m_terrain->buildMesh(terrainTextures));
    MaterialParams terrainMat;
    terrainMat.albedo = glm::vec3(1.0f);
    terrainMat.metallic = 0.0f;
    terrainMat.roughness = 1.0f;
    addStatic(terrainMesh, glm::vec3(0.0f), terrainMat, m_terrain->halfSize() * 1.5f, false);

    // Reusable procedural meshes for trees, rocks, ruins, shelter, crates, campfire
    const Mesh* trunkMesh = registerMesh(Geometry::createCylinder(0.28f, 3.4f, 10));
    const Mesh* canopyLowMesh = registerMesh(Geometry::createCrystal(1.85f, 3.0f, 8));
    const Mesh* canopyMidMesh = registerMesh(Geometry::createCrystal(1.40f, 2.5f, 8));
    const Mesh* canopyTopMesh = registerMesh(Geometry::createCrystal(0.92f, 2.0f, 8));
    const Mesh* rockMesh = registerMesh(Geometry::createSphere(1.0f, 12, 16));
    const Mesh* unitBoxMesh = registerMesh(Geometry::createBox(glm::vec3(0.5f)));
    const Mesh* pillarMesh = registerMesh(Geometry::createCylinder(0.32f, 1.6f, 10));
    const Mesh* monolithMesh = registerMesh(Geometry::createCylinder(0.85f, 5.2f, 8));
    const Mesh* monolithCapMesh = registerMesh(Geometry::createCrystal(0.95f, 2.2f, 8));
    const Mesh* flameMesh = registerMesh(Geometry::createCrystal(0.28f, 0.72f, 6));
    const Mesh* logMesh = registerMesh(Geometry::createCylinder(0.11f, 1.15f, 8));

    // Shared survival materials
    const MaterialParams barkMat{{0.24f, 0.16f, 0.10f}, 0.0f, 0.92f, 1.0f};
    const MaterialParams pineDarkMat{{0.10f, 0.24f, 0.11f}, 0.0f, 0.88f, 1.0f};
    const MaterialParams pineMidMat{{0.14f, 0.30f, 0.13f}, 0.0f, 0.85f, 1.0f};
    const MaterialParams rockMat{{0.36f, 0.35f, 0.33f}, 0.0f, 0.90f, 1.0f};
    const MaterialParams woodMat{{0.42f, 0.27f, 0.15f}, 0.0f, 0.82f, 1.0f};
    const MaterialParams darkWoodMat{{0.26f, 0.17f, 0.10f}, 0.0f, 0.88f, 1.0f};
    const MaterialParams stoneSlabMat{{0.48f, 0.46f, 0.42f}, 0.0f, 0.84f, 1.0f};
    const MaterialParams emberMat{
        {1.0f, 0.55f, 0.15f}, 0.0f, 0.3f, 1.0f, {1.0f, 0.7f, 0.3f}, 0.2f, {4.5f, 1.6f, 0.25f}
    };
    const MaterialParams beaconMat{
        {0.25f, 0.88f, 1.0f}, 0.1f, 0.2f, 1.0f, {0.6f, 0.95f, 1.0f}, 0.6f, {0.4f, 2.2f, 3.6f}
    };

    // 1. Central campfire landmark at (0, h, 0)
    const float campY = m_terrain->heightAt(0.0f, 0.0f);
    for (int i = 0; i < 8; ++i)
    {
        const float angle = glm::radians(static_cast<float>(i) * 45.0f);
        const float rx = std::cos(angle) * 0.95f;
        const float rz = std::sin(angle) * 0.95f;
        const float ry = m_terrain->heightAt(rx, rz);
        addStaticScaled(rockMesh, {rx, ry + 0.08f, rz}, {0.26f, 0.18f, 0.24f}, rockMat, 1.0f, true, angle * 57.3f);
    }
    m_collisionWorld.addCylinder({0.0f, campY - 0.2f, 0.0f}, 0.75f, 0.65f);
    addStatic(logMesh, {0.0f, campY + 0.12f, 0.0f}, darkWoodMat, 0.7f, true, {1.0f, 0.0f, 0.3f}, 82.0f);
    addStatic(logMesh, {0.0f, campY + 0.14f, 0.0f}, darkWoodMat, 0.7f, true, {0.3f, 0.0f, -1.0f}, 82.0f);
    {
        RenderItem flame;
        flame.mesh = flameMesh;
        flame.basePosition = {0.0f, campY + 0.48f, 0.0f};
        flame.rotationAxis = {0.0f, 1.0f, 0.0f};
        flame.angularSpeedDeg = 55.0f;
        flame.bobAmplitude = 0.06f;
        flame.bobFrequency = 6.5f;
        flame.material = emberMat;
        flame.localBounds = BoundingSphere{glm::vec3(0.0f), 0.6f};
        flame.castsShadow = false;
        flame.isStatic = false;
        updateItemTransform(flame, 0.0f);
        m_items.push_back(flame);
    }

    // 2. Wooden survival shelter near (-7.5, -2.5) with solid AABB walls & overhead roof (ceiling collision)
    auto addSolidBox = [&](const glm::vec3& center, const glm::vec3& size, const MaterialParams& mat)
    {
        constexpr float kUnitBoxLocalRadius = 0.8660254f; // length(vec3(0.5))
        addStaticScaled(unitBoxMesh, center, size, mat, kUnitBoxLocalRadius, true);
        m_collisionWorld.addBoxFromCenter(center, size * 0.5f);
    };

    const float shelterX = -7.5f;
    const float shelterZ = -2.5f;
    const float shelterBaseY = m_terrain->heightAt(shelterX, shelterZ);
    // Floor deck slightly elevated above terrain
    addSolidBox({shelterX, shelterBaseY + 0.08f, shelterZ}, {4.8f, 0.24f, 4.4f}, woodMat);
    // Back wall (-Z)
    addSolidBox({shelterX, shelterBaseY + 1.45f, shelterZ - 2.05f}, {4.8f, 2.5f, 0.30f}, darkWoodMat);
    // West side wall (-X)
    addSolidBox({shelterX - 2.25f, shelterBaseY + 1.45f, shelterZ}, {0.30f, 2.5f, 4.1f}, darkWoodMat);
    // East front corner posts leaving wide doorway toward campfire
    addSolidBox({shelterX + 2.25f, shelterBaseY + 1.45f, shelterZ - 1.95f}, {0.32f, 2.5f, 0.32f}, darkWoodMat);
    addSolidBox({shelterX + 2.25f, shelterBaseY + 1.45f, shelterZ + 1.95f}, {0.32f, 2.5f, 0.32f}, darkWoodMat);
    // Overhead roof slab (bottom at ~2.70m above floor -> safe standing height, blocks jump)
    addSolidBox({shelterX, shelterBaseY + 2.82f, shelterZ}, {5.2f, 0.26f, 4.8f}, woodMat);
    // Supply crates outside shelter (step-up & jumpable)
    addSolidBox({shelterX + 3.4f, m_terrain->heightAt(shelterX + 3.4f, shelterZ + 1.2f) + 0.35f, shelterZ + 1.2f},
                {0.9f, 0.7f, 0.9f}, woodMat);
    addSolidBox({shelterX + 3.5f, m_terrain->heightAt(shelterX + 3.5f, shelterZ + 0.1f) + 0.52f, shelterZ + 0.1f},
                {0.85f, 1.05f, 0.85f}, darkWoodMat);

    // 3. Stone jump/step platform course east of the clearing for testing jumping & landing
    for (int i = 0; i < 3; ++i)
    {
        const float px = 6.2f + static_cast<float>(i) * 2.15f;
        const float pz = 1.5f - static_cast<float>(i) * 0.6f;
        const float baseY = m_terrain->heightAt(px, pz);
        const float slabH = 0.50f + static_cast<float>(i) * 0.45f;
        addSolidBox({px, baseY + slabH * 0.5f, pz}, {1.6f, slabH, 1.6f}, stoneSlabMat);
    }

    // 4. Stone trail markers leading north up the hillside to the hilltop monolith landmark
    for (int i = 0; i < 5; ++i)
    {
        const float tz = -7.0f - static_cast<float>(i) * 5.2f;
        const float side = (i % 2 == 0) ? -2.2f : 2.2f;
        const float tx = side + std::sin(tz * 0.12f) * 0.8f;
        const float ty = m_terrain->heightAt(tx, tz);
        addStatic(pillarMesh, {tx, ty + 0.7f, tz}, stoneSlabMat, 1.0f, true);
        m_collisionWorld.addCylinder({tx, ty - 0.3f, tz}, 0.32f, 1.85f);
    }

    // 5. Hilltop monolith landmark at (0, h, -34)
    const float monoY = m_terrain->heightAt(0.0f, -34.0f);
    addStatic(monolithMesh, {0.0f, monoY + 2.4f, -34.0f}, stoneSlabMat, 3.0f, true);
    m_collisionWorld.addCylinder({0.0f, monoY - 0.5f, -34.0f}, 0.88f, 5.6f);
    {
        RenderItem cap;
        cap.mesh = monolithCapMesh;
        cap.basePosition = {0.0f, monoY + 6.3f, -34.0f};
        cap.rotationAxis = {0.0f, 1.0f, 0.0f};
        cap.angularSpeedDeg = 20.0f;
        cap.bobAmplitude = 0.22f;
        cap.bobFrequency = 1.6f;
        cap.material = beaconMat;
        cap.localBounds = BoundingSphere{glm::vec3(0.0f), 1.6f};
        cap.castsShadow = false;
        cap.isStatic = false;
        updateItemTransform(cap, 0.0f);
        m_items.push_back(cap);
    }

    // 6. Deterministic forest of pine trees with trunk colliders
    auto pseudoRand = [](unsigned int seed) -> float
    {
        seed = (seed ^ 61u) ^ (seed >> 16u);
        seed *= 9u;
        seed = seed ^ (seed >> 4u);
        seed *= 0x27d4eb2du;
        seed = seed ^ (seed >> 15u);
        return static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    };

    for (unsigned int i = 0; i < 64; ++i)
    {
        const float a = pseudoRand(i * 17u + 3u) * glm::two_pi<float>();
        const float r = 13.0f + pseudoRand(i * 31u + 7u) * 44.0f;
        const float tx = std::cos(a) * r;
        const float tz = std::sin(a) * r;

        // Keep central clearing, north trail, shelter, jump course, and monolith open
        if (std::hypot(tx, tz) < 12.5f) continue;
        if (tz < -3.0f && tz > -38.0f && std::abs(tx) < 4.5f) continue;
        if (std::hypot(tx - shelterX, tz - shelterZ) < 6.5f) continue;
        if (std::hypot(tx - 8.5f, tz - 1.0f) < 5.5f) continue;
        if (std::hypot(tx, tz + 34.0f) < 5.0f) continue;

        const float scale = 0.85f + pseudoRand(i * 47u + 11u) * 0.55f;
        const float ty = m_terrain->heightAt(tx, tz);
        const float trunkH = 3.4f * scale;
        const float trunkR = 0.28f * scale;

        addStaticScaled(trunkMesh, {tx, ty + trunkH * 0.48f, tz}, {scale, scale, scale}, barkMat, 2.0f, true);
        addStaticScaled(canopyLowMesh, {tx, ty + 2.85f * scale, tz}, {scale, scale, scale}, pineDarkMat, 2.5f, true, static_cast<float>(i * 37u));
        addStaticScaled(canopyMidMesh, {tx, ty + 4.35f * scale, tz}, {scale, scale, scale}, pineMidMat, 2.0f, true, static_cast<float>(i * 53u));
        addStaticScaled(canopyTopMesh, {tx, ty + 5.65f * scale, tz}, {scale, scale, scale}, pineDarkMat, 1.5f, true, static_cast<float>(i * 19u));

        m_collisionWorld.addCylinder({tx, ty - 0.5f, tz}, trunkR + 0.05f, trunkH + 0.5f);
    }

    // 7. Scattered boulders with cylinder collision
    for (unsigned int i = 0; i < 22; ++i)
    {
        const float a = pseudoRand(i * 59u + 19u) * glm::two_pi<float>();
        const float r = 10.5f + pseudoRand(i * 71u + 23u) * 42.0f;
        const float bx = std::cos(a) * r;
        const float bz = std::sin(a) * r;

        if (std::hypot(bx, bz) < 9.5f) continue;
        if (bz < -3.0f && bz > -37.0f && std::abs(bx) < 3.8f) continue;
        if (std::hypot(bx - shelterX, bz - shelterZ) < 5.8f) continue;
        if (std::hypot(bx, bz + 34.0f) < 4.5f) continue;

        const float rx = 0.65f + pseudoRand(i * 83u + 5u) * 0.95f;
        const float ry = 0.48f + pseudoRand(i * 97u + 13u) * 0.72f;
        const float rz = 0.65f + pseudoRand(i * 101u + 29u) * 0.95f;
        const float by = m_terrain->heightAt(bx, bz);

        addStaticScaled(rockMesh, {bx, by + ry * 0.35f, bz}, {rx, ry, rz}, rockMat, 1.0f, true, static_cast<float>(i * 41u));
        m_collisionWorld.addCylinder({bx, by - 0.4f, bz}, std::max(rx, rz) * 0.85f, ry * 1.35f);
    }

    // Lighting: warm late-afternoon sunlight + campfire & hilltop beacon point lights
    m_directionalLight.direction = glm::normalize(glm::vec3(-0.52f, -0.72f, -0.45f));
    m_directionalLight.color = glm::vec3(1.0f, 0.93f, 0.82f);
    m_directionalLight.intensity = 2.6f;
    m_directionalLight.shadowCenter = glm::vec3(0.0f, 1.0f, -6.0f);
    m_directionalLight.shadowOrthoHalfExtent = 32.0f;
    m_directionalLight.shadowDistance = 42.0f;
    m_directionalLight.shadowNearPlane = 2.0f;
    m_directionalLight.shadowFarPlane = 95.0f;
    m_directionalLight.cascadeMaxDistance = 72.0f;

    m_pointLights = {
        {{0.0f, campY + 1.05f, 0.0f},   {1.0f, 0.56f, 0.20f}, 14.0f, true},
        {{0.0f, monoY + 6.5f, -34.0f},  {0.25f, 0.78f, 1.0f}, 18.0f, false}
    };

    // Valid starting position on the clearing south of the campfire, facing north toward the monolith
    const float spawnX = 0.0f;
    const float spawnZ = 9.5f;
    const float spawnY = m_terrain->heightAt(spawnX, spawnZ);
    m_spawnPosition = glm::vec3(spawnX, spawnY, spawnZ);
    m_suggestedCameraPos = m_spawnPosition + glm::vec3(0.0f, 1.62f, 0.0f);
    m_suggestedCameraTarget = glm::vec3(0.0f, campY + 1.3f, 0.0f);
    m_suggestedNearPlane = 0.1f;
    m_suggestedFarPlane = 240.0f;

    markShadowsDirty();
}

void Scene::loadShowcaseRealistic()
{
    clear();

    // Procedural tiled slate floor textures (albedo, beveled normal map, metallic-roughness)
    constexpr int texSize = 256;
    std::vector<unsigned char> albedoData(texSize * texSize * 3);
    std::vector<unsigned char> normalData(texSize * texSize * 3);
    std::vector<unsigned char> mrData(texSize * texSize * 3);

    auto tileHeight = [&](int x, int y) -> float
    {
        const int tx = x % 128;
        const int ty = y % 128;
        const int edgeDist = std::min({tx, 127 - tx, ty, 127 - ty});
        return std::clamp(static_cast<float>(edgeDist) / 6.0f, 0.0f, 1.0f);
    };

    for (int y = 0; y < texSize; ++y)
    {
        for (int x = 0; x < texSize; ++x)
        {
            const int idx = (y * texSize + x) * 3;
            const int tx = x % 128;
            const int ty = y % 128;
            const bool isGrout = (tx < 3 || tx > 124 || ty < 3 || ty > 124);
            const bool altTile = ((x / 128) + (y / 128)) % 2 == 0;

            const float baseShade = isGrout ? 0.12f : (altTile ? 0.34f : 0.25f);
            albedoData[idx + 0] = static_cast<unsigned char>(std::clamp(baseShade * 0.95f, 0.0f, 1.0f) * 255.0f);
            albedoData[idx + 1] = static_cast<unsigned char>(std::clamp(baseShade * 1.00f, 0.0f, 1.0f) * 255.0f);
            albedoData[idx + 2] = static_cast<unsigned char>(std::clamp(baseShade * 1.08f, 0.0f, 1.0f) * 255.0f);

            const float hL = tileHeight((x - 1 + texSize) % texSize, y);
            const float hR = tileHeight((x + 1) % texSize, y);
            const float hD = tileHeight(x, (y - 1 + texSize) % texSize);
            const float hU = tileHeight(x, (y + 1) % texSize);
            const glm::vec3 n = glm::normalize(glm::vec3((hL - hR) * 1.5f, (hD - hU) * 1.5f, 1.0f));
            normalData[idx + 0] = static_cast<unsigned char>(std::clamp(n.x * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
            normalData[idx + 1] = static_cast<unsigned char>(std::clamp(n.y * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
            normalData[idx + 2] = static_cast<unsigned char>(std::clamp(n.z * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);

            const float rough = isGrout ? 0.90f : (altTile ? 0.24f : 0.36f);
            mrData[idx + 0] = 255;
            mrData[idx + 1] = static_cast<unsigned char>(rough * 255.0f);
            mrData[idx + 2] = 0; // dielectric stone floor
        }
    }

    ScopedTexture floorAlbedo = createRGBTexture2D(texSize, albedoData, true);
    ScopedTexture floorNormal = createRGBTexture2D(texSize, normalData, false);
    ScopedTexture floorMR = createRGBTexture2D(texSize, mrData, false);

    const std::vector<Texture> floorTextures = {
        {floorAlbedo.get(), "texture_diffuse"},
        {floorNormal.get(), "texture_normal"},
        {floorMR.get(), "texture_metallicRoughness"}
    };
    m_ownedTextures.push_back(std::move(floorAlbedo));
    m_ownedTextures.push_back(std::move(floorNormal));
    m_ownedTextures.push_back(std::move(floorMR));

    auto registerMesh = [&](std::unique_ptr<Mesh> m) -> const Mesh*
    {
        const Mesh* ptr = m.get();
        m_ownedMeshes.push_back(std::move(m));
        return ptr;
    };

    auto addStatic = [&](const Mesh* mesh, const glm::vec3& pos, const MaterialParams& mat,
                         float radius, bool castsShadow = true, const glm::vec3& rotAxis = {0.0f, 1.0f, 0.0f}, float rotDeg = 0.0f)
    {
        RenderItem item;
        item.mesh = mesh;
        item.basePosition = pos;
        item.rotationAxis = rotAxis;
        item.initialAngleDeg = rotDeg;
        item.material = mat;
        item.localBounds = BoundingSphere{glm::vec3(0.0f), radius};
        item.castsShadow = castsShadow;
        item.isStatic = true;
        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    };

    const Mesh* floorMesh = registerMesh(Geometry::createPlane(28.0f, 28.0f, 7.0f, floorTextures));
    const Mesh* plinthLowerMesh = registerMesh(Geometry::createCylinder(2.15f, 0.28f, 48));
    const Mesh* plinthUpperMesh = registerMesh(Geometry::createCylinder(1.45f, 0.24f, 48));
    const Mesh* heroSphereMesh = registerMesh(Geometry::createSphere(0.88f, 36, 72));
    const Mesh* heroTorusMesh = registerMesh(Geometry::createTorus(1.42f, 0.11f, 64, 28));
    const Mesh* orbMesh = registerMesh(Geometry::createSphere(0.18f, 20, 40));
    const Mesh* sampleSphereMesh = registerMesh(Geometry::createSphere(0.46f, 28, 56));
    const Mesh* samplePedestalMesh = registerMesh(Geometry::createCylinder(0.36f, 0.55f, 32));
    const Mesh* columnMesh = registerMesh(Geometry::createCylinder(0.32f, 3.8f, 32));
    const Mesh* columnCapMesh = registerMesh(Geometry::createCylinder(0.44f, 0.22f, 32));

    // Floor & central plinth
    MaterialParams floorMat;
    floorMat.albedo = glm::vec3(1.0f);
    floorMat.metallic = 0.0f;
    floorMat.roughness = 1.0f;
    addStatic(floorMesh, {0.0f, -1.2f, 0.0f}, floorMat, 20.0f, false);

    MaterialParams darkStone{{0.20f, 0.22f, 0.26f}, 0.15f, 0.52f, 1.0f};
    addStatic(plinthLowerMesh, {0.0f, -1.06f, 0.0f}, darkStone, 2.2f);
    addStatic(plinthUpperMesh, {0.0f, -0.80f, 0.0f}, darkStone, 1.5f);

    // Hero brushed-gold sphere + orbiting chrome torus + translucent glass shell + emissive beacons
    MaterialParams brushedGold{{0.96f, 0.78f, 0.38f}, 0.96f, 0.15f, 1.0f};
    addStatic(heroSphereMesh, {0.0f, 0.58f, 0.0f}, brushedGold, 0.92f);

    const Mesh* glassShellMesh = registerMesh(Geometry::createSphere(1.16f, 32, 64));
    MaterialParams glassShell{{0.78f, 0.92f, 1.0f}, 0.08f, 0.08f, 1.0f, {0.7f, 0.95f, 1.0f}, 0.5f, {0.0f, 0.0f, 0.0f}, 0.28f, true};
    addStatic(glassShellMesh, {0.0f, 0.58f, 0.0f}, glassShell, 1.2f, false);

    {
        RenderItem ring;
        ring.mesh = heroTorusMesh;
        ring.basePosition = {0.0f, 0.58f, 0.0f};
        ring.rotationAxis = glm::normalize(glm::vec3(0.35f, 0.85f, 0.25f));
        ring.initialAngleDeg = 28.0f;
        ring.angularSpeedDeg = 22.0f;
        ring.material = MaterialParams{{0.92f, 0.94f, 0.98f}, 1.0f, 0.09f, 1.0f};
        ring.localBounds = BoundingSphere{glm::vec3(0.0f), 1.6f};
        ring.castsShadow = true;
        ring.isStatic = false;
        updateItemTransform(ring, 0.0f);
        m_items.push_back(ring);
    }

    // Emissive HDR orbs orbiting the central sphere
    const std::array<glm::vec3, 2> orbColors = {{
        {3.8f, 1.6f, 0.45f},
        {0.5f, 2.1f, 3.8f}
    }};
    for (int i = 0; i < 2; ++i)
    {
        const float angle = static_cast<float>(i) * glm::pi<float>();
        RenderItem orb;
        orb.mesh = orbMesh;
        orb.basePosition = {std::cos(angle) * 1.95f, 0.65f, std::sin(angle) * 1.95f};
        orb.bobAmplitude = 0.22f;
        orb.bobFrequency = 2.0f;
        orb.bobPhase = angle;
        orb.material.albedo = glm::vec3(1.0f);
        orb.material.emissive = orbColors[i];
        orb.localBounds = BoundingSphere{glm::vec3(0.0f), 0.22f};
        orb.castsShadow = false;
        orb.isStatic = false;
        updateItemTransform(orb, 0.0f);
        m_items.push_back(orb);
    }

    // Front PBR material progression arc (5 spheres on pedestals)
    const std::array<MaterialParams, 5> progressionMats = {{
        {{0.92f, 0.94f, 0.96f}, 1.00f, 0.08f, 1.0f}, // Mirror chrome
        {{0.92f, 0.56f, 0.36f}, 0.92f, 0.24f, 1.0f}, // Brushed copper
        {{0.24f, 0.48f, 0.88f}, 0.55f, 0.42f, 1.0f}, // Satin cobalt
        {{0.26f, 0.72f, 0.54f}, 0.10f, 0.62f, 1.0f}, // Ceramic jade
        {{0.78f, 0.32f, 0.24f}, 0.00f, 0.86f, 1.0f}  // Matte terracotta
    }};
    for (int i = 0; i < 5; ++i)
    {
        const float t = static_cast<float>(i - 2) * 0.42f;
        const float arcR = 3.55f;
        const glm::vec3 basePos(std::sin(t) * arcR, -0.92f, std::cos(t) * arcR);
        addStatic(samplePedestalMesh, basePos, darkStone, 0.6f);
        addStatic(sampleSphereMesh, {basePos.x, -0.18f, basePos.z}, progressionMats[i], 0.5f);
    }

    // Back semicircular colonnade casting crisp shadows across the floor
    MaterialParams marbleStone{{0.78f, 0.76f, 0.72f}, 0.0f, 0.58f, 1.0f};
    for (int i = 0; i < 6; ++i)
    {
        const float angle = glm::radians(-75.0f + 30.0f * static_cast<float>(i));
        const float colR = 5.6f;
        const glm::vec3 colPos(std::sin(angle) * colR, 0.7f, -std::cos(angle) * colR);
        addStatic(columnMesh, colPos, marbleStone, 2.0f);
        addStatic(columnCapMesh, {colPos.x, 2.65f, colPos.z}, darkStone, 0.55f);
        addStatic(columnCapMesh, {colPos.x, -1.09f, colPos.z}, darkStone, 0.55f);
    }

    m_directionalLight.direction = glm::normalize(glm::vec3(-0.48f, -0.82f, -0.32f));
    m_directionalLight.color = glm::vec3(1.0f, 0.95f, 0.88f);
    m_directionalLight.intensity = 2.6f;
    m_directionalLight.shadowCenter = glm::vec3(0.0f, 0.2f, -0.5f);
    m_directionalLight.shadowOrthoHalfExtent = 9.0f;
    m_directionalLight.shadowDistance = 14.0f;
    m_directionalLight.shadowNearPlane = 2.0f;
    m_directionalLight.shadowFarPlane = 26.0f;
    m_directionalLight.cascadeMaxDistance = 42.0f;

    m_pointLights = {
        {{ 2.3f, 1.5f,  2.2f}, {1.0f, 0.65f, 0.35f}, 6.5f, true},
        {{-2.4f, 1.4f,  2.0f}, {0.35f, 0.72f, 1.0f}, 6.5f, true},
        {{ 0.0f, 3.0f, -3.5f}, {0.95f, 0.88f, 0.78f}, 5.0f, false},
        {{ 0.0f, 0.8f,  4.2f}, {0.55f, 0.80f, 1.0f}, 4.0f, false}
    };

    m_suggestedCameraTarget = glm::vec3(0.0f, 0.45f, -0.3f);
    m_suggestedCameraPos = glm::vec3(0.0f, 2.55f, 8.2f);
    m_suggestedFarPlane = 200.0f;
    markShadowsDirty();
}

void Scene::loadShowcaseStylized()
{
    clear();

    auto registerMesh = [&](std::unique_ptr<Mesh> m) -> const Mesh*
    {
        const Mesh* ptr = m.get();
        m_ownedMeshes.push_back(std::move(m));
        return ptr;
    };

    auto addStatic = [&](const Mesh* mesh, const glm::vec3& pos, const MaterialParams& mat,
                         float radius, bool castsShadow = true, const glm::vec3& rotAxis = {0.0f, 1.0f, 0.0f}, float rotDeg = 0.0f)
    {
        RenderItem item;
        item.mesh = mesh;
        item.basePosition = pos;
        item.rotationAxis = rotAxis;
        item.initialAngleDeg = rotDeg;
        item.material = mat;
        item.localBounds = BoundingSphere{glm::vec3(0.0f), radius};
        item.castsShadow = castsShadow;
        item.isStatic = true;
        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    };

    const Mesh* islandBaseMesh = registerMesh(Geometry::createCylinder(5.4f, 0.45f, 16));
    const Mesh* islandDeckMesh = registerMesh(Geometry::createCylinder(4.1f, 0.32f, 16));
    const Mesh* shrineStepMesh = registerMesh(Geometry::createCylinder(1.65f, 0.28f, 12));
    const Mesh* heroCrystalMesh = registerMesh(Geometry::createCrystal(0.72f, 2.1f, 6));
    const Mesh* smallCrystalMesh = registerMesh(Geometry::createCrystal(0.28f, 0.85f, 6));
    const Mesh* ringOuterMesh = registerMesh(Geometry::createTorus(1.85f, 0.09f, 48, 20));
    const Mesh* ringInnerMesh = registerMesh(Geometry::createTorus(1.25f, 0.07f, 48, 20));
    const Mesh* monolithMesh = registerMesh(Geometry::createCylinder(0.34f, 2.5f, 8));
    const Mesh* monolithCapMesh = registerMesh(Geometry::createCrystal(0.40f, 0.72f, 8));
    const Mesh* orbMesh = registerMesh(Geometry::createSphere(0.24f, 20, 32));

    MaterialParams indigoRock{{0.22f, 0.24f, 0.38f}, 0.05f, 0.75f, 1.0f, {0.55f, 0.75f, 1.0f}, 0.55f};
    MaterialParams tealSlate{{0.24f, 0.42f, 0.48f}, 0.05f, 0.65f, 1.0f, {0.60f, 0.95f, 1.0f}, 0.60f};
    MaterialParams warmStone{{0.78f, 0.74f, 0.66f}, 0.05f, 0.60f, 1.0f, {1.0f, 0.92f, 0.72f}, 0.50f};
    MaterialParams goldTrim{{0.96f, 0.76f, 0.28f}, 0.35f, 0.25f, 1.0f, {1.0f, 0.95f, 0.70f}, 0.75f};

    addStatic(islandBaseMesh, {0.0f, -1.25f, 0.0f}, indigoRock, 5.5f, false);
    addStatic(islandDeckMesh, {0.0f, -0.88f, 0.0f}, tealSlate, 4.2f, true);
    addStatic(shrineStepMesh, {0.0f, -0.58f, 0.0f}, warmStone, 1.7f, true);

    // Floating hero crystal
    {
        RenderItem crystal;
        crystal.mesh = heroCrystalMesh;
        crystal.basePosition = {0.0f, 1.05f, 0.0f};
        crystal.rotationAxis = {0.0f, 1.0f, 0.0f};
        crystal.angularSpeedDeg = 28.0f;
        crystal.bobAmplitude = 0.16f;
        crystal.bobFrequency = 1.8f;
        crystal.material = MaterialParams{
            {0.25f, 0.88f, 0.98f}, 0.15f, 0.18f, 1.0f,
            {0.75f, 1.0f, 1.0f}, 0.85f, {0.10f, 0.42f, 0.55f}
        };
        crystal.localBounds = BoundingSphere{glm::vec3(0.0f), 1.2f};
        crystal.castsShadow = true;
        crystal.isStatic = false;
        updateItemTransform(crystal, 0.0f);
        m_items.push_back(crystal);
    }

    // Two tilted stylized orbital rings
    {
        RenderItem outerRing;
        outerRing.mesh = ringOuterMesh;
        outerRing.basePosition = {0.0f, 1.05f, 0.0f};
        outerRing.rotationAxis = glm::normalize(glm::vec3(0.55f, 0.80f, 0.20f));
        outerRing.initialAngleDeg = 35.0f;
        outerRing.angularSpeedDeg = 18.0f;
        outerRing.material = goldTrim;
        outerRing.localBounds = BoundingSphere{glm::vec3(0.0f), 2.0f};
        outerRing.castsShadow = true;
        outerRing.isStatic = false;
        updateItemTransform(outerRing, 0.0f);
        m_items.push_back(outerRing);

        RenderItem innerRing;
        innerRing.mesh = ringInnerMesh;
        innerRing.basePosition = {0.0f, 1.05f, 0.0f};
        innerRing.rotationAxis = glm::normalize(glm::vec3(-0.45f, 0.75f, 0.45f));
        innerRing.initialAngleDeg = 115.0f;
        innerRing.angularSpeedDeg = -26.0f;
        innerRing.material = MaterialParams{{0.96f, 0.48f, 0.58f}, 0.20f, 0.30f, 1.0f, {1.0f, 0.82f, 0.88f}, 0.75f};
        innerRing.localBounds = BoundingSphere{glm::vec3(0.0f), 1.4f};
        innerRing.castsShadow = true;
        innerRing.isStatic = false;
        updateItemTransform(innerRing, 0.0f);
        m_items.push_back(innerRing);
    }

    // 4 floating peripheral crystals
    const std::array<glm::vec3, 4> shardColors = {{
        {1.0f, 0.58f, 0.22f},
        {0.35f, 0.92f, 0.62f},
        {0.96f, 0.40f, 0.68f},
        {0.40f, 0.76f, 1.0f}
    }};
    for (int i = 0; i < 4; ++i)
    {
        const float angle = glm::radians(45.0f + 90.0f * static_cast<float>(i));
        RenderItem shard;
        shard.mesh = smallCrystalMesh;
        shard.basePosition = {std::cos(angle) * 2.55f, 0.65f, std::sin(angle) * 2.55f};
        shard.rotationAxis = {0.1f, 1.0f, 0.1f};
        shard.initialAngleDeg = 20.0f * static_cast<float>(i);
        shard.angularSpeedDeg = 42.0f;
        shard.bobAmplitude = 0.20f;
        shard.bobFrequency = 2.2f;
        shard.bobPhase = angle;
        shard.material = MaterialParams{shardColors[i], 0.1f, 0.25f, 1.0f, {1.0f, 1.0f, 1.0f}, 0.75f};
        shard.localBounds = BoundingSphere{glm::vec3(0.0f), 0.55f};
        shard.castsShadow = true;
        shard.isStatic = false;
        updateItemTransform(shard, 0.0f);
        m_items.push_back(shard);
    }

    // 6 perimeter sanctuary monoliths arranged in a back semicircle so the hero crystal stays unobstructed
    for (int i = 0; i < 6; ++i)
    {
        const float angle = glm::radians(-105.0f + 42.0f * static_cast<float>(i));
        const float r = 3.65f;
        const glm::vec3 p(std::sin(angle) * r, 0.50f, -std::cos(angle) * r);
        addStatic(monolithMesh, p, warmStone, 1.4f);
        addStatic(monolithCapMesh, {p.x, 1.95f, p.z}, goldTrim, 0.55f);
        if (i == 0 || i == 2 || i == 3 || i == 5)
        {
            MaterialParams glowOrb{{0.3f, 0.88f, 1.0f}, 0.0f, 0.2f, 1.0f, {0.8f, 1.0f, 1.0f}, 0.8f, {0.2f, 0.7f, 0.9f}};
            addStatic(orbMesh, {p.x, 2.55f, p.z}, glowOrb, 0.3f, false);
        }
    }

    // Translucent cyan energy halo around the hero crystal
    const Mesh* haloMesh = registerMesh(Geometry::createTorus(1.55f, 0.06f, 48, 20));
    {
        RenderItem halo;
        halo.mesh = haloMesh;
        halo.basePosition = {0.0f, 1.05f, 0.0f};
        halo.rotationAxis = glm::normalize(glm::vec3(0.0f, 1.0f, 0.25f));
        halo.initialAngleDeg = 12.0f;
        halo.angularSpeedDeg = 15.0f;
        halo.material = MaterialParams{
            {0.45f, 0.95f, 1.0f}, 0.05f, 0.12f, 1.0f,
            {0.8f, 1.0f, 1.0f}, 0.8f, {0.12f, 0.55f, 0.75f}, 0.48f, true
        };
        halo.localBounds = BoundingSphere{glm::vec3(0.0f), 1.65f};
        halo.castsShadow = false;
        halo.isStatic = false;
        updateItemTransform(halo, 0.0f);
        m_items.push_back(halo);
    }

    m_directionalLight.direction = glm::normalize(glm::vec3(-0.55f, -0.78f, -0.30f));
    m_directionalLight.color = glm::vec3(1.0f, 0.95f, 0.86f);
    m_directionalLight.intensity = 1.85f;
    m_directionalLight.shadowCenter = glm::vec3(0.0f, 0.5f, 0.0f);
    m_directionalLight.shadowOrthoHalfExtent = 7.5f;
    m_directionalLight.shadowDistance = 12.0f;
    m_directionalLight.shadowNearPlane = 2.0f;
    m_directionalLight.shadowFarPlane = 24.0f;
    m_directionalLight.cascadeMaxDistance = 36.0f;

    m_pointLights = {
        {{ 2.4f, 1.8f,  2.2f}, {1.0f, 0.55f, 0.28f}, 2.8f, true},
        {{-2.4f, 1.8f,  2.0f}, {0.32f, 0.82f, 1.0f}, 2.8f, true},
        {{ 0.0f, 2.5f, -2.5f}, {0.95f, 0.45f, 0.85f}, 2.2f, false},
        {{ 0.0f, 0.9f,  3.2f}, {0.45f, 1.0f, 0.72f}, 2.0f, false}
    };

    m_suggestedCameraTarget = glm::vec3(0.0f, 0.75f, 0.0f);
    m_suggestedCameraPos = glm::vec3(0.0f, 2.95f, 8.6f);
    m_suggestedFarPlane = 200.0f;
    markShadowsDirty();
}

// Two static showcase scenes, sharing procedural meshes and existing PBR materials.
void Scene::loadGallery(bool neon)
{
    clear();
    auto own = [&](std::unique_ptr<Mesh> mesh) {
        const Mesh* ptr = mesh.get();
        m_ownedMeshes.push_back(std::move(mesh));
        return ptr;
    };
    auto add = [&](const Mesh* mesh, glm::vec3 pos, const MaterialParams& mat,
                   float radius, bool shadow = true, float angle = 0.0f,
                   glm::vec3 axis = glm::vec3(0, 1, 0)) {
        RenderItem item;
        item.mesh = mesh;
        item.basePosition = pos;
        item.material = mat;
        item.localBounds = {glm::vec3(0), radius};
        item.castsShadow = shadow;
        item.initialAngleDeg = angle;
        item.rotationAxis = axis;
        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    };
    auto glow = [](glm::vec3 color, float energy) {
        MaterialParams m;
        m.albedo = color;
        m.metallic = 0.0f;
        m.roughness = 0.35f;
        m.emissive = color * energy;
        return m;
    };
    const MaterialParams stone{{0.045f, 0.055f, 0.075f}, 0.15f, 0.36f, 1.0f};
    const MaterialParams gold{{0.94f, 0.64f, 0.24f}, 0.95f, 0.22f, 1.0f};
    const MaterialParams chrome{{0.86f, 0.91f, 0.98f}, 1.0f, 0.12f, 1.0f};
    const auto* floor = own(Geometry::createPlane(22, 32));
    add(floor, {0, 0, -4}, stone, 20, false);
    m_directionalLight.direction = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.5f));
    m_directionalLight.intensity = neon ? 0.15f : 0.65f;
    m_directionalLight.cascadeMaxDistance = 45.0f;
    if (neon)
    {
        const auto* column = own(Geometry::createSmoothBox({0.30f, 2.5f, 0.36f}));
        const auto* beam = own(Geometry::createSmoothBox({3.1f, 0.23f, 0.36f}));
        const auto* strip = own(Geometry::createSmoothBox({0.055f, 2.15f, 0.06f}));
        const auto* rail = own(Geometry::createSmoothBox({0.035f, 0.025f, 1.65f}));
        const auto* ring = own(Geometry::createTorus(1.25f, 0.075f, 64, 16));
        const auto* core = own(Geometry::createSphere(0.65f, 32, 48));
        const auto* stand = own(Geometry::createCylinder(1.2f, 0.35f, 48));
        const auto cyan = glow({0.03f, 0.65f, 1.0f}, 5.0f);
        const auto pink = glow({1.0f, 0.035f, 0.32f}, 5.0f);
        for (int i = 0; i < 5; ++i)
        {
            float z = 2.0f - 3.4f * i;
            add(beam, {0, 4.8f, z}, stone, 3.3f);
            for (float side : {-1.0f, 1.0f})
            {
                add(column, {side * 3, 2.5f, z}, stone, 2.6f);
                add(strip, {side * 2.68f, 2.5f, z}, side < 0 ? cyan : pink, 2.2f, false);
                add(rail, {side * 2.1f, 0.03f, z}, side < 0 ? cyan : pink, 1.7f, false);
            }
        }
        add(stand, {0, 0.175f, -5}, chrome, 1.3f);
        add(core, {0, 1.8f, -5}, chrome, 0.65f);
        add(ring, {0, 1.8f, -5}, cyan, 1.33f, false, 90, {1,0,0});
        add(ring, {0, 1.8f, -5}, pink, 1.33f, false, 55, {0,0,1});
        m_pointLights = {{{-2,2,0}, {0.05f,0.65f,1}, 12, false},
                         {{2,2,-3}, {1,0.04f,0.3f}, 12, false},
                         {{-2,2,-8}, {0.05f,0.65f,1}, 14, false},
                         {{2,2,-10}, {1,0.04f,0.3f}, 14, false}};
        m_suggestedCameraPos = {0, 2.1f, 7.5f};
        m_suggestedCameraTarget = {0, 1.9f, -5};
    }
    else
    {
        const auto* pedestal = own(Geometry::createCylinder(0.7f, 0.75f, 48));
        const auto* sphere = own(Geometry::createSphere(0.55f, 36, 64));
        const auto* trim = own(Geometry::createTorus(0.63f, 0.035f, 48, 12));
        const auto* wall = own(Geometry::createSmoothBox({6, 3, 0.2f}));
        const auto* panel = own(Geometry::createSmoothBox({0.06f, 2.5f, 0.08f}));
        add(wall, {0,3,-4.8f}, stone, 7);
        for (int i = 0; i < 9; ++i)
            add(panel, {-5.0f+1.25f*i, 3, -4.5f}, gold, 2.6f, false);
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 5; ++col)
            {
                float x = (col - 2) * 1.9f;
                float z = 1.0f - row * 2.8f;
                float y = row * 0.65f;
                add(pedestal, {x,0.375f+y,z}, stone, 0.85f);
                if (row) add(pedestal, {x,0.375f,z}, stone, 0.85f);
                add(trim, {x,0.73f+y,z}, gold, 0.67f, false);
                MaterialParams sample = row ? gold : chrome;
                sample.roughness = 0.06f + col * 0.20f;
                add(sphere, {x,1.30f+y,z}, sample, 0.55f);
            }
        m_pointLights = {{{-4,4,4}, {1,0.75f,0.48f}, 32, false},
                         {{4,4,2}, {0.48f,0.72f,1}, 28, false},
                         {{0,5,-2}, {1,0.88f,0.7f}, 24, false}};
        m_suggestedCameraPos = {0,4.0f,11.0f};
        m_suggestedCameraTarget = {0,1.5f,-1};
    }
    m_suggestedFarPlane = 100.0f;
    markShadowsDirty();
}

void Scene::loadReflectionLab()
{
    clear();
    auto own = [&](std::unique_ptr<Mesh> mesh) {
        const Mesh* ptr = mesh.get(); m_ownedMeshes.push_back(std::move(mesh)); return ptr;
    };
    auto add = [&](const Mesh* mesh, glm::vec3 pos, const MaterialParams& mat, float radius, bool shadow = true) {
        RenderItem item; item.mesh = mesh; item.basePosition = pos; item.material = mat;
        item.localBounds = {glm::vec3(0), radius}; item.castsShadow = shadow;
        updateItemTransform(item, 0.0f); m_items.push_back(item);
    };
    MaterialParams floor; floor.albedo = {0.52f, 0.59f, 0.65f}; floor.metallic = 0.85f;
    floor.planarReflection = true;
    const auto* tile = own(Geometry::createPlane(4, 16));
    for (int i = 0; i < 3; ++i) {
        floor.roughness = 0.06f + i * 0.23f;
        add(tile, {(i - 1) * 4.0f, 0, -2}, floor, 8.3f, false);
    }
    MaterialParams wall; wall.albedo = {0.035f, 0.045f, 0.06f}; wall.metallic = 0; wall.roughness = 0.85f;
    add(own(Geometry::createSmoothBox({6, 2.5f, 0.15f})), {0, 2.5f, -5}, wall, 6.6f);
    const auto* column = own(Geometry::createSmoothBox({0.36f, 1.45f, 0.36f}));
    const auto* sphere = own(Geometry::createSphere(0.7f, 32, 48));
    MaterialParams chrome; chrome.albedo = {0.92f,0.93f,0.97f}; chrome.metallic = 1; chrome.roughness = 0.12f;
    for (int i = 0; i < 3; ++i) {
        MaterialParams glow = wall;
        glow.albedo = i == 0 ? glm::vec3(0.04f, 0.65f, 1.0f) :
                      (i == 1 ? glm::vec3(1.0f, 0.22f, 0.04f) : glm::vec3(0.7f, 0.07f, 1.0f));
        glow.emissive = glow.albedo * 4.0f;
        add(column, {(i - 1) * 4.0f, 1.45f, -2.4f}, glow, 1.6f, false);
        add(sphere, {(i - 1) * 4.0f + 0.8f, 0.72f, -0.5f}, chrome, 0.7f);
        m_items.back().excludeFromProbe = true;
    }
    m_directionalLight.direction = glm::normalize(glm::vec3(-0.4f,-1,-0.5f));
    m_directionalLight.intensity = 0.65f;
    m_pointLights = {{{-4,3,1},{0.2f,0.7f,1},18,false}, {{4,3,1},{1,0.45f,0.2f},18,false}};
    setReflectionProbe(ReflectionProbe{});
    m_suggestedCameraPos = {0,4.0f,10.0f};
    m_suggestedCameraTarget = {0,1.1f,-1.5f};
    m_suggestedFarPlane = 80;
    markShadowsDirty();
}

void Scene::loadAdvancedMaterialLab()
{
    clear();
    auto own = [&](std::unique_ptr<Mesh> mesh) {
        const Mesh* ptr=mesh.get(); m_ownedMeshes.push_back(std::move(mesh)); return ptr;
    };
    auto add = [&](const Mesh* mesh, glm::vec3 pos, const MaterialParams& mat, float radius, bool shadow=true) {
        RenderItem item; item.mesh=mesh; item.basePosition=pos; item.material=mat;
        item.localBounds={glm::vec3(0),radius}; item.castsShadow=shadow;
        updateItemTransform(item,0.0f); m_items.push_back(item);
    };
    MaterialParams stage; stage.albedo={0.10f,0.12f,0.15f}; stage.metallic=0; stage.roughness=.7f;
    add(own(Geometry::createPlane(20,20)),{0,0,0},stage,15,false);
    auto sphere=own(Geometry::createSphere(.73f,48,64));
    auto plinth=own(Geometry::createCylinder(.85f,.36f,48));
    for (int col=0;col<4;++col) for(int row=0;row<2;++row) {
        MaterialParams m; m.metallic=0; m.roughness=.38f;
        if(col==0) {m.albedo={.55f,.025f,.045f}; m.clearcoat=row?1.0f:0.0f; m.clearcoatRoughness=.08f;}
        if(col==1) {m.albedo={.82f,.86f,.91f}; m.metallic=1; m.anisotropy=row?.85f:0.0f;}
        if(col==2) {m.albedo={.025f,.065f,.24f}; m.roughness=.8f; if(row)m.sheenColor={.25f,.48f,.95f}; m.sheenRoughness=.55f;}
        if(col==3) {m.albedo={.22f,.28f,.36f}; m.metallic=.6f; m.roughness=.18f; m.iridescence=row?1.0f:0.0f; m.iridescenceThickness=380.0f;}
        glm::vec3 p{(col-1.5f)*2.5f,0,row? -1.35f:1.35f};
        add(plinth,p+glm::vec3(0,.18f,0),stage,.9f);
        add(sphere,p+glm::vec3(0,1.09f,0),m,.73f);
    }
    m_directionalLight.direction=glm::normalize(glm::vec3(-.5f,-1,-.4f));
    m_directionalLight.intensity=1.1f;
    m_pointLights={{{-4,4,3},{1,.82f,.65f},40,false},{{4,4,-2},{.55f,.75f,1},36,false}};
    m_suggestedCameraPos={0,7.0f,13.0f}; m_suggestedCameraTarget={0,.75f,0}; m_suggestedFarPlane=80;
    markShadowsDirty();
}

void Scene::loadOpticsLab()
{
    clear();
    auto own = [&](std::unique_ptr<Mesh> mesh) {
        const Mesh* ptr = mesh.get();
        m_ownedMeshes.push_back(std::move(mesh));
        return ptr;
    };
    auto add = [&](const Mesh* mesh, glm::vec3 pos, const MaterialParams& mat,
                   float radius, bool shadow = true) {
        RenderItem item;
        item.mesh = mesh; item.basePosition = pos; item.material = mat;
        item.localBounds = {glm::vec3(0), radius}; item.castsShadow = shadow;
        updateItemTransform(item, 0.0f); m_items.push_back(item);
    };
    MaterialParams stone; stone.albedo = {0.055f, 0.07f, 0.09f};
    stone.metallic = 0.1f; stone.roughness = 0.45f;
    MaterialParams white; white.albedo = {0.7f, 0.76f, 0.8f}; white.metallic = 0;
    MaterialParams cyan = white; cyan.albedo = {0.03f,0.65f,0.9f}; cyan.emissive = cyan.albedo * 2.0f;
    MaterialParams amber = white; amber.albedo = {0.95f,0.37f,0.05f}; amber.emissive = amber.albedo * 2.0f;
    const auto* floor = own(Geometry::createPlane(20, 20));
    const auto* wall = own(Geometry::createSmoothBox({6, 2.2f, 0.15f}));
    const auto* stripe = own(Geometry::createSmoothBox({0.065f, 1.7f, 0.04f}));
    const auto* pedestal = own(Geometry::createCylinder(0.83f, 0.8f, 48));
    const auto* sphere = own(Geometry::createSphere(0.84f, 48, 72));
    add(floor, {0,0,-2}, stone, 15, false);
    add(wall, {0,2.2f,-2.8f}, stone, 6.5f);
    for (int i = 0; i < 29; ++i)
        add(stripe, {-5.6f + 0.4f*i, 2.0f, -2.58f}, i % 4 == 0 ? cyan : (i % 4 == 2 ? amber : white), 1.8f, false);
    for (int i = 0; i < 4; ++i)
    {
        const float x = (i - 1.5f) * 2.3f;
        add(pedestal, {x,0.4f,0}, stone, 1.0f);
        MaterialParams glass;
        glass.albedo = glm::vec3(1); glass.metallic = 0; glass.roughness = 0.04f;
        glass.transmission = 1; glass.ior = 1.5f; glass.thickness = 1.15f;
        if (i == 1) { glass.attenuationColor = {0.08f,0.75f,0.38f}; glass.attenuationDistance = 1.4f; }
        if (i == 2) glass.roughness = 0.55f;
        if (i == 3) { glass.ior = 1.65f; glass.dispersion = 0.12f; }
        add(sphere, {x,1.66f,0}, glass, 0.84f, false);
    }
    m_directionalLight.direction = glm::normalize(glm::vec3(-0.4f,-1,-0.6f));
    m_directionalLight.intensity = 0.75f;
    m_pointLights = {{{-4,4,4},{0.6f,0.8f,1},25,false}, {{4,4,3},{1,0.75f,0.45f},25,false}};
    m_suggestedCameraPos = {0,2.6f,10.8f};
    m_suggestedCameraTarget = {0,1.6f,0};
    m_suggestedFarPlane = 80;
    markShadowsDirty();
}

void Scene::loadCrystalCavern()
{
    clear();
    auto own = [&](std::unique_ptr<Mesh> mesh) {
        const Mesh* ptr = mesh.get();
        m_ownedMeshes.push_back(std::move(mesh));
        return ptr;
    };
    auto add = [&](const Mesh* mesh, glm::vec3 pos, const MaterialParams& mat,
                   float radius, float angle = 0.0f, glm::vec3 axis = {0,0,1}, bool shadow = true) {
        RenderItem item;
        item.mesh = mesh;
        item.basePosition = pos;
        item.material = mat;
        item.localBounds = {glm::vec3(0), radius};
        item.initialAngleDeg = angle;
        item.rotationAxis = axis;
        item.castsShadow = shadow;
        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    };
    const MaterialParams stone{{0.035f,0.042f,0.065f},0.12f,0.78f,1.0f};
    const MaterialParams floorMat{{0.045f,0.055f,0.085f},0.35f,0.28f,1.0f};
    const auto* floor = own(Geometry::createPlane(24,30));
    const auto* rock = own(Geometry::createCrystal(1.7f,5.6f,7));
    const auto* rubble = own(Geometry::createCrystal(0.65f,0.85f,5));
    const auto* tall = own(Geometry::createCrystal(0.62f,4.0f,6));
    const auto* medium = own(Geometry::createCrystal(0.40f,2.5f,6));
    const auto* small = own(Geometry::createCrystal(0.23f,1.3f,6));
    add(floor,{0,0,-5},floorMat,20,0,{0,0,1},false);
    for (int i=0;i<7;++i) {
        float z=3.0f-2.7f*i;
        for (float side : {-1.0f,1.0f}) {
            add(rock,{side*(5.2f+0.35f*std::sin(float(i))),2.1f,z},stone,3.3f,
                side*(12.0f+5.0f*(i%3)),{0,0,1});
            add(rubble,{side*3.8f,0.30f,z+0.5f},stone,0.8f,25.0f*i,{1,0,1});
            add(rock,{side*3.8f,6.1f,z},stone,3.3f,side*52.0f,{0,0,1});
        }
    }
    for (int i=0;i<5;++i)
        add(rock,{(i-2)*2.1f,2.3f,-15},stone,3.3f,18.0f*(i-2),{0,0,1});
    const glm::vec3 colors[]={{0.04f,0.62f,1.0f},{0.55f,0.08f,1.0f},{1.0f,0.35f,0.045f}};
    auto cluster = [&](glm::vec3 p, int color, float angle) {
        MaterialParams crystal;
        crystal.albedo = colors[color];
        crystal.metallic = 0.3f;
        crystal.roughness = 0.18f;
        crystal.emissive = colors[color]*3.5f;
        add(tall,p+glm::vec3(0,1.85f,0),crystal,2.2f,angle,{0,0,1},false);
        for (int i=0;i<5;++i) {
            const float a=glm::two_pi<float>()*float(i)/5.0f;
            const glm::vec3 radial(std::cos(a),0,std::sin(a));
            const glm::vec3 axis(radial.z,0,-radial.x);
            add(medium,p+radial*0.68f+glm::vec3(0,1.04f,0),crystal,1.4f,30,axis,false);
            add(small,p+radial*1.25f+glm::vec3(0,0.48f,0),crystal,0.75f,42,axis,false);
        }
    };
    cluster({-2.7f,0,0.2f},0,-12);
    cluster({2.8f,0,-3.0f},1,15);
    cluster({-2.3f,0,-7.2f},2,-8);
    cluster({2.7f,0,-11.0f},0,12);
    cluster({-0.7f,0,-12.7f},1,-10);
    m_directionalLight.intensity = 0.12f;
    m_directionalLight.cascadeMaxDistance = 45.0f;
    m_pointLights = {{{-2.4f,2.0f,0.6f},colors[0],14,false},
                     {{2.5f,2.0f,-3.0f},colors[1],16,false},
                     {{-2.0f,1.8f,-7.0f},colors[2],13,false},
                     {{1.7f,2.0f,-11.0f},colors[0],18,false}};
    m_suggestedCameraPos = {0,2.4f,7.8f};
    m_suggestedCameraTarget = {0,1.7f,-6};
    m_suggestedFarPlane = 80.0f;
    markShadowsDirty();
}

void Scene::loadAncientTemple()
{
    clear();
    auto own = [&](std::unique_ptr<Mesh> mesh) {
        const Mesh* ptr = mesh.get();
        m_ownedMeshes.push_back(std::move(mesh));
        return ptr;
    };
    auto add = [&](const Mesh* mesh, glm::vec3 pos, const MaterialParams& mat,
                   float radius, float angle = 0.0f, glm::vec3 axis = {0,1,0}, bool shadow = true) {
        RenderItem item;
        item.mesh = mesh;
        item.basePosition = pos;
        item.material = mat;
        item.localBounds = {glm::vec3(0), radius};
        item.initialAngleDeg = angle;
        item.rotationAxis = axis;
        item.castsShadow = shadow;
        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    };
    const MaterialParams limestone{{0.55f,0.43f,0.30f},0.0f,0.8f,1.0f};
    const MaterialParams trim{{0.33f,0.25f,0.17f},0.0f,0.72f,1.0f};
    const MaterialParams sand{{0.32f,0.23f,0.14f},0.0f,0.9f,1.0f};
    const MaterialParams gold{{0.92f,0.57f,0.16f},0.88f,0.24f,1.0f};
    const auto* ground = own(Geometry::createPlane(70,70));
    const auto* shaft = own(Geometry::createCylinder(0.55f,4.6f,40));
    const auto* base = own(Geometry::createCylinder(0.78f,0.32f,40));
    const auto* capital = own(Geometry::createSmoothBox({0.79f,0.22f,0.79f}));
    const auto* beam = own(Geometry::createSmoothBox({0.85f,0.32f,2.1f}));
    const auto* lintel = own(Geometry::createSmoothBox({4.2f,0.38f,0.85f}));
    const auto* tile = own(Geometry::createSmoothBox({0.96f,0.12f,0.96f}));
    const auto* stair = own(Geometry::createSmoothBox({4.4f,0.15f,0.60f}));
    const auto* plinth = own(Geometry::createCylinder(1.25f,0.65f,48));
    const auto* orb = own(Geometry::createSphere(0.95f,32,48));
    const auto* ring = own(Geometry::createTorus(1.30f,0.13f,48,20));
    const auto* rubble = own(Geometry::createCrystal(0.42f,0.65f,5));
    add(ground,{0,-0.17f,-5},sand,50,0,{0,1,0},false);
    for (int i=0;i<5;++i) {
        const float z=2.0f-3.8f*i;
        for (float side : {-1.0f,1.0f}) {
            float x=side*3.4f;
            add(base,{x,0.30f,z},trim,0.9f);
            add(shaft,{x,2.76f,z},limestone,2.4f);
            add(capital,{x,5.28f,z},limestone,1.2f);
            if (i<4) add(beam,{x,5.82f,z-1.9f},trim,2.4f);
        }
    }
    add(lintel,{0,5.85f,-13.2f},limestone,4.4f);
    for (int z=0;z<8;++z)
        for (int x=0;x<3;++x)
            add(tile,{(x-1)*2.0f,0.0f,2.0f-z*2.0f},limestone,1.4f,0,{0,1,0},false);
    for (int i=0;i<3;++i)
        add(stair,{0,0.15f+i*0.28f,-9.6f-i*0.85f},trim,4.5f);
    add(plinth,{0,1.02f,-12.1f},limestone,1.4f);
    add(orb,{0,2.5f,-12.1f},gold,1.0f);
    add(ring,{0,2.5f,-12.1f},gold,1.5f,90,{1,0,0});
    for (int i=0;i<10;++i)
        add(rubble,{(i%2?1.0f:-1.0f)*(4.7f+0.2f*(i%3)),0.24f,3.0f-i*1.7f},trim,0.7f,17.0f*i,{1,0,1});
    m_directionalLight.direction = glm::normalize(glm::vec3(-0.78f,-0.65f,-0.28f));
    m_directionalLight.color = {1.0f,0.78f,0.51f};
    m_directionalLight.intensity = 3.2f;
    m_directionalLight.cascadeMaxDistance = 48.0f;
    m_suggestedCameraPos = {0.5f,2.7f,10.5f};
    m_suggestedCameraTarget = {0,2.2f,-8.0f};
    m_suggestedFarPlane = 100.0f;
    markShadowsDirty();
}

void Scene::loadModel(const std::string& path)
{
    clear();

    auto model = std::make_unique<Model>(path);
    const Model* modelPtr = model.get();

    const glm::vec3 minB = modelPtr->boundsMin();
    const glm::vec3 maxB = modelPtr->boundsMax();
    const glm::vec3 center = 0.5f * (minB + maxB);
    const float radius = std::max(0.01f, 0.5f * glm::length(maxB - minB));
    m_directionalLight.shadowCenter = center;
    m_directionalLight.shadowOrthoHalfExtent = radius * 1.25f;
    m_directionalLight.shadowDistance = radius * 2.5f;
    m_directionalLight.shadowNearPlane = std::max(0.001f, radius * 0.05f);
    m_directionalLight.shadowFarPlane = radius * 5.0f;
    m_directionalLight.cascadeMaxDistance = radius * 8.0f;
    m_ownedModels.push_back(std::move(model));
    for (const auto& part : modelPtr->parts()) {
        RenderItem item;
        item.mesh = part.mesh;
        item.material = part.material;
        item.localBounds = {0.5f * (part.min + part.max),
                            0.5f * glm::length(part.max - part.min)};
        item.worldBounds = item.localBounds;
        item.excludeFromProbe = part.material.isTransmissive();
        m_items.push_back(item);
    }
    m_suggestedNearPlane = std::max(0.001f, radius * 0.005f);
    m_suggestedFarPlane = std::max(1.0f, radius * 16.0f);
    ReflectionProbe bounds;
    bounds.center = center;
    bounds.boxMin = minB - glm::vec3(radius * 0.1f);
    bounds.boxMax = maxB + glm::vec3(radius * 0.1f);
    bounds.blendDistance = radius * 0.1f;
    m_importedBounds = bounds;
    configureImportedView(16.0f / 9.0f);
    // Neutral daylight and environment instead of the demo's colored lights.
    markShadowsDirty();
}

void Scene::configureImportedView(float aspect)
{
    if (!m_importedBounds) return;
    const auto& bounds = *m_importedBounds;
    const float radius = glm::length(bounds.boxMax - bounds.boxMin) * 0.5f;
    const float halfY = glm::radians(22.5f);
    const float halfX = std::atan(std::tan(halfY) * std::max(aspect, 0.01f));
    const float distance = radius * 1.05f / std::sin(std::min(halfX, halfY));
    m_suggestedCameraTarget = bounds.center;
    m_suggestedCameraPos = bounds.center + glm::normalize(glm::vec3(0.6f,0.35f,1.0f)) * distance;
    m_suggestedFarPlane = std::max(m_suggestedFarPlane, distance + radius * 3.0f);
    m_directionalLight.cascadeMaxDistance = m_suggestedFarPlane;
}

void Scene::useImportedProbe()
{
    if (m_importedBounds) setReflectionProbe(*m_importedBounds);
}


void Scene::loadBenchmarkScene(std::size_t objectCount)
{
    clear();

    std::vector<Vertex> vertices = {
        {{-0.5f,-0.5f, 0.5f}, {-1,-1, 1}, {0,0}, {}, {}},
        {{ 0.5f,-0.5f, 0.5f}, { 1,-1, 1}, {1,0}, {}, {}},
        {{ 0.5f, 0.5f, 0.5f}, { 1, 1, 1}, {1,1}, {}, {}},
        {{-0.5f, 0.5f, 0.5f}, {-1, 1, 1}, {0,1}, {}, {}},
        {{-0.5f,-0.5f,-0.5f}, {-1,-1,-1}, {0,0}, {}, {}},
        {{ 0.5f,-0.5f,-0.5f}, { 1,-1,-1}, {1,0}, {}, {}},
        {{ 0.5f, 0.5f,-0.5f}, { 1, 1,-1}, {1,1}, {}, {}},
        {{-0.5f, 0.5f,-0.5f}, {-1, 1,-1}, {0,1}, {}, {}}
    };

    for (Vertex& vertex : vertices)
        vertex.normal = glm::normalize(vertex.normal);

    const std::vector<unsigned int> indices = {
        0,1,2, 2,3,0,
        5,4,7, 7,6,5,
        4,0,3, 3,7,4,
        1,5,6, 6,2,1,
        3,2,6, 6,7,3,
        4,5,1, 1,0,4
    };

    auto cube = std::make_unique<Mesh>(vertices, indices, std::vector<Texture>{});
    const Mesh* cubePtr = cube.get();
    m_ownedMeshes.push_back(std::move(cube));

    const std::size_t gridSide = static_cast<std::size_t>(std::ceil(std::cbrt(static_cast<double>(objectCount))));
    const float spacing = 8.0f;
    const float halfSpan = 0.5f * static_cast<float>(gridSide - 1) * spacing;

    m_items.reserve(objectCount);

    for (std::size_t i = 0; i < objectCount; ++i)
    {
        const std::size_t x = i % gridSide;
        const std::size_t y = (i / gridSide) % gridSide;
        const std::size_t z = i / (gridSide * gridSide);

        RenderItem item;
        item.mesh = cubePtr;
        item.basePosition = glm::vec3(
            static_cast<float>(x) * spacing - halfSpan,
            static_cast<float>(y) * spacing - halfSpan,
            static_cast<float>(z) * spacing - halfSpan
        );
        item.initialAngleDeg = static_cast<float>((i * 17) % 360);
        item.angularSpeedDeg = 25.0f + static_cast<float>(i % 15);
        item.isStatic = false;
        item.castsShadow = glm::length(item.basePosition) < 16.0f;

        item.material.albedo = glm::vec3(
            0.25f + 0.7f * static_cast<float>(x) / std::max<float>(1.0f, static_cast<float>(gridSide - 1)),
            0.25f + 0.7f * static_cast<float>(y) / std::max<float>(1.0f, static_cast<float>(gridSide - 1)),
            0.35f + 0.6f * static_cast<float>((i % 7)) / 6.0f
        );
        item.material.metallic = (i % 3 == 0) ? 0.85f : 0.1f;
        item.material.roughness = 0.2f + 0.15f * static_cast<float>(i % 5);

        updateItemTransform(item, 0.0f);
        m_items.push_back(item);
    }

    m_suggestedCameraTarget = glm::vec3(0.0f);
    m_suggestedCameraPos = glm::vec3(0.0f, 0.0f, 20.0f);
    m_suggestedFarPlane = std::max(200.0f, halfSpan * 4.0f);

    addDefaultPointLights(glm::vec3(0.0f), 1.5f);
    for (PointLight& l : m_pointLights)
        l.castsShadow = false;
    markShadowsDirty();
}

void Scene::update(float elapsedTime, ThreadPool* threadPool)
{
    if (m_items.empty())
        return;

    constexpr std::size_t minParallelItems = 512;

    if (!threadPool || threadPool->threadCount() <= 1 || m_items.size() < minParallelItems)
    {
        bool dynamicShadowMoved = false;

        for (RenderItem& item : m_items)
        {
            if (item.isStatic || (item.angularSpeedDeg == 0.0f && item.bobAmplitude == 0.0f))
                continue;

            updateItemTransform(item, elapsedTime);

            if (item.castsShadow)
                dynamicShadowMoved = true;
        }

        if (dynamicShadowMoved)
            markShadowsDirty();
        return;
    }

    std::vector<std::uint8_t> shadowMovedPerThread(threadPool->threadCount(), 0);

    threadPool->parallelFor(
        m_items.size(),
        minParallelItems,
        [&](std::size_t begin, std::size_t end, std::size_t threadIdx)
        {
            std::uint8_t movedShadow = 0;
            for (std::size_t i = begin; i < end; ++i)
            {
                RenderItem& item = m_items[i];
                if (item.isStatic || (item.angularSpeedDeg == 0.0f && item.bobAmplitude == 0.0f))
                    continue;

                updateItemTransform(item, elapsedTime);

                if (item.castsShadow)
                    movedShadow = 1;
            }
            shadowMovedPerThread[threadIdx] = movedShadow;
        }
    );

    if (std::any_of(
            shadowMovedPerThread.begin(),
            shadowMovedPerThread.end(),
            [](std::uint8_t v) { return v != 0; }
        ))
    {
        markShadowsDirty();
    }
}

void Scene::setDirectionalLight(const DirectionalLight& light)
{
    m_directionalLight = light;
    markShadowsDirty();
}

const DirectionalLight& Scene::directionalLight() const
{
    return m_directionalLight;
}

void Scene::addPointLight(const PointLight& light)
{
    m_pointLights.push_back(light);
    markShadowsDirty();
}

const std::vector<PointLight>& Scene::pointLights() const
{
    return m_pointLights;
}

void Scene::addRenderItem(const RenderItem& item)
{
    RenderItem copy = item;
    copy.normalMatrix = glm::mat3(glm::transpose(glm::inverse(copy.transform)));
    m_items.push_back(copy);
    markShadowsDirty(); // also invalidate static reflection captures
}

const std::vector<RenderItem>& Scene::items() const
{
    return m_items;
}

void Scene::setReflectionProbe(const ReflectionProbe& probe)
{
    // Reject invalid or degenerate volumes; center must lie strictly inside.
    if (glm::all(glm::lessThan(probe.boxMin, probe.center)) &&
        glm::all(glm::lessThan(probe.center, probe.boxMax)) &&
        probe.blendDistance > 0.0f)
        m_reflectionProbe = probe;
    else
        m_reflectionProbe.reset();
    markShadowsDirty();
}

void Scene::markShadowsDirty()
{
    ++m_shadowVersion;
}

std::uint64_t Scene::shadowVersion() const
{
    return m_shadowVersion;
}

const glm::vec3& Scene::suggestedCameraPosition() const
{
    return m_suggestedCameraPos;
}

const glm::vec3& Scene::suggestedCameraTarget() const
{
    return m_suggestedCameraTarget;
}

float Scene::suggestedFarPlane() const
{
    return m_suggestedFarPlane;
}
