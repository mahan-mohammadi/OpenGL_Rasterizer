#include "Shader.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace
{
    std::string trimLine(std::string_view s)
    {
        const auto start = s.find_first_not_of(" \t\r");
        if (start == std::string_view::npos)
            return {};
        const auto end = s.find_last_not_of(" \t\r");
        return std::string(s.substr(start, end - start + 1));
    }

    bool parseInclude(std::string_view line, std::string& outRelPath)
    {
        const auto start = line.find_first_not_of(" \t");
        if (start == std::string_view::npos)
            return false;
        const auto trimmed = line.substr(start);
        if (!trimmed.starts_with("#include"))
            return false;
        const auto quote1 = trimmed.find('"');
        if (quote1 == std::string_view::npos)
            return false;
        const auto quote2 = trimmed.find('"', quote1 + 1);
        if (quote2 == std::string_view::npos || quote2 <= quote1 + 1)
            return false;
        outRelPath = std::string(trimmed.substr(quote1 + 1, quote2 - quote1 - 1));
        return true;
    }

    bool isPragmaOnce(std::string_view line)
    {
        return trimLine(line) == "#pragma once";
    }
}

std::string Shader::loadFilePreprocessed(
    const std::filesystem::path& path,
    std::unordered_set<std::string>& pragmaOnceSet,
    std::vector<std::string>& includeStack,
    std::vector<TrackedFile>& outTracked
)
{
    std::error_code ec;
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(path, ec);
    const std::string key = (ec ? path : canonical).string();

    if (std::find(includeStack.begin(), includeStack.end(), key) != includeStack.end())
        throw std::runtime_error("Cyclic shader #include detected: " + key);

    if (pragmaOnceSet.contains(key))
        return {};

    std::ifstream file(path);
    if (!file)
        throw std::runtime_error("Cannot open shader: " + path.string());

    std::error_code timeEc;
    const auto mtime = std::filesystem::last_write_time(path, timeEc);
    if (std::none_of(outTracked.begin(), outTracked.end(), [&](const TrackedFile& f) { return f.path == (ec ? path : canonical); }))
        outTracked.push_back({ec ? path : canonical, timeEc ? std::filesystem::file_time_type{} : mtime});

    includeStack.push_back(key);
    std::ostringstream result;
    std::string line;
    const std::filesystem::path baseDir = path.parent_path();

    while (std::getline(file, line))
    {
        if (isPragmaOnce(line))
        {
            pragmaOnceSet.insert(key);
            result << '\n';
            continue;
        }
        std::string includeRel;
        if (parseInclude(line, includeRel))
        {
            const std::filesystem::path includePath = (baseDir / includeRel).lexically_normal();
            result << loadFilePreprocessed(includePath, pragmaOnceSet, includeStack, outTracked) << '\n';
        }
        else
        {
            result << line << '\n';
        }
    }

    includeStack.pop_back();
    return result.str();
}

GLuint Shader::compile(GLenum type, const std::string& source)
{
    GLuint shader = glCreateShader(type);
    if (!shader)
        throw std::runtime_error("Failed to create OpenGL shader object");

    const char* sourcePointer = source.c_str();
    glShaderSource(shader, 1, &sourcePointer, nullptr);
    glCompileShader(shader);

    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (!success)
    {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<std::size_t>(std::max(1, length)), '\0');
        glGetShaderInfoLog(shader, length, nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error("Shader compilation failed:\n" + log);
    }

    return shader;
}

GLuint Shader::buildProgram(std::vector<TrackedFile>& outTracked) const
{
    outTracked.clear();
    GLuint vertexShader = 0;
    GLuint fragmentShader = 0;
    GLuint program = 0;

    try
    {
        try
        {
            std::unordered_set<std::string> once;
            std::vector<std::string> stack;
            vertexShader = compile(GL_VERTEX_SHADER, loadFilePreprocessed(m_vertexPath, once, stack, outTracked));
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error("Vertex shader '" + m_vertexPath + "': " + e.what());
        }

        try
        {
            std::unordered_set<std::string> once;
            std::vector<std::string> stack;
            fragmentShader = compile(GL_FRAGMENT_SHADER, loadFilePreprocessed(m_fragmentPath, once, stack, outTracked));
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error("Fragment shader '" + m_fragmentPath + "': " + e.what());
        }

        program = glCreateProgram();
        if (!program)
            throw std::runtime_error("Failed to create shader program");

        glAttachShader(program, vertexShader);
        glAttachShader(program, fragmentShader);
        glLinkProgram(program);

        GLint success = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &success);
        if (!success)
        {
            GLint length = 0;
            glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
            std::string log(static_cast<std::size_t>(std::max(1, length)), '\0');
            glGetProgramInfoLog(program, length, nullptr, log.data());
            throw std::runtime_error(
                "Shader linking failed (" + m_vertexPath + " + " + m_fragmentPath + "):\n" + log
            );
        }
    }
    catch (...)
    {
        if (vertexShader)
            glDeleteShader(vertexShader);
        if (fragmentShader)
            glDeleteShader(fragmentShader);
        if (program)
            glDeleteProgram(program);
        throw;
    }

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    return program;
}

Shader::Shader(const std::string& vertexPath, const std::string& fragmentPath)
    : m_vertexPath(vertexPath), m_fragmentPath(fragmentPath)
{
    programID = buildProgram(m_trackedFiles);
}

Shader::~Shader()
{
    if (programID)
        glDeleteProgram(programID);
}

Shader::Shader(Shader&& other) noexcept
    : programID(std::exchange(other.programID, 0)),
      m_vertexPath(std::move(other.m_vertexPath)),
      m_fragmentPath(std::move(other.m_fragmentPath)),
      m_trackedFiles(std::move(other.m_trackedFiles)),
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
        m_vertexPath = std::move(other.m_vertexPath);
        m_fragmentPath = std::move(other.m_fragmentPath);
        m_trackedFiles = std::move(other.m_trackedFiles);
        uniformCache = std::move(other.uniformCache);
    }
    return *this;
}

bool Shader::reload(bool force)
{
    if (!force)
        return reloadIfModified();
    try
    {
        std::vector<TrackedFile> tracked;
        const GLuint newProgram = buildProgram(tracked);
        if (programID)
            glDeleteProgram(programID);
        programID = newProgram;
        m_trackedFiles = std::move(tracked);
        uniformCache.clear();
        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "[Shader Reload Failed] " << e.what() << '\n';
        return false;
    }
}

bool Shader::reloadIfModified()
{
    bool changed = false;
    for (const auto& f : m_trackedFiles)
    {
        std::error_code ec;
        const auto mtime = std::filesystem::last_write_time(f.path, ec);
        if (!ec && mtime != f.mtime)
        {
            changed = true;
            break;
        }
    }
    return changed ? reload(true) : false;
}

void Shader::bindUniformBlock(const char* blockName, GLuint bindingPoint) const
{
    if (!programID || !glGetUniformBlockIndex || !glUniformBlockBinding)
        return;
    const GLuint index = glGetUniformBlockIndex(programID, blockName);
    if (index != GL_INVALID_INDEX)
        glUniformBlockBinding(programID, index, bindingPoint);
}

bool Shader::isValid() const
{
    return programID != 0;
}

void Shader::use() const
{
    glUseProgram(programID);
}

GLint Shader::getLocation(std::string_view name) const
{
    if (const auto it = uniformCache.find(name); it != uniformCache.end())
        return it->second;

    std::string key(name);
    const GLint location = glGetUniformLocation(programID, key.c_str());
    uniformCache.emplace(std::move(key), location);
    return location;
}

void Shader::setInt(GLint loc, int value) const { if (loc != -1) glUniform1i(loc, value); }
void Shader::setFloat(GLint loc, float value) const { if (loc != -1) glUniform1f(loc, value); }
void Shader::setVec2(GLint loc, const glm::vec2& value) const { if (loc != -1) glUniform2fv(loc, 1, glm::value_ptr(value)); }
void Shader::setVec3(GLint loc, const glm::vec3& value) const { if (loc != -1) glUniform3fv(loc, 1, glm::value_ptr(value)); }
void Shader::setVec4(GLint loc, const glm::vec4& value) const { if (loc != -1) glUniform4fv(loc, 1, glm::value_ptr(value)); }
void Shader::setMat3(GLint loc, const glm::mat3& matrix) const { if (loc != -1) glUniformMatrix3fv(loc, 1, GL_FALSE, glm::value_ptr(matrix)); }
void Shader::setMat4(GLint loc, const glm::mat4& matrix) const { if (loc != -1) glUniformMatrix4fv(loc, 1, GL_FALSE, glm::value_ptr(matrix)); }

void Shader::setInt(std::string_view name, int value) const { setInt(getLocation(name), value); }
void Shader::setFloat(std::string_view name, float value) const { setFloat(getLocation(name), value); }
void Shader::setVec2(std::string_view name, const glm::vec2& value) const { setVec2(getLocation(name), value); }
void Shader::setVec3(std::string_view name, const glm::vec3& value) const { setVec3(getLocation(name), value); }
void Shader::setVec4(std::string_view name, const glm::vec4& value) const { setVec4(getLocation(name), value); }
void Shader::setMat3(std::string_view name, const glm::mat3& matrix) const { setMat3(getLocation(name), matrix); }
void Shader::setMat4(std::string_view name, const glm::mat4& matrix) const { setMat4(getLocation(name), matrix); }
