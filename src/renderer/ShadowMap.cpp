#include "ShadowMap.hpp"

#include <stdexcept>

ShadowMap::ShadowMap(unsigned int resolution)
    : resolution(resolution)
{
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &depthTextureID);

    glBindTexture(GL_TEXTURE_2D, depthTextureID);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_DEPTH_COMPONENT,
        static_cast<GLsizei>(resolution),
        static_cast<GLsizei>(resolution),
        0,
        GL_DEPTH_COMPONENT,
        GL_FLOAT,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

    const float borderColor[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_DEPTH_ATTACHMENT,
        GL_TEXTURE_2D,
        depthTextureID,
        0
    );

    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        throw std::runtime_error("Shadow-map framebuffer is incomplete");
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

ShadowMap::~ShadowMap()
{
    if (depthTextureID)
        glDeleteTextures(1, &depthTextureID);

    if (framebuffer)
        glDeleteFramebuffers(1, &framebuffer);
}

void ShadowMap::begin(const glm::mat4& lightSpaceMatrix)
{
    lightSpace = lightSpaceMatrix;

    glViewport(
        0,
        0,
        static_cast<GLsizei>(resolution),
        static_cast<GLsizei>(resolution)
    );

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void ShadowMap::end(int viewportWidth, int viewportHeight) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, viewportWidth, viewportHeight);
}

GLuint ShadowMap::depthTexture() const
{
    return depthTextureID;
}

const glm::mat4& ShadowMap::lightSpaceMatrix() const
{
    return lightSpace;
}
