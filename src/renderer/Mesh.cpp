#include "Mesh.hpp"
#include "Shader.hpp"

#include <cstddef>
#include <utility>

Mesh::Mesh(
    const std::vector<Vertex>& vertices,
    const std::vector<unsigned int>& indices,
    const std::vector<Texture>& textures,
    std::optional<MaterialParams> material
)
    : textures(textures),
      material(material)
{
    indexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(VAO);

    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
        vertices.data(),
        GL_STATIC_DRAW
    );

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
        indices.data(),
        GL_STATIC_DRAW
    );

    glVertexAttribPointer(
        0, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        reinterpret_cast<void*>(offsetof(Vertex, position))
    );
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(
        1, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        reinterpret_cast<void*>(offsetof(Vertex, normal))
    );
    glEnableVertexAttribArray(1);

    glVertexAttribPointer(
        2, 2, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        reinterpret_cast<void*>(offsetof(Vertex, texCoords))
    );
    glEnableVertexAttribArray(2);

    glVertexAttribPointer(
        3, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        reinterpret_cast<void*>(offsetof(Vertex, tangent))
    );
    glEnableVertexAttribArray(3);

    glVertexAttribPointer(
        4, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        reinterpret_cast<void*>(offsetof(Vertex, bitangent))
    );
    glEnableVertexAttribArray(4);

    glBindVertexArray(0);
}

Mesh::~Mesh()
{
    if (VAO)
        glDeleteVertexArrays(1, &VAO);

    if (VBO)
        glDeleteBuffers(1, &VBO);

    if (EBO)
        glDeleteBuffers(1, &EBO);
}

Mesh::Mesh(Mesh&& other) noexcept
    : VAO(std::exchange(other.VAO, 0)),
      VBO(std::exchange(other.VBO, 0)),
      EBO(std::exchange(other.EBO, 0)),
      indexCount(std::exchange(other.indexCount, 0)),
      textures(std::move(other.textures)),
      material(other.material)
{
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    if (this != &other)
    {
        if (VAO)
            glDeleteVertexArrays(1, &VAO);
        if (VBO)
            glDeleteBuffers(1, &VBO);
        if (EBO)
            glDeleteBuffers(1, &EBO);

        VAO = std::exchange(other.VAO, 0);
        VBO = std::exchange(other.VBO, 0);
        EBO = std::exchange(other.EBO, 0);
        indexCount = std::exchange(other.indexCount, 0);
        textures = std::move(other.textures);
        material = other.material;
    }
    return *this;
}

void Mesh::draw(const Shader& shader, bool bindTextures) const
{
    bool hasDiffuseTexture = false;
    bool hasNormalMap = false;
    bool hasMetallicRoughnessMap = false;
    bool hasAOMap = false;
    bool hasEmissiveMap = false;

    const float cutoff = material ? material->alphaCutoff : -1.0f;
    shader.setFloat("uAlphaCutoff", cutoff);
    if (!bindTextures) {
        // Alpha-tested foliage and curtains must also cut out their shadow/AO silhouettes.
        if (cutoff >= 0.0f) {
            for (const Texture& texture : textures) {
                if (texture.type == "texture_diffuse" || texture.type == "texture_baseColor") {
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, texture.id);
                    shader.setInt("uAlbedoMap", 0);
                    hasDiffuseTexture = true;
                    break;
                }
            }
        }
        shader.setInt("uHasAlbedoMap", hasDiffuseTexture ? 1 : 0);
    }
    if (bindTextures)
    {
        if (material.has_value())
        {
            shader.setVec3("uAlbedo", material->albedo);
            shader.setFloat("uMetallic", material->metallic);
            shader.setFloat("uRoughness", material->roughness);
            shader.setFloat("uAO", material->ao);
            shader.setVec3("uEmissive", material->emissive);
            shader.setFloat("uOpacity", material->opacity);
            shader.setVec3("uRimColor", material->rimColor);
            shader.setFloat("uRimStrength", material->rimStrength);
            shader.setFloat("uTransmission", material->transmission);
            shader.setFloat("uIOR", material->ior);
            shader.setFloat("uThickness", material->thickness);
            shader.setVec3("uAttenuationColor", material->attenuationColor);
            shader.setFloat("uAttenuationDistance", material->attenuationDistance);
            shader.setFloat("uDispersion", material->dispersion);
            shader.setFloat("uClearcoat", material->clearcoat);
            shader.setFloat("uClearcoatRoughness", material->clearcoatRoughness);
            shader.setFloat("uAnisotropy", material->anisotropy);
            shader.setFloat("uAnisotropyRotation", material->anisotropyRotation);
            shader.setVec3("uSheenColor", material->sheenColor);
            shader.setFloat("uSheenRoughness", material->sheenRoughness);
            shader.setFloat("uIridescence", material->iridescence);
            shader.setFloat("uIridescenceIOR", material->iridescenceIOR);
            shader.setFloat("uIridescenceThickness", material->iridescenceThickness);
        }

        // Texture unit layout:
        // 0: Albedo, 1: Normal, 2: MetallicRoughness, 3: AO,
        // 4: ShadowMap, 5..7: IBL, 8: Emissive
        for (const Texture& texture : textures)
        {
            if (texture.type == "texture_diffuse" ||
                texture.type == "texture_baseColor")
            {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, texture.id);
                shader.setInt("uAlbedoMap", 0);
                hasDiffuseTexture = true;
            }
            else if (texture.type == "texture_normal")
            {
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, texture.id);
                shader.setInt("uNormalMap", 1);
                hasNormalMap = true;
            }
            else if (texture.type == "texture_metallicRoughness")
            {
                glActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, texture.id);
                shader.setInt("uMetallicRoughnessMap", 2);
                hasMetallicRoughnessMap = true;
            }
            else if (texture.type == "texture_ao")
            {
                glActiveTexture(GL_TEXTURE3);
                glBindTexture(GL_TEXTURE_2D, texture.id);
                shader.setInt("uAOMap", 3);
                hasAOMap = true;
            }
            else if (texture.type == "texture_emissive")
            {
                glActiveTexture(GL_TEXTURE8);
                glBindTexture(GL_TEXTURE_2D, texture.id);
                shader.setInt("uEmissiveMap", 8);
                hasEmissiveMap = true;
            }
        }

        shader.setInt("uHasAlbedoMap", hasDiffuseTexture ? 1 : 0);
        shader.setInt("uHasNormalMap", hasNormalMap ? 1 : 0);
        shader.setInt("uHasMetallicRoughnessMap", hasMetallicRoughnessMap ? 1 : 0);
        shader.setInt("uHasAOMap", hasAOMap ? 1 : 0);
        shader.setInt("uHasEmissiveMap", hasEmissiveMap ? 1 : 0);
    }

    glBindVertexArray(VAO);

    glDrawElements(
        GL_TRIANGLES,
        indexCount,
        GL_UNSIGNED_INT,
        nullptr
    );

    glBindVertexArray(0);

    auto unbindUnit = [](GLenum unit)
    {
        glActiveTexture(unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    };

    if (hasDiffuseTexture)
        unbindUnit(GL_TEXTURE0);
    if (hasNormalMap)
        unbindUnit(GL_TEXTURE1);
    if (hasMetallicRoughnessMap)
        unbindUnit(GL_TEXTURE2);
    if (hasAOMap)
        unbindUnit(GL_TEXTURE3);
    if (hasEmissiveMap)
        unbindUnit(GL_TEXTURE8);

    if (hasDiffuseTexture || hasNormalMap || hasMetallicRoughnessMap || hasAOMap || hasEmissiveMap)
        glActiveTexture(GL_TEXTURE0);
}
