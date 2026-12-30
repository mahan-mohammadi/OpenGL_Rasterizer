#include "SSAO.hpp"
#include <algorithm>
#include <random>
#include <stdexcept>

namespace {
void allocate(ScopedTexture& tex, GLint internal, GLenum format, GLenum type, int w, int h, GLint filter) {
    if (!tex) glGenTextures(1, tex.ptr());
    glBindTexture(GL_TEXTURE_2D, tex.get());
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
void bind(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}
void check() {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Incomplete SSAO framebuffer");
}
}
SSAO::SSAO(const std::string& assets)
    : m_geometry(assets + "/shaders/depth_normal.vert", assets + "/shaders/depth_normal.frag"),
      m_sample(assets + "/shaders/fullscreen.vert", assets + "/shaders/ssao.frag"),
      m_blur(assets + "/shaders/fullscreen.vert", assets + "/shaders/ssao_blur.frag") {
    glGenVertexArrays(1, m_vao.ptr());
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> rand(0.0f, 1.0f);
    for (std::size_t i = 0; i < m_kernel.size(); ++i) {
        glm::vec3 v(rand(rng)*2-1, rand(rng)*2-1, rand(rng));
        float t = float((i*5)%m_kernel.size()) / float(m_kernel.size()-1);
        m_kernel[i] = glm::normalize(v) * (0.1f + 0.9f*t*t);
    }
    // Upload static SSAO sample kernel and constant texture bindings once.
    m_sample.use();
    m_sample.setInt("uDepth", 0);
    m_sample.setInt("uNormal", 1);
    for (std::size_t i = 0; i < m_kernel.size(); ++i)
        m_sample.setVec3("uKernel[" + std::to_string(i) + "]", m_kernel[i]);
    m_blur.use();
    m_blur.setInt("uAO", 0);
    m_blur.setInt("uNormal", 1);
}
bool SSAO::valid() const { return m_geometry.isValid() && m_sample.isValid() && m_blur.isValid(); }
void SSAO::resize(int w, int h) {
    if (w == m_width && h == m_height) return;
    m_width = w; m_height = h;
    glActiveTexture(GL_TEXTURE0);
    if (!m_geometryFbo) glGenFramebuffers(1, m_geometryFbo.ptr());
    glBindFramebuffer(GL_FRAMEBUFFER, m_geometryFbo.get());
    allocate(m_normal, GL_RGBA16F, GL_RGBA, GL_FLOAT, w, h, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_normal.get(), 0);
    allocate(m_depth, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, w, h, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depth.get(), 0);
    check();
    for (int i = 0; i < 2; ++i) {
        if (!m_fbo[i]) glGenFramebuffers(1, m_fbo[i].ptr());
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo[i].get());
        allocate(m_ao[i], GL_R8, GL_RED, GL_UNSIGNED_BYTE, (w+1)/2, (h+1)/2, i ? GL_LINEAR : GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ao[i].get(), 0);
        check();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0); bind(0, 0);
}
void SSAO::beginGeometry(const glm::mat4& view, const glm::mat4& projection) {
    glBindFramebuffer(GL_FRAMEBUFFER, m_geometryFbo.get());
    glViewport(0, 0, m_width, m_height);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE);
    glDisable(GL_BLEND); glDisable(GL_STENCIL_TEST);
    const float zero[4] = {0,0,0,0};
    glClearBufferfv(GL_COLOR, 0, zero); glClear(GL_DEPTH_BUFFER_BIT);
    m_geometry.use(); m_geometry.setMat4("uView", view); m_geometry.setMat4("uProjection", projection);
}
void SSAO::evaluate(const glm::mat4& projection, float radius, float strength, int samples) {
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glViewport(0, 0, (m_width+1)/2, (m_height+1)/2);
    glBindVertexArray(m_vao.get());
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo[0].get());
    m_sample.use();
    m_sample.setMat4("uProjection", projection);
    m_sample.setMat4("uInvProjection", glm::inverse(projection));
    m_sample.setFloat("uRadius", radius);
    m_sample.setFloat("uStrength", strength);
    m_sample.setInt("uSamples", std::clamp(samples, 4, 16));
    bind(0, m_depth.get()); bind(1, m_normal.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo[1].get());
    m_blur.use();
    m_blur.setInt("uFilterRadius", samples <= 12 ? 1 : 2);
    bind(0, m_ao[0].get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    bind(1, 0); bind(0, 0); glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE);
}
