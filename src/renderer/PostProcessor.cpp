#include "PostProcessor.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

PostProcessor::PostProcessor(int width, int height)
    : m_width(std::max(1, width)),
      m_height(std::max(1, height)),
      m_bloomWidth(std::max(1, m_width / 4)),
      m_bloomHeight(std::max(1, m_height / 4))
{
    glGenVertexArrays(1, &m_fullscreenVao);
    try
    {
        createResources();
    }
    catch (...)
    {
        destroyResources();
        if (m_fullscreenVao != 0)
        {
            glDeleteVertexArrays(1, &m_fullscreenVao);
            m_fullscreenVao = 0;
        }
        throw;
    }
}

PostProcessor::~PostProcessor()
{
    destroyResources();
    if (m_fullscreenVao != 0)
        glDeleteVertexArrays(1, &m_fullscreenVao);
}

PostProcessor::PostProcessor(PostProcessor&& other) noexcept
    : m_width(std::exchange(other.m_width, 0)),
      m_height(std::exchange(other.m_height, 0)),
      m_bloomWidth(std::exchange(other.m_bloomWidth, 0)),
      m_bloomHeight(std::exchange(other.m_bloomHeight, 0)),
      m_hdrFbo(std::exchange(other.m_hdrFbo, 0)),
      m_rboDepth(std::exchange(other.m_rboDepth, 0)),
      m_displayFbo(std::exchange(other.m_displayFbo, 0)),
      m_displayTexture(std::exchange(other.m_displayTexture, 0)),
      m_fullscreenVao(std::exchange(other.m_fullscreenVao, 0))
{
    for (int i = 0; i < PyramidLevels; ++i) {
        m_pyramidFbo[i] = std::exchange(other.m_pyramidFbo[i], 0);
        m_pyramidTex[i] = std::exchange(other.m_pyramidTex[i], 0);
    }
    for (int i = 0; i < 2; ++i)
    {
        m_colorBuffers[i] = std::exchange(other.m_colorBuffers[i], 0);
        m_pingpongFbo[i] = std::exchange(other.m_pingpongFbo[i], 0);
        m_pingpongBuffers[i] = std::exchange(other.m_pingpongBuffers[i], 0);
    }
}

PostProcessor& PostProcessor::operator=(PostProcessor&& other) noexcept
{
    if (this != &other)
    {
        destroyResources();
        if (m_fullscreenVao != 0)
            glDeleteVertexArrays(1, &m_fullscreenVao);

        m_width = std::exchange(other.m_width, 0);
        m_height = std::exchange(other.m_height, 0);
        m_bloomWidth = std::exchange(other.m_bloomWidth, 0);
        m_bloomHeight = std::exchange(other.m_bloomHeight, 0);
        m_hdrFbo = std::exchange(other.m_hdrFbo, 0);
        m_rboDepth = std::exchange(other.m_rboDepth, 0);
        m_displayFbo = std::exchange(other.m_displayFbo, 0);
        m_displayTexture = std::exchange(other.m_displayTexture, 0);
        m_fullscreenVao = std::exchange(other.m_fullscreenVao, 0);

        for (int i = 0; i < PyramidLevels; ++i) {
            m_pyramidFbo[i] = std::exchange(other.m_pyramidFbo[i], 0);
            m_pyramidTex[i] = std::exchange(other.m_pyramidTex[i], 0);
        }
        for (int i = 0; i < 2; ++i)
        {
            m_colorBuffers[i] = std::exchange(other.m_colorBuffers[i], 0);
            m_pingpongFbo[i] = std::exchange(other.m_pingpongFbo[i], 0);
            m_pingpongBuffers[i] = std::exchange(other.m_pingpongBuffers[i], 0);
        }
    }
    return *this;
}

void PostProcessor::resize(int width, int height)
{
    if (width <= 0 || height <= 0 || (width == m_width && height == m_height))
        return;

    m_width = width;
    m_height = height;
    m_bloomWidth = std::max(1, m_width / 4);
    m_bloomHeight = std::max(1, m_height / 4);
    destroyResources();
    createResources();
}

bool PostProcessor::validate(std::string* outReason) const
{
    if (m_width <= 0 || m_height <= 0 || m_hdrFbo == 0 || m_rboDepth == 0 ||
        m_colorBuffers[0] == 0 || m_colorBuffers[1] == 0 ||
        m_displayFbo == 0 || m_displayTexture == 0 || m_pingpongFbo[0] == 0 || m_pingpongFbo[1] == 0 || m_fullscreenVao == 0)
    {
        if (outReason)
            *outReason = "PostProcessor has invalid GL handles or dimensions";
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_hdrFbo);
    const GLenum hdrStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (hdrStatus != GL_FRAMEBUFFER_COMPLETE)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (outReason)
            *outReason = "HDR framebuffer incomplete (status=" + std::to_string(hdrStatus) + ")";
        return false;
    }

    for (int i = 0; i < 2; ++i)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pingpongFbo[i]);
        const GLenum pingStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (pingStatus != GL_FRAMEBUFFER_COMPLETE)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            if (outReason)
                *outReason = "Bloom ping-pong framebuffer incomplete (status=" + std::to_string(pingStatus) + ")";
            return false;
        }
    }

    for (int i = 0; i < PyramidLevels; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pyramidFbo[i]);
        if (!m_pyramidFbo[i] || !m_pyramidTex[i] || glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            if (outReason) *outReason = "Bloom pyramid framebuffer incomplete";
            return false;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_displayFbo);
    const bool displayOK = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!displayOK && outReason) *outReason = "FXAA display framebuffer incomplete";
    return displayOK;
}

void PostProcessor::createResources()
{
    glGenFramebuffers(1, &m_hdrFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_hdrFbo);

    glGenTextures(2, m_colorBuffers);
    for (unsigned int i = 0; i < 2; ++i)
    {
        glBindTexture(GL_TEXTURE_2D, m_colorBuffers[i]);
        glTexImage2D(
            GL_TEXTURE_2D, 0, GL_RGBA16F,
            m_width, m_height, 0,
            GL_RGBA, GL_FLOAT, nullptr
        );
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0 + i,
            GL_TEXTURE_2D,
            m_colorBuffers[i],
            0
        );
    }

    glGenRenderbuffers(1, &m_rboDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_rboDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, m_width, m_height);
    glFramebufferRenderbuffer(
        GL_FRAMEBUFFER,
        GL_DEPTH_STENCIL_ATTACHMENT,
        GL_RENDERBUFFER,
        m_rboDepth
    );

    const GLenum attachments[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, attachments);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        destroyResources();
        throw std::runtime_error("HDR framebuffer is not complete");
    }

    glGenFramebuffers(2, m_pingpongFbo);
    glGenTextures(2, m_pingpongBuffers);
    for (unsigned int i = 0; i < 2; ++i)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pingpongFbo[i]);
        glBindTexture(GL_TEXTURE_2D, m_pingpongBuffers[i]);
        glTexImage2D(
            GL_TEXTURE_2D, 0, GL_RGBA16F,
            m_bloomWidth, m_bloomHeight, 0,
            GL_RGBA, GL_FLOAT, nullptr
        );
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_2D,
            m_pingpongBuffers[i],
            0
        );

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            destroyResources();
            throw std::runtime_error("Bloom ping-pong framebuffer is not complete");
        }
    }

    glGenFramebuffers(PyramidLevels, m_pyramidFbo);
    glGenTextures(PyramidLevels, m_pyramidTex);
    for (int i = 0; i < PyramidLevels; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pyramidFbo[i]);
        glBindTexture(GL_TEXTURE_2D, m_pyramidTex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F,
                     std::max(1, m_width >> (i+1)), std::max(1, m_height >> (i+1)),
                     0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_pyramidTex[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            destroyResources();
            throw std::runtime_error("Bloom pyramid framebuffer incomplete");
        }
    }

    glGenFramebuffers(1, &m_displayFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_displayFbo);
    glGenTextures(1, &m_displayTexture);
    glBindTexture(GL_TEXTURE_2D, m_displayTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_width, m_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_displayTexture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        destroyResources();
        throw std::runtime_error("FXAA framebuffer incomplete");
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcessor::destroyResources()
{
    glDeleteFramebuffers(PyramidLevels, m_pyramidFbo);
    glDeleteTextures(PyramidLevels, m_pyramidTex);
    for (int i = 0; i < PyramidLevels; ++i) m_pyramidFbo[i] = m_pyramidTex[i] = 0;
    if (m_displayFbo) glDeleteFramebuffers(1, &m_displayFbo);
    if (m_displayTexture) glDeleteTextures(1, &m_displayTexture);
    m_displayFbo = m_displayTexture = 0;
    if (m_hdrFbo != 0)
        glDeleteFramebuffers(1, &m_hdrFbo);
    if (m_colorBuffers[0] != 0)
        glDeleteTextures(2, m_colorBuffers);
    if (m_rboDepth != 0)
        glDeleteRenderbuffers(1, &m_rboDepth);
    if (m_pingpongFbo[0] != 0)
        glDeleteFramebuffers(2, m_pingpongFbo);
    if (m_pingpongBuffers[0] != 0)
        glDeleteTextures(2, m_pingpongBuffers);

    m_hdrFbo = 0;
    m_colorBuffers[0] = 0;
    m_colorBuffers[1] = 0;
    m_rboDepth = 0;
    m_pingpongFbo[0] = 0;
    m_pingpongFbo[1] = 0;
    m_pingpongBuffers[0] = 0;
    m_pingpongBuffers[1] = 0;
}

void PostProcessor::beginScenePass() const
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_hdrFbo);
    glViewport(0, 0, m_width, m_height);
    glStencilMask(0xFF);
    glClearColor(0.035f, 0.045f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    glClearBufferfv(GL_COLOR, 1, black);
}

void PostProcessor::endScenePassAndRender(
    const RenderConfig& config,
    const Shader& blurShader,
    const Shader& postShader,
    const Shader& fxaaShader,
    GLuint shadowDepthTexture, GLuint aoTexture
) const
{
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(m_fullscreenVao);

    bool horizontal = true;
    bool firstIteration = true;
    constexpr int blurPasses = 10;

    const int levels = std::clamp(config.bloomLevels, 1, PyramidLevels);
    const bool pyramid = config.bloomPyramid && config.enableBloom && config.debugView == DebugViewMode::None;
    if (pyramid) {
        blurShader.use();
        blurShader.setInt("uImage", 0);
        blurShader.setInt("uFilter", 1);
        glActiveTexture(GL_TEXTURE0);
        glDisable(GL_BLEND);
        for (int i = 0; i < levels; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, m_pyramidFbo[i]);
            glViewport(0, 0, std::max(1, m_width >> (i+1)), std::max(1, m_height >> (i+1)));
            glBindTexture(GL_TEXTURE_2D, i == 0 ? m_colorBuffers[1] : m_pyramidTex[i-1]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        // Accumulate coarse halos into finer levels without sampling the destination.
        blurShader.setInt("uFilter", 2);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = levels-2; i >= 0; --i) {
            glBindFramebuffer(GL_FRAMEBUFFER, m_pyramidFbo[i]);
            glViewport(0, 0, std::max(1, m_width >> (i+1)), std::max(1, m_height >> (i+1)));
            glBindTexture(GL_TEXTURE_2D, m_pyramidTex[i+1]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    else if (config.enableBloom && config.debugView == DebugViewMode::None)
    {
        glViewport(0, 0, m_bloomWidth, m_bloomHeight);
        blurShader.use();
        blurShader.setInt("uImage", 0);
        blurShader.setInt("uFilter", 0);

        for (int i = 0; i < blurPasses; ++i)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, m_pingpongFbo[horizontal ? 1 : 0]);
            blurShader.setInt("uHorizontal", horizontal ? 1 : 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(
                GL_TEXTURE_2D,
                firstIteration ? m_colorBuffers[1] : m_pingpongBuffers[horizontal ? 0 : 1]
            );
            glDrawArrays(GL_TRIANGLES, 0, 3);
            horizontal = !horizontal;
            firstIteration = false;
        }
    }

    const bool useFXAA = config.enableFXAA && config.debugView == DebugViewMode::None;
    glBindFramebuffer(GL_FRAMEBUFFER, useFXAA ? m_displayFbo : 0);
    glViewport(0, 0, m_width, m_height);
    glClear(GL_COLOR_BUFFER_BIT);

    postShader.use();
    postShader.setInt("uSceneTexture", 0);
    postShader.setInt("uBloomTexture", 1);
    postShader.setInt("uBrightTexture", 2);
    postShader.setInt("uShadowMap", 3);
    postShader.setInt("uAOTexture", 4);
    postShader.setInt("uHasAOTexture", aoTexture ? 1 : 0);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, aoTexture);
    postShader.setFloat("uExposure", config.exposure);
    postShader.setInt("uEnableBloom", config.enableBloom ? 1 : 0);
    postShader.setFloat("uBloomStrength", config.bloomStrength);
    postShader.setInt("uBloomPyramid", pyramid ? 1 : 0);
    postShader.setFloat("uBloomNormalization", 1.0f / float(levels));
    postShader.setInt("uEnablePosterize", config.enablePosterize ? 1 : 0);
    postShader.setFloat("uPosterizeLevels", config.posterizeLevels);
    postShader.setInt("uDebugView", static_cast<int>(config.debugView));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_colorBuffers[0]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, pyramid ? m_pyramidTex[0] : m_pingpongBuffers[horizontal ? 0 : 1]);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_colorBuffers[1]);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, shadowDepthTexture);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    for (int unit = 2; unit >= 0; --unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (useFXAA) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        fxaaShader.use();
        fxaaShader.setInt("uDisplay", 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_displayTexture);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}
