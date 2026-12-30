#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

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
    GLuint id() const { return programID; }

    // Hot-reload from disk if any source or included file changed (or force=true).
    bool reload(bool force = true);
    bool reloadIfModified();

    // UBO binding helper (supported in OpenGL 3.1+).
    void bindUniformBlock(const char* blockName, GLuint bindingPoint) const;

    // Cached integer location API for hot per-draw paths.
    GLint getLocation(std::string_view name) const;
    void setInt(GLint loc, int value) const;
    void setFloat(GLint loc, float value) const;
    void setVec2(GLint loc, const glm::vec2& value) const;
    void setVec3(GLint loc, const glm::vec3& value) const;
    void setVec4(GLint loc, const glm::vec4& value) const;
    void setMat3(GLint loc, const glm::mat3& matrix) const;
    void setMat4(GLint loc, const glm::mat4& matrix) const;

    void setInt(std::string_view name, int value) const;
    void setFloat(std::string_view name, float value) const;
    void setVec2(std::string_view name, const glm::vec2& value) const;
    void setVec3(std::string_view name, const glm::vec3& value) const;
    void setVec4(std::string_view name, const glm::vec4& value) const;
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

    struct TrackedFile
    {
        std::filesystem::path path;
        std::filesystem::file_time_type mtime{};
    };

    GLuint programID = 0;
    std::string m_vertexPath;
    std::string m_fragmentPath;
    std::vector<TrackedFile> m_trackedFiles;
    mutable std::unordered_map<std::string, GLint, TransparentHash, std::equal_to<>> uniformCache;

    GLuint buildProgram(std::vector<TrackedFile>& outTracked) const;
    static std::string loadFilePreprocessed(
        const std::filesystem::path& path,
        std::unordered_set<std::string>& pragmaOnceSet,
        std::vector<std::string>& includeStack,
        std::vector<TrackedFile>& outTracked
    );
    static GLuint compile(GLenum type, const std::string& source);
};
