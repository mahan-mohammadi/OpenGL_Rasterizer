

#include "Model.hpp"
#include "Shader.hpp"

#include <assimp/Importer.hpp>
#include <assimp/config.h>
#include <assimp/GltfMaterial.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <iostream>
#include <limits>
#include <stdexcept>

Model::Model(const std::string& path)
{
    try
    {
        load(path);
    }
    catch (...)
    {
        if (!textureIDs.empty())
        {
            glDeleteTextures(
                static_cast<GLsizei>(textureIDs.size()),
                textureIDs.data()
            );
            textureIDs.clear();
        }
        throw;
    }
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
    importer.SetPropertyBool(AI_CONFIG_PP_PTV_KEEP_HIERARCHY, true);

    const aiScene* scene = importer.ReadFile(
        path,
        aiProcess_Triangulate |
        aiProcess_GenSmoothNormals |
        aiProcess_CalcTangentSpace |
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
    auto ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){return static_cast<char>(std::tolower(c));});
    m_isGltf = ext == ".gltf" || ext == ".glb";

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
    glm::vec3 partMin(std::numeric_limits<float>::max()), partMax(-std::numeric_limits<float>::max());

    for (unsigned int i = 0; i < mesh->mNumVertices; ++i)
    {
        Vertex vertex{};

        vertex.position = {
            mesh->mVertices[i].x,
            mesh->mVertices[i].y,
            mesh->mVertices[i].z
        };

        partMin = glm::min(partMin, vertex.position);
        partMax = glm::max(partMax, vertex.position);
        if (!m_hasBounds)
        {
            m_boundsMin = vertex.position;
            m_boundsMax = vertex.position;
            m_hasBounds = true;
        }
        else
        {
            m_boundsMin = glm::min(m_boundsMin, vertex.position);
            m_boundsMax = glm::max(m_boundsMax, vertex.position);
        }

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

        if (mesh->HasTangentsAndBitangents())
        {
            vertex.tangent = {
                mesh->mTangents[i].x,
                mesh->mTangents[i].y,
                mesh->mTangents[i].z
            };
            vertex.bitangent = {
                mesh->mBitangents[i].x,
                mesh->mBitangents[i].y,
                mesh->mBitangents[i].z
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

    std::optional<MaterialParams> meshMaterial;

    if (mesh->mMaterialIndex < scene->mNumMaterials)
    {
        const aiMaterial* material =
            scene->mMaterials[mesh->mMaterialIndex];

        auto appendTextures = [&](std::vector<Texture>& dst, std::vector<Texture> src)
        {
            dst.insert(dst.end(), src.begin(), src.end());
        };

        auto diffuseTextures = loadMaterialTextures(
            material,
            aiTextureType_DIFFUSE,
            "texture_diffuse",
            scene,
            true
        );
        if (diffuseTextures.empty())
        {
            diffuseTextures = loadMaterialTextures(
                material,
                aiTextureType_BASE_COLOR,
                "texture_diffuse",
                scene,
                true
            );
        }
        appendTextures(textures, std::move(diffuseTextures));

        auto normalTextures = loadMaterialTextures(
            material,
            aiTextureType_NORMALS,
            "texture_normal",
            scene,
            false
        );
        if (normalTextures.empty())
        {
            normalTextures = loadMaterialTextures(
                material,
                aiTextureType_NORMAL_CAMERA,
                "texture_normal",
                scene,
                false
            );
        }
        appendTextures(textures, std::move(normalTextures));

        auto mrTextures = loadMaterialTextures(
            material,
            aiTextureType_METALNESS,
            "texture_metallicRoughness",
            scene,
            false
        );
        if (mrTextures.empty())
        {
            mrTextures = loadMaterialTextures(
                material,
                aiTextureType_DIFFUSE_ROUGHNESS,
                "texture_metallicRoughness",
                scene,
                false
            );
        }
        appendTextures(textures, std::move(mrTextures));

        auto aoTextures = loadMaterialTextures(
            material,
            aiTextureType_AMBIENT_OCCLUSION,
            "texture_ao",
            scene,
            false
        );
        if (aoTextures.empty())
        {
            aoTextures = loadMaterialTextures(
                material,
                aiTextureType_LIGHTMAP,
                "texture_ao",
                scene,
                false
            );
        }
        appendTextures(textures, std::move(aoTextures));

        auto emissiveTextures = loadMaterialTextures(
            material,
            aiTextureType_EMISSIVE,
            "texture_emissive",
            scene,
            true
        );
        const bool hasEmissiveTex = !emissiveTextures.empty();
        appendTextures(textures, std::move(emissiveTextures));

        auto heightTextures = loadMaterialTextures(
            material,
            aiTextureType_HEIGHT,
            "texture_height",
            scene,
            false
        );
        if (heightTextures.empty())
        {
            heightTextures = loadMaterialTextures(
                material,
                aiTextureType_DISPLACEMENT,
                "texture_height",
                scene,
                false
            );
        }
        appendTextures(textures, std::move(heightTextures));

        MaterialParams params;
        if (m_isGltf) { params.albedo=glm::vec3(1); params.metallic=1; params.roughness=1; params.thickness=0; }
#ifdef AI_MATKEY_TRANSMISSION_FACTOR
        material->Get(AI_MATKEY_TRANSMISSION_FACTOR, params.transmission);
        params.transmission = std::clamp(params.transmission, 0.0f, 1.0f);
#endif
#ifdef AI_MATKEY_REFRACTI
        material->Get(AI_MATKEY_REFRACTI, params.ior);
        params.ior = std::clamp(params.ior, 1.0f, 3.0f);
#endif
#ifdef AI_MATKEY_VOLUME_THICKNESS_FACTOR
        material->Get(AI_MATKEY_VOLUME_THICKNESS_FACTOR, params.thickness);
        params.thickness = std::max(0.0f, params.thickness);
#endif

        aiColor4D colorFactor(1.0f, 1.0f, 1.0f, 1.0f);
        if (material->Get(AI_MATKEY_BASE_COLOR, colorFactor) == AI_SUCCESS ||
            material->Get(AI_MATKEY_COLOR_DIFFUSE, colorFactor) == AI_SUCCESS)
        {
            const glm::vec3 color(colorFactor.r, colorFactor.g, colorFactor.b);
            if (!m_isGltf && !textures.empty() && glm::dot(color, color) < 1e-4f)
                params.albedo = glm::vec3(1.0f);
            else
                params.albedo = color;
        }
        else if (!textures.empty())
        {
            params.albedo = glm::vec3(1.0f);
        }

        float metallic = params.metallic;
        if (material->Get(AI_MATKEY_METALLIC_FACTOR, metallic) == AI_SUCCESS)
            params.metallic = std::clamp(metallic, 0.0f, 1.0f);

        float roughness = params.roughness;
        if (material->Get(AI_MATKEY_ROUGHNESS_FACTOR, roughness) == AI_SUCCESS)
            params.roughness = std::clamp(roughness, 0.04f, 1.0f);

#ifdef AI_MATKEY_CLEARCOAT_FACTOR
        if (material->Get(AI_MATKEY_CLEARCOAT_FACTOR, params.clearcoat) == AI_SUCCESS)
            params.clearcoat = std::clamp(params.clearcoat,0.0f,1.0f);
#endif
#ifdef AI_MATKEY_CLEARCOAT_ROUGHNESS_FACTOR
        if (material->Get(AI_MATKEY_CLEARCOAT_ROUGHNESS_FACTOR, params.clearcoatRoughness) == AI_SUCCESS)
            params.clearcoatRoughness = std::clamp(params.clearcoatRoughness,0.04f,1.0f);
#endif
#ifdef AI_MATKEY_SHEEN_COLOR_FACTOR
        aiColor3D sheen(0,0,0);
        if (material->Get(AI_MATKEY_SHEEN_COLOR_FACTOR, sheen) == AI_SUCCESS)
            params.sheenColor = glm::clamp(glm::vec3(sheen.r,sheen.g,sheen.b),glm::vec3(0),glm::vec3(1));
#endif
#ifdef AI_MATKEY_SHEEN_ROUGHNESS_FACTOR
        if (material->Get(AI_MATKEY_SHEEN_ROUGHNESS_FACTOR, params.sheenRoughness) == AI_SUCCESS)
            params.sheenRoughness = std::clamp(params.sheenRoughness,0.04f,1.0f);
#endif
#ifdef AI_MATKEY_ANISOTROPY_FACTOR
        if (material->Get(AI_MATKEY_ANISOTROPY_FACTOR, params.anisotropy) == AI_SUCCESS)
            params.anisotropy = std::clamp(params.anisotropy,-1.0f,1.0f);
#endif
#ifdef AI_MATKEY_ANISOTROPY_ROTATION
        material->Get(AI_MATKEY_ANISOTROPY_ROTATION, params.anisotropyRotation);
#endif


        aiColor3D emissiveFactor(0.0f, 0.0f, 0.0f);
        if (material->Get(AI_MATKEY_COLOR_EMISSIVE, emissiveFactor) == AI_SUCCESS)
            params.emissive = glm::vec3(emissiveFactor.r, emissiveFactor.g, emissiveFactor.b);
        if (hasEmissiveTex && glm::dot(params.emissive, params.emissive) < 1e-4f)
            params.emissive = glm::vec3(1.0f);
#ifdef AI_MATKEY_EMISSIVE_INTENSITY
        float emissiveStrength=1.0f;
        if(material->Get(AI_MATKEY_EMISSIVE_INTENSITY,emissiveStrength)==AI_SUCCESS)
            params.emissive *= std::max(0.0f,emissiveStrength);
#endif


        float opacity = 1.0f;
        if (material->Get(AI_MATKEY_OPACITY, opacity) == AI_SUCCESS)
            params.opacity = std::clamp(opacity, 0.0f, 1.0f);

        aiString alphaMode;
        if (material->Get(AI_MATKEY_GLTF_ALPHAMODE, alphaMode) == AI_SUCCESS)
        {
            const std::string mode = alphaMode.C_Str();
            if (mode == "BLEND") {
                params.opacity = std::min(params.opacity, colorFactor.a);
                params.opacity = std::min(params.opacity, 0.998f);
            } else if (mode == "MASK") {
                params.opacity = 1.0f;
                params.alphaCutoff = 0.5f;
#ifdef AI_MATKEY_GLTF_ALPHACUTOFF
                material->Get(AI_MATKEY_GLTF_ALPHACUTOFF, params.alphaCutoff);
#endif
                // Fold base-color alpha into the texture threshold.
                params.alphaCutoff /= std::max(colorFactor.a, 0.000001f);
            } else if (mode == "OPAQUE") params.opacity = 1.0f;
        }

        int twoSided = 0;
        if (material->Get(AI_MATKEY_TWOSIDED, twoSided) == AI_SUCCESS)
            params.doubleSided = (twoSided != 0);

        meshMaterial = params;
    }

    auto result = std::make_unique<Mesh>(vertices, indices, textures, meshMaterial);
    m_parts.push_back({result.get(), partMin, partMax, meshMaterial.value_or(MaterialParams{})});
    return result;
}

std::vector<Texture> Model::loadMaterialTextures(
    const aiMaterial* material,
    aiTextureType type,
    const std::string& typeName,
    const aiScene* scene,
    bool srgb
)
{
    std::vector<Texture> result;
    const std::string csPrefix = srgb ? "srgb:" : "lin:";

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

            const std::string key = csPrefix + "embedded:" + relativePath;

            auto cached = textureCache.find(key);

            if (cached != textureCache.end())
            {
                id = cached->second;
            }
            else
            {
                id = loadEmbeddedTexture(embedded, srgb);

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

            const std::string key = csPrefix + fullPath.string();

            auto cached = textureCache.find(key);

            if (cached != textureCache.end())
            {
                id = cached->second;
            }
            else
            {
                id = loadTexture(fullPath, srgb);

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

static void applyAnisotropicFiltering()
{
    if (GLAD_GL_EXT_texture_filter_anisotropic)
    {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(maxAniso, 8.0f));
    }
}

static GLint chooseInternalFormat(GLenum format, bool srgb)
{
    if (srgb)
    {
        if (format == GL_RGBA) return GL_SRGB8_ALPHA8;
        if (format == GL_RGB)  return GL_SRGB8;
    }
    return static_cast<GLint>(format);
}

GLuint Model::loadTexture(const std::filesystem::path& path, bool srgb)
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
        chooseInternalFormat(format, srgb),
        width,
        height,
        0,
        format,
        GL_UNSIGNED_BYTE,
        data
    );

    glGenerateMipmap(GL_TEXTURE_2D);

    if (format == GL_RED)
    {
        const GLint swizzleMask[] = {GL_RED, GL_RED, GL_RED, GL_ONE};
        glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, swizzleMask);
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    applyAnisotropicFiltering();

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(data);

    return texture;
}

GLuint Model::loadEmbeddedTexture(const aiTexture* texture, bool srgb)
{
    if (!texture || !texture->pcData)
        return 0;

    int width = 0;
    int height = 0;
    int channels = 0;

    stbi_uc* stbiData = nullptr;
    std::vector<stbi_uc> rawRgba;
    const stbi_uc* uploadPtr = nullptr;

    GLenum format = GL_RGBA;

    if (texture->mHeight == 0)
    {
        if (texture->mWidth >
            static_cast<unsigned int>(std::numeric_limits<int>::max()))
        {
            std::cerr << "Embedded texture is too large\n";
            return 0;
        }

        stbiData = stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(texture->pcData),
            static_cast<int>(texture->mWidth),
            &width,
            &height,
            &channels,
            0
        );

        if (!stbiData)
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
                stbi_image_free(stbiData);
                return 0;
        }
        uploadPtr = stbiData;
    }
    else
    {
        width = static_cast<int>(texture->mWidth);
        height = static_cast<int>(texture->mHeight);
        rawRgba.resize(
            static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4
        );

        for (int i = 0; i < width * height; ++i)
        {
            const aiTexel& texel = texture->pcData[i];
            rawRgba[static_cast<std::size_t>(i) * 4 + 0] = texel.r;
            rawRgba[static_cast<std::size_t>(i) * 4 + 1] = texel.g;
            rawRgba[static_cast<std::size_t>(i) * 4 + 2] = texel.b;
            rawRgba[static_cast<std::size_t>(i) * 4 + 3] = texel.a;
        }

        format = GL_RGBA;
        uploadPtr = rawRgba.data();
    }

    GLuint textureID = 0;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        chooseInternalFormat(format, srgb),
        width,
        height,
        0,
        format,
        GL_UNSIGNED_BYTE,
        uploadPtr
    );

    glGenerateMipmap(GL_TEXTURE_2D);

    if (format == GL_RED)
    {
        const GLint swizzleMask[] = {GL_RED, GL_RED, GL_RED, GL_ONE};
        glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, swizzleMask);
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    applyAnisotropicFiltering();

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (stbiData)
        stbi_image_free(stbiData);

    std::cout << "Loaded embedded texture: "
              << width << "x" << height << '\n';

    return textureID;
}

void Model::draw(const Shader& shader, bool bindTextures) const
{
    for (const auto& mesh : meshes)
    {
        mesh->draw(shader, bindTextures);
    }
}

const glm::vec3& Model::boundsMin() const
{
    return m_boundsMin;
}

const glm::vec3& Model::boundsMax() const
{
    return m_boundsMax;
}
