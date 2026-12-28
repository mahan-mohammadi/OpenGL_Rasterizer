#pragma once
#include "GLResource.hpp"
#include "Shader.hpp"
#include <array>
#include <string>

class SSAO {
public:
    explicit SSAO(const std::string& assets);
    void resize(int width, int height);
    void beginGeometry(const glm::mat4& view, const glm::mat4& projection);
    void evaluate(const glm::mat4& projection, float radius, float strength, int samples = 16);
    const Shader& geometryShader() const { return m_geometry; }
    GLuint texture() const { return m_ao[1].get(); }
    bool valid() const;
private:
    Shader m_geometry, m_sample, m_blur;
    ScopedFramebuffer m_geometryFbo;
    ScopedTexture m_normal, m_depth;
    std::array<ScopedFramebuffer, 2> m_fbo;
    std::array<ScopedTexture, 2> m_ao;
    ScopedVertexArray m_vao;
    std::array<glm::vec3, 16> m_kernel;
    int m_width = 0, m_height = 0;
};
