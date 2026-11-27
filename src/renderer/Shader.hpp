

#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <string>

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

    void use() const;

    void setInt(const std::string& name, int value) const;
    void setFloat(const std::string& name, float value) const;
    void setVec3(const std::string& name, const glm::vec3& value) const;

    void setMat4(
        const std::string& name,
        const glm::mat4& matrix
    ) const;

private:
    GLuint programID = 0;

    static std::string loadFile(const std::string& path);

    static GLuint compile(
        GLenum type,
        const std::string& source
    );
};
