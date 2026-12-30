

#pragma once

#include "Mesh.hpp"

#include <glm/glm.hpp>
#include <assimp/scene.h>

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class Shader;

class Model
{
public:
    explicit Model(const std::string& path);
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    Model(Model&&) noexcept = default;
    Model& operator=(Model&&) noexcept = default;

    void draw(const Shader& shader, bool bindTextures = true) const;

    struct Part { const Mesh* mesh; glm::vec3 min, max; MaterialParams material; };
    const std::vector<Part>& parts() const { return m_parts; }
    const glm::vec3& boundsMin() const;
    const glm::vec3& boundsMax() const;

private:
    std::filesystem::path directory;

    std::vector<std::unique_ptr<Mesh>> meshes;
    std::vector<Part> m_parts;
    std::vector<GLuint> textureIDs;

    std::unordered_map<std::string, GLuint> textureCache;

    glm::vec3 m_boundsMin{0.0f};
    glm::vec3 m_boundsMax{0.0f};
    bool m_hasBounds = false;
    bool m_isGltf = false;

    void load(const std::string& path);

    void processNode(
        const aiNode* node,
        const aiScene* scene
    );

    std::unique_ptr<Mesh> processMesh(
        const aiMesh* mesh,
        const aiScene* scene
    );

    std::vector<Texture> loadMaterialTextures(
        const aiMaterial* material,
        aiTextureType type,
        const std::string& typeName,
        const aiScene* scene,
        bool srgb = false
    );

    GLuint loadTexture(const std::filesystem::path& path, bool srgb = false);

    GLuint loadEmbeddedTexture(const aiTexture* texture, bool srgb = false);
};
