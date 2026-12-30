#include "ScreenReflections.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_inverse.hpp>

namespace {
void bind(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}
void allocate(ScopedTexture& tex, GLenum format, int w, int h, int levels = 1) {
    tex.reset();
    glGenTextures(1, tex.ptr());
    bind(0, tex.get());
    for (int i = 0; i < levels; ++i)
        glTexImage2D(GL_TEXTURE_2D, i, format,
                     std::max(1, w >> i), std::max(1, h >> i), 0,
                     format == GL_R32F ? GL_RED : GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
constexpr GLenum baseAttachments[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
constexpr GLenum allAttachments[] = {
    GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
    GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3, GL_COLOR_ATTACHMENT4
};
int pow2(int v) { int p = 1; while (p < v) p *= 2; return p; }
}

ScreenReflections::ScreenReflections(const std::string& assets)
    : m_reduce(assets + "/shaders/fullscreen.vert", assets + "/shaders/ssr_hiz.frag"),
      m_trace(assets + "/shaders/fullscreen.vert", assets + "/shaders/ssr_trace.frag"),
      m_composite(assets + "/shaders/fullscreen.vert", assets + "/shaders/ssr_composite.frag"),
      m_temporal(assets + "/shaders/fullscreen.vert", assets + "/shaders/ssr_temporal.frag") {
    glGenFramebuffers(1, m_work.ptr());
    glGenVertexArrays(1, m_vao.ptr());
}

bool ScreenReflections::valid() const {
    return m_reduce.isValid() && m_trace.isValid() && m_composite.isValid();
}

bool ScreenReflections::resize(int w, int h) {
    if (w == m_width && h == m_height) return true;
    invalidateHistory();
    GLint limit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    int pw = pow2(w), ph = pow2(h);
    if (w <= 0 || h <= 0 || pw > limit || ph > limit) return false;
    m_paddedWidth = pw;
    m_paddedHeight = ph;
    m_levels = 1;
    for (int n = std::max(pw, ph); n > 1; n >>= 1) ++m_levels;
    for (auto& t : m_geometry) allocate(t, GL_RGBA16F, w, h);
    allocate(m_hiz, GL_R32F, pw, ph, m_levels);
    allocate(m_scratch, GL_R32F, pw, ph);
    allocate(m_result, GL_RGBA16F, (w + 1) / 2, (h + 1) / 2);
    glBindFramebuffer(GL_FRAMEBUFFER, m_work.get());
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    for (GLuint t : {m_scratch.get(), m_result.get()}) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    }
    m_width = w;
    m_height = h;
    return true;
}

bool ScreenReflections::beginGeometry(GLuint scene, int w, int h) {
    GLint buffers = 0;
    glGetIntegerv(GL_MAX_DRAW_BUFFERS, &buffers);
    if (!valid() || buffers < 5 || !resize(w, h)) {
        glBindFramebuffer(GL_FRAMEBUFFER, scene);
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    for (int i = 0; i < 3; ++i)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2 + i, GL_TEXTURE_2D, m_geometry[i].get(), 0);
    glDrawBuffers(5, allAttachments);
    const float zero[4] = {0, 0, 0, 0};
    for (int i = 2; i < 5; ++i)
        glClearBufferfv(GL_COLOR, i, zero);
    glViewport(0, 0, w, h);
    bind(0, 0);
    return true;
}

void ScreenReflections::endGeometry(GLuint scene) {
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    glDrawBuffers(2, baseAttachments);
    for (int i = 0; i < 3; ++i)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2 + i, GL_TEXTURE_2D, 0, 0);
}

std::size_t ScreenReflections::evaluate(GLuint scene, GLuint hdr, GLuint depth,
    const glm::mat4& projection, const glm::mat4& view, int steps, float threshold, bool temporal) {
    m_temporalActive = false;
    m_historyReused = false;
    if (!temporal) invalidateHistory();

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glBindVertexArray(m_vao.get());
    glBindFramebuffer(GL_FRAMEBUFFER, m_work.get());

    // Direct mip-to-mip Hi-Z reduction using BASE_LEVEL/MAX_LEVEL avoids
    // per-level glCopyTexSubImage2D copies from a scratch target.
    m_reduce.use();
    m_reduce.setInt("uSource", 0);
    for (int level = 0; level < m_levels; ++level) {
        const int w = std::max(1, m_paddedWidth >> level);
        const int h = std::max(1, m_paddedHeight >> level);
        glViewport(0, 0, w, h);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_hiz.get(), level);
        if (level == 0) {
            bind(0, depth);
        } else {
            bind(0, m_hiz.get());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, level - 1);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level - 1);
        }
        m_reduce.setInt("uLevel", level - 1);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    bind(0, m_hiz.get());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, m_levels - 1);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_result.get(), 0);
    glViewport(0, 0, (m_width + 1) / 2, (m_height + 1) / 2);
    m_trace.use();
    bind(0, depth); m_trace.setInt("uDepth", 0);
    bind(1, m_geometry[0].get()); m_trace.setInt("uNormal", 1);
    bind(2, hdr); m_trace.setInt("uHDR", 2);
    bind(3, m_hiz.get()); m_trace.setInt("uHiZ", 3);
    m_trace.setMat4("uProjection", projection);
    m_trace.setMat4("uInvProjection", glm::inverse(projection));
    m_trace.setInt("uMaxLevel", m_levels - 1);
    m_trace.setInt("uSteps", steps);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    GLuint reflection = temporal ? resolveTemporal(depth, projection, view) : m_result.get();
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    glViewport(0, 0, m_width, m_height);
    m_composite.use();
    const GLuint textures[] = {hdr, depth, m_geometry[0].get(), m_geometry[1].get(), m_geometry[2].get(), reflection};
    const char* names[] = {"uHDR", "uDepth", "uNormal", "uFallback", "uFactor", "uReflection"};
    for (int i = 0; i < 6; ++i) {
        bind(i, textures[i]);
        m_composite.setInt(names[i], i);
    }
    m_composite.setMat4("uProjection", projection);
    m_composite.setFloat("uBloomThreshold", threshold);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    for (int i = 0; i < 6; ++i) bind(i, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    return static_cast<std::size_t>(m_levels);
}

GLuint ScreenReflections::resolveTemporal(GLuint depth, const glm::mat4& projection, const glm::mat4& view) {
    if (!m_temporal.isValid()) {
        invalidateHistory();
        return m_result.get();
    }
    const int w = (m_width + 1) / 2, h = (m_height + 1) / 2;
    if (w != m_historyWidth || h != m_historyHeight) {
        invalidateHistory();
        for (auto& t : m_history) allocate(t, GL_RGBA16F, w, h);
        for (auto& t : m_historyGeometry) allocate(t, GL_RGBA16F, w, h);
        // Validate framebuffer completeness only when allocating/resizing, never per frame.
        glBindFramebuffer(GL_FRAMEBUFFER, m_work.get());
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_history[0].get(), 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_historyGeometry[0].get(), 0);
        glDrawBuffers(2, baseAttachments);
        const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
        glDrawBuffer(GL_COLOR_ATTACHMENT0);
        if (!complete) {
            m_historyWidth = 0;
            m_historyHeight = 0;
            return m_result.get();
        }
        m_historyWidth = w;
        m_historyHeight = h;
    }
    const auto invView = glm::inverse(view), prevInv = glm::inverse(m_prevView);
    if (glm::length(glm::vec3(invView[3] - prevInv[3])) > 2.0f ||
        glm::dot(glm::vec3(invView[2]), glm::vec3(prevInv[2])) < 0.85f)
        invalidateHistory();
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            if (std::abs(projection[i][j] - m_prevProjection[i][j]) > 0.001f)
                invalidateHistory();

    const int dst = 1 - m_historyIndex;
    glBindFramebuffer(GL_FRAMEBUFFER, m_work.get());
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_history[dst].get(), 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_historyGeometry[dst].get(), 0);
    glDrawBuffers(2, baseAttachments);

    glViewport(0, 0, w, h);
    m_temporal.use();
    const GLuint textures[] = {m_result.get(), depth, m_geometry[0].get(), m_history[m_historyIndex].get(), m_historyGeometry[m_historyIndex].get()};
    const char* names[] = {"uCurrent", "uDepth", "uNormal", "uHistory", "uHistoryGeometry"};
    for (int i = 0; i < 5; ++i) {
        bind(i, textures[i]);
        m_temporal.setInt(names[i], i);
    }
    m_temporal.setMat4("uInvProjection", glm::inverse(projection));
    m_temporal.setMat4("uInvView", invView);
    m_temporal.setMat4("uPrevView", m_prevView);
    m_temporal.setMat4("uPrevProjection", m_prevProjection);
    m_temporal.setInt("uHistoryValid", m_historyValid ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    m_historyReused = m_historyValid;
    m_temporalActive = true;
    m_historyIndex = dst;
    m_historyValid = true;
    m_prevView = view;
    m_prevProjection = projection;

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    return m_history[m_historyIndex].get();
}
