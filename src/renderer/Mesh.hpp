#pragma once

#include "RenderConfig.hpp"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <optional>
#include <string>
#include <vector>

struct Vertex
{
    glm::vec3 position{};
    glm::vec3 normal{};
    glm::vec2 texCoords{};
    glm::vec3 tangent{};
    glm::vec3 bitangent{};
};

struct Texture
{
    GLuint id = 0;
    std::string type;
};

class Shader;

class Mesh
{
public:
    Mesh(
        const std::vector<Vertex>& vertices,
        const std::vector<unsigned int>& indices,
        const std::vector<Texture>& textures,
        std::optional<MaterialParams> material = std::nullopt
    );

    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    void draw(const Shader& shader, bool bindTextures = true) const;

private:
    GLuint VAO = 0;
    GLuint VBO = 0;
    GLuint EBO = 0;

    GLsizei indexCount = 0;

    std::vector<Texture> textures;
    std::optional<MaterialParams> material;
};
