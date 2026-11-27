

#include "Model.hpp"
#include "Shader.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

Model::Model(const std::string& path)
{
    load(path);
}

Model::~Model()
{
    if (!textureIDs.empty())
    {
        glDeleteTextures(
            static_cast<GLsizei>(textureIDs.size()),
            textureIDs.data()
        );
    }
}

void Model::load(const std::string& path)
{
    Assimp::Importer importer;

    const aiScene* scene = importer.ReadFile(
        path,
        aiProcess_Triangulate |
        aiProcess_GenSmoothNormals |
        aiProcess_FlipUVs |
        aiProcess_JoinIdenticalVertices |
        aiProcess_ImproveCacheLocality |
        aiProcess_PreTransformVertices
    );

    if (!scene ||
        !scene->mRootNode ||
        (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE))
    {
        throw std::runtime_error(
            "Assimp failed to load model: " +
            std::string(importer.GetErrorString())
        );
    }

    directory = std::filesystem::absolute(path).parent_path();

    processNode(scene->mRootNode, scene);

    if (meshes.empty())
    {
        throw std::runtime_error(
            "Model contains no meshes: " + path
        );
    }

    std::cout << "Loaded model: " << path
              << " (" << meshes.size() << " meshes)\n";
}

void Model::processNode(
    const aiNode* node,
    const aiScene* scene
)
{
    for (unsigned int i = 0; i < node->mNumMeshes; ++i)
    {
        const aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];

        meshes.push_back(processMesh(mesh, scene));
    }

    for (unsigned int i = 0; i < node->mNumChildren; ++i)
    {
        processNode(node->mChildren[i], scene);
    }
}

std::unique_ptr<Mesh> Model::processMesh(
    const aiMesh* mesh,
    const aiScene* scene
)
{
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    std::vector<Texture> textures;

    vertices.reserve(mesh->mNumVertices);

    for (unsigned int i = 0; i < mesh->mNumVertices; ++i)
    {
        Vertex vertex{};

        vertex.position = {
            mesh->mVertices[i].x,
            mesh->mVertices[i].y,
            mesh->mVertices[i].z
        };

        if (mesh->HasNormals())
        {
            vertex.normal = {
                mesh->mNormals[i].x,
                mesh->mNormals[i].y,
                mesh->mNormals[i].z
            };
        }

        if (mesh->mTextureCoords[0])
        {
            vertex.texCoords = {
                mesh->mTextureCoords[0][i].x,
                mesh->mTextureCoords[0][i].y
            };
        }

        vertices.push_back(vertex);
    }

    for (unsigned int i = 0; i < mesh->mNumFaces; ++i)
    {
        const aiFace& face = mesh->mFaces[i];

        for (unsigned int j = 0; j < face.mNumIndices; ++j)
        {
            indices.push_back(face.mIndices[j]);
        }
    }

    if (mesh->mMaterialIndex < scene->mNumMaterials)
    {
        const aiMaterial* material =
            scene->mMaterials[mesh->mMaterialIndex];

        auto diffuseTextures = loadMaterialTextures(
            material,
            aiTextureType_DIFFUSE,
            "texture_diffuse",
            scene
        );

        textures.insert(
            textures.end(),
            diffuseTextures.begin(),
            diffuseTextures.end()
        );

        auto baseColorTextures = loadMaterialTextures(
            material,
            aiTextureType_BASE_COLOR,
            "texture_diffuse",
            scene
        );

        textures.insert(
            textures.end(),
            baseColorTextures.begin(),
            baseColorTextures.end()
        );
    }

    return std::make_unique<Mesh>(
        vertices,
        indices,
        textures
    );
}

std::vector<Texture> Model::loadMaterialTextures(
    const aiMaterial* material,
    aiTextureType type,
    const std::string& typeName,
    const aiScene* scene
)
{
    std::vector<Texture> result;

    for (unsigned int i = 0; i < material->GetTextureCount(type); ++i)
    {
        aiString texturePath;
        material->GetTexture(type, i, &texturePath);

        std::string relativePath = texturePath.C_Str();

        GLuint id = 0;

        // Embedded textures are referenced using names such as "*0".
        if (!relativePath.empty() && relativePath[0] == '*')
        {
            const aiTexture* embedded =
                scene->GetEmbeddedTexture(relativePath.c_str());

            if (!embedded)
            {
                std::cerr << "Embedded texture not found: "
                          << relativePath << '\n';
                continue;
            }

            const std::string key = "embedded:" + relativePath;

            auto cached = textureCache.find(key);

            if (cached != textureCache.end())
            {
                id = cached->second;
            }
            else
            {
                id = loadEmbeddedTexture(embedded);

                if (!id)
                    continue;

                textureCache[key] = id;
                textureIDs.push_back(id);
            }
        }
        else
        {
            std::replace(
                relativePath.begin(),
                relativePath.end(),
                '\\',
                '/'
            );

            const std::filesystem::path fullPath =
                (directory / relativePath).lexically_normal();

            const std::string key = fullPath.string();

            auto cached = textureCache.find(key);

            if (cached != textureCache.end())
            {
                id = cached->second;
            }
            else
            {
                id = loadTexture(fullPath);

                if (!id)
                    continue;

                textureCache[key] = id;
                textureIDs.push_back(id);
            }
        }

        result.push_back({id, typeName});
    }

    return result;
}

GLuint Model::loadTexture(const std::filesystem::path& path)
{
    int width = 0;
    int height = 0;
    int channels = 0;

    stbi_uc* data = stbi_load(
        path.string().c_str(),
        &width,
        &height,
        &channels,
        0
    );

    if (!data)
    {
        std::cerr << "Failed to load texture: "
                  << path << '\n';
        return 0;
    }

    GLenum format = GL_RGB;

    switch (channels)
    {
        case 1: format = GL_RED; break;
        case 2: format = GL_RG; break;
        case 3: format = GL_RGB; break;
        case 4: format = GL_RGBA; break;

        default:
            stbi_image_free(data);
            return 0;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        static_cast<GLint>(format),
        width,
        height,
        0,
        format,
        GL_UNSIGNED_BYTE,
        data
    );

    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        GL_LINEAR_MIPMAP_LINEAR
    );
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MAG_FILTER,
        GL_LINEAR
    );

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(data);

    return texture;
}

GLuint Model::loadEmbeddedTexture(const aiTexture* texture)
{
    if (!texture || !texture->pcData)
        return 0;

    int width = 0;
    int height = 0;
    int channels = 0;

    stbi_uc* data = nullptr;

    GLenum format = GL_RGBA;

    if (texture->mHeight == 0)
    {
        // Compressed embedded image: mWidth is the byte count.
        if (texture->mWidth >
            static_cast<unsigned int>(std::numeric_limits<int>::max()))
        {
            std::cerr << "Embedded texture is too large\n";
            return 0;
        }

        data = stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(texture->pcData),
            static_cast<int>(texture->mWidth),
            &width,
            &height,
            &channels,
            0
        );

        if (!data)
        {
            std::cerr << "Failed to decode embedded texture\n";
            return 0;
        }

        switch (channels)
        {
            case 1: format = GL_RED; break;
            case 2: format = GL_RG; break;
            case 3: format = GL_RGB; break;
            case 4: format = GL_RGBA; break;

            default:
                stbi_image_free(data);
                return 0;
        }
    }
    else
    {
        // Uncompressed Assimp texels are stored as BGRA.
        width = static_cast<int>(texture->mWidth);
        height = static_cast<int>(texture->mHeight);
        format = GL_BGRA;

        data = new stbi_uc[
            static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4
        ];

        for (int i = 0; i < width * height; ++i)
        {
            const aiTexel& texel = texture->pcData[i];

            data[i * 4 + 0] = texel.r;
            data[i * 4 + 1] = texel.g;
            data[i * 4 + 2] = texel.b;
            data[i * 4 + 3] = texel.a;
        }

        format = GL_RGBA;
    }

    GLuint textureID = 0;

    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA,
        width,
        height,
        0,
        format,
        GL_UNSIGNED_BYTE,
        data
    );

    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        GL_LINEAR_MIPMAP_LINEAR
    );
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MAG_FILTER,
        GL_LINEAR
    );

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (texture->mHeight == 0)
        stbi_image_free(data);
    else
        delete[] data;

    std::cout << "Loaded embedded texture: "
              << width << "x" << height << '\n';

    return textureID;
}

void Model::draw(const Shader& shader) const
{
    for (const auto& mesh : meshes)
    {
        mesh->draw(shader);
    }
}
