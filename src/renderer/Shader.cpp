#include "Shader.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

std::string Shader::loadFile(const std::string& path)
{
    std::ifstream file(path);

    if (!file)
    {
        throw std::runtime_error(
            "Cannot open shader: " + path
        );
    }

    std::stringstream buffer;
    buffer << file.rdbuf();

    return buffer.str();
}

GLuint Shader::compile(
    GLenum type,
    const std::string& source
)
{
    GLuint shader = glCreateShader(type);
    if (!shader)
    {
        throw std::runtime_error("Failed to create OpenGL shader object");
    }

    const char* sourcePointer = source.c_str();

    glShaderSource(shader, 1, &sourcePointer, nullptr);
    glCompileShader(shader);

    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (!success)
    {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);

        std::string log(
            static_cast<std::size_t>(length),
            '\0'
        );

        glGetShaderInfoLog(
            shader,
            length,
            nullptr,
            log.data()
        );

        glDeleteShader(shader);

        throw std::runtime_error(
            "Shader compilation failed:\n" + log
        );
    }

    return shader;
}

Shader::Shader(
    const std::string& vertexPath,
    const std::string& fragmentPath
)
{
    GLuint vertexShader = 0;
    GLuint fragmentShader = 0;

    try
    {
        try
        {
            vertexShader = compile(GL_VERTEX_SHADER, loadFile(vertexPath));
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error("Vertex shader '" + vertexPath + "': " + e.what());
        }

        try
        {
            fragmentShader = compile(GL_FRAGMENT_SHADER, loadFile(fragmentPath));
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error("Fragment shader '" + fragmentPath + "': " + e.what());
        }

        programID = glCreateProgram();

        if (!programID)
        {
            throw std::runtime_error(
                "Failed to create shader program"
            );
        }

        glAttachShader(programID, vertexShader);
        glAttachShader(programID, fragmentShader);
        glLinkProgram(programID);

        GLint success = GL_FALSE;
        glGetProgramiv(programID, GL_LINK_STATUS, &success);

        if (!success)
        {
            GLint length = 0;
            glGetProgramiv(programID, GL_INFO_LOG_LENGTH, &length);

            std::string log(
                static_cast<std::size_t>(length),
                '\0'
            );

            glGetProgramInfoLog(
                programID,
                length,
                nullptr,
                log.data()
            );

            throw std::runtime_error(
                "Shader linking failed (" + vertexPath + " + " + fragmentPath + "):\n" + log
            );
        }
    }
    catch (...)
    {
        if (vertexShader)
            glDeleteShader(vertexShader);

        if (fragmentShader)
            glDeleteShader(fragmentShader);

        if (programID)
        {
            glDeleteProgram(programID);
            programID = 0;
        }

        throw;
    }

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
}

Shader::~Shader()
{
    if (programID)
        glDeleteProgram(programID);
}

Shader::Shader(Shader&& other) noexcept
    : programID(std::exchange(other.programID, 0)),
      uniformCache(std::move(other.uniformCache))
{
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    if (this != &other)
    {
        if (programID)
            glDeleteProgram(programID);
        programID = std::exchange(other.programID, 0);
        uniformCache = std::move(other.uniformCache);
    }
    return *this;
}

bool Shader::isValid() const
{
    return programID != 0;
}

void Shader::use() const
{
    glUseProgram(programID);
}

GLint Shader::getUniformLocation(std::string_view name) const
{
    if (const auto it = uniformCache.find(name); it != uniformCache.end())
        return it->second;

    std::string key(name);
    const GLint location = glGetUniformLocation(programID, key.c_str());
    uniformCache.emplace(std::move(key), location);
    return location;
}

void Shader::setInt(std::string_view name, int value) const
{
    const GLint location = getUniformLocation(name);
    if (location != -1)
        glUniform1i(location, value);
}

void Shader::setFloat(std::string_view name, float value) const
{
    const GLint location = getUniformLocation(name);
    if (location != -1)
        glUniform1f(location, value);
}

void Shader::setVec3(std::string_view name, const glm::vec3& value) const
{
    const GLint location = getUniformLocation(name);
    if (location != -1)
        glUniform3fv(location, 1, glm::value_ptr(value));
}

void Shader::setMat3(std::string_view name, const glm::mat3& matrix) const
{
    const GLint location = getUniformLocation(name);
    if (location != -1)
        glUniformMatrix3fv(location, 1, GL_FALSE, glm::value_ptr(matrix));
}

void Shader::setMat4(std::string_view name, const glm::mat4& matrix) const
{
    const GLint location = getUniformLocation(name);
    if (location != -1)
        glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(matrix));
}
