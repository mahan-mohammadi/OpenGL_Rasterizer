

#include "Shader.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <sstream>
#include <stdexcept>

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
        vertexShader = compile(
            GL_VERTEX_SHADER,
            loadFile(vertexPath)
        );

        fragmentShader = compile(
            GL_FRAGMENT_SHADER,
            loadFile(fragmentPath)
        );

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
                "Shader linking failed:\n" + log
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

void Shader::use() const
{
    glUseProgram(programID);
}

void Shader::setInt(
    const std::string& name,
    int value
) const
{
    GLint location = glGetUniformLocation(
        programID,
        name.c_str()
    );

    if (location != -1)
        glUniform1i(location, value);
}

void Shader::setFloat(
    const std::string& name,
    float value
) const
{
    GLint location = glGetUniformLocation(
        programID,
        name.c_str()
    );

    if (location != -1)
        glUniform1f(location, value);
}

void Shader::setVec3(
    const std::string& name,
    const glm::vec3& value
) const
{
    GLint location = glGetUniformLocation(
        programID,
        name.c_str()
    );

    if (location != -1)
    {
        glUniform3fv(
            location,
            1,
            glm::value_ptr(value)
        );
    }
}

void Shader::setMat4(
    const std::string& name,
    const glm::mat4& matrix
) const
{
    GLint location = glGetUniformLocation(
        programID,
        name.c_str()
    );

    if (location != -1)
    {
        glUniformMatrix4fv(
            location,
            1,
            GL_FALSE,
            glm::value_ptr(matrix)
        );
    }
}
