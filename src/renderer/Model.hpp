

#pragma once

#include "Mesh.hpp"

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

    void draw(const Shader& shader) const;

private:
    std::filesystem::path directory;

    std::vector<std::unique_ptr<Mesh>> meshes;
    std::vector<GLuint> textureIDs;

    std::unordered_map<std::string, GLuint> textureCache;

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
        const aiScene* scene
    );

    GLuint loadTexture(const std::filesystem::path& path);

    GLuint loadEmbeddedTexture(const aiTexture* texture);
};
