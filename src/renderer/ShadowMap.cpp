#include "ShadowMap.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

ShadowMap::ShadowMap(unsigned int resolution)
    : resolution(std::max(1u, resolution))
{
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &depthTextureID);

    glBindTexture(GL_TEXTURE_2D_ARRAY, depthTextureID);
    glTexImage3D(
        GL_TEXTURE_2D_ARRAY,
        0,
        GL_DEPTH_COMPONENT24,
        static_cast<GLsizei>(this->resolution),
        static_cast<GLsizei>(this->resolution),
        static_cast<GLsizei>(kCascadeCount),
        0,
        GL_DEPTH_COMPONENT,
        GL_FLOAT,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

    const float borderColor[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTextureLayer(
        GL_FRAMEBUFFER,
        GL_DEPTH_ATTACHMENT,
        depthTextureID,
        0,
        0
    );

    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glDeleteTextures(1, &depthTextureID);
        glDeleteFramebuffers(1, &framebuffer);
        depthTextureID = 0;
        framebuffer = 0;
        throw std::runtime_error("Cascaded shadow-map framebuffer is incomplete");
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

ShadowMap::~ShadowMap()
{
    if (depthTextureID)
        glDeleteTextures(1, &depthTextureID);

    if (framebuffer)
        glDeleteFramebuffers(1, &framebuffer);
}

ShadowMap::ShadowMap(ShadowMap&& other) noexcept
    : framebuffer(std::exchange(other.framebuffer, 0)),
      depthTextureID(std::exchange(other.depthTextureID, 0)),
      resolution(std::exchange(other.resolution, 0)),
      cascadeLightSpaces(other.cascadeLightSpaces)
{
}

ShadowMap& ShadowMap::operator=(ShadowMap&& other) noexcept
{
    if (this != &other)
    {
        if (depthTextureID)
            glDeleteTextures(1, &depthTextureID);
        if (framebuffer)
            glDeleteFramebuffers(1, &framebuffer);

        framebuffer = std::exchange(other.framebuffer, 0);
        depthTextureID = std::exchange(other.depthTextureID, 0);
        resolution = std::exchange(other.resolution, 0);
        cascadeLightSpaces = other.cascadeLightSpaces;
    }
    return *this;
}

void ShadowMap::beginCascade(std::size_t cascadeIndex, const glm::mat4& lightSpaceMatrix)
{
    const std::size_t idx = std::min(cascadeIndex, kCascadeCount - 1);
    cascadeLightSpaces[idx] = lightSpaceMatrix;

    glViewport(
        0,
        0,
        static_cast<GLsizei>(resolution),
        static_cast<GLsizei>(resolution)
    );

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTextureLayer(
        GL_FRAMEBUFFER,
        GL_DEPTH_ATTACHMENT,
        depthTextureID,
        0,
        static_cast<GLint>(idx)
    );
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

unsigned int ShadowMap::getResolution() const
{
    return resolution;
}

bool ShadowMap::validate(std::string* outReason) const
{
    if (framebuffer == 0 || depthTextureID == 0 || resolution == 0)
    {
        if (outReason)
            *outReason = "ShadowMap has invalid GL handles or zero resolution";
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        if (outReason)
            *outReason = "ShadowMap framebuffer incomplete (status=" + std::to_string(status) + ")";
        return false;
    }

    return true;
}

const std::array<glm::mat4, ShadowMap::kCascadeCount>& ShadowMap::cascadeMatrices() const
{
    return cascadeLightSpaces;
}
