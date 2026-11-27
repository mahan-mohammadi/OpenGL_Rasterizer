#include "PostProcessor.hpp"
#include <stdexcept>

PostProcessor::PostProcessor(int width, int height)
    : m_width(width), m_height(height)
{
    glGenVertexArrays(1, &m_fullscreenVao);
    createResources();
}

PostProcessor::~PostProcessor()
{
    destroyResources();
    if (m_fullscreenVao != 0)
        glDeleteVertexArrays(1, &m_fullscreenVao);
}

void PostProcessor::resize(int width, int height)
{
    if (width <= 0 || height <= 0 || (width == m_width && height == m_height))
        return;

    m_width = width;
    m_height = height;
    destroyResources();
    createResources();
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
        GL_DEPTH_ATTACHMENT,
        GL_RENDERBUFFER,
        m_rboDepth
    );

    const GLenum attachments[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, attachments);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("HDR framebuffer is not complete");

    glGenFramebuffers(2, m_pingpongFbo);
    glGenTextures(2, m_pingpongBuffers);
    for (unsigned int i = 0; i < 2; ++i)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pingpongFbo[i]);
        glBindTexture(GL_TEXTURE_2D, m_pingpongBuffers[i]);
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
            GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_2D,
            m_pingpongBuffers[i],
            0
        );

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Bloom ping-pong framebuffer is not complete");
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcessor::destroyResources()
{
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
}

void PostProcessor::endScenePassAndRender(
    const RenderConfig& config,
    const Shader& blurShader,
    const Shader& postShader
) const
{
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(m_fullscreenVao);

    bool horizontal = true;
    bool firstIteration = true;
    constexpr int blurPasses = 10;

    if (config.enableBloom)
    {
        blurShader.use();
        blurShader.setInt("uImage", 0);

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

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);
    glClear(GL_COLOR_BUFFER_BIT);

    postShader.use();
    postShader.setInt("uSceneTexture", 0);
    postShader.setInt("uBloomTexture", 1);
    postShader.setFloat("uExposure", config.exposure);
    postShader.setInt("uEnableBloom", config.enableBloom ? 1 : 0);
    postShader.setFloat("uBloomStrength", config.bloomStrength);
    postShader.setInt("uEnablePosterize", config.enablePosterize ? 1 : 0);
    postShader.setFloat("uPosterizeLevels", config.posterizeLevels);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_colorBuffers[0]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_pingpongBuffers[horizontal ? 0 : 1]);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}
