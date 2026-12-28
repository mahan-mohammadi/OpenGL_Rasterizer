#pragma once
#include "GLResource.hpp"
#include "Shader.hpp"
#include <array>
#include <string>
#include <cstddef>

// Dedicated raster-only SSR: optional MRTs, conservative nearest-depth
// hierarchy, half-rate trace and bilateral reconstruction into the HDR FBO.
class ScreenReflections {
public:
    explicit ScreenReflections(const std::string& assets);
    bool valid() const;
    bool beginGeometry(GLuint scene, int width, int height);
    void endGeometry(GLuint scene);
    std::size_t evaluate(GLuint scene, GLuint hdr, GLuint depth,
        const glm::mat4& projection, const glm::mat4& view, int steps, float bloomThreshold, bool temporal);
    void invalidateHistory() { m_historyValid = false; }
    bool temporalActive() const { return m_temporalActive; }
    bool historyReused() const { return m_historyReused; }
private:
    bool resize(int width, int height);
    GLuint resolveTemporal(GLuint depth, const glm::mat4& projection, const glm::mat4& view);
    Shader m_reduce, m_trace, m_composite, m_temporal;
    std::array<ScopedTexture,2> m_history, m_historyGeometry;
    glm::mat4 m_prevView{1.0f}, m_prevProjection{1.0f};
    int m_historyIndex=0, m_historyWidth=0, m_historyHeight=0;
    bool m_historyValid=false, m_temporalActive=false, m_historyReused=false;
    ScopedFramebuffer m_work;
    ScopedVertexArray m_vao;
    std::array<ScopedTexture,3> m_geometry;
    ScopedTexture m_hiz, m_scratch, m_result;
    int m_width=0, m_height=0, m_paddedWidth=0, m_paddedHeight=0, m_levels=0;
};
