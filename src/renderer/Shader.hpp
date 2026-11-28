#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

class Shader
{
public:
    Shader(
        const std::string& vertexPath,
        const std::string& fragmentPath
    );

    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    bool isValid() const;
    void use() const;

    void setInt(std::string_view name, int value) const;
    void setFloat(std::string_view name, float value) const;
    void setVec3(std::string_view name, const glm::vec3& value) const;
    void setMat3(std::string_view name, const glm::mat3& matrix) const;
    void setMat4(std::string_view name, const glm::mat4& matrix) const;

private:
    struct TransparentHash
    {
        using is_transparent = void;
        std::size_t operator()(std::string_view sv) const noexcept
        {
            return std::hash<std::string_view>{}(sv);
        }
    };

    GLuint programID = 0;
    mutable std::unordered_map<std::string, GLint, TransparentHash, std::equal_to<>> uniformCache;

    GLint getUniformLocation(std::string_view name) const;

    static std::string loadFile(const std::string& path);

    static GLuint compile(
        GLenum type,
        const std::string& source
    );
};
