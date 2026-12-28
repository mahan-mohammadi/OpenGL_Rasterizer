#include "PointShadowMap.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>

PointShadowMap::PointShadowMap(unsigned int resolution)
    : resolution(std::max(1u, resolution))
{
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &depthCubemapID);

    glBindTexture(GL_TEXTURE_CUBE_MAP, depthCubemapID);
    for (unsigned int face = 0; face < 6; ++face)
    {
        glTexImage2D(
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + face,
            0,
            GL_DEPTH_COMPONENT24,
            static_cast<GLsizei>(this->resolution),
            static_cast<GLsizei>(this->resolution),
            0,
            GL_DEPTH_COMPONENT,
            GL_FLOAT,
            nullptr
        );
    }

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_DEPTH_ATTACHMENT,
        GL_TEXTURE_CUBE_MAP_POSITIVE_X,
        depthCubemapID,
        0
    );
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        glDeleteTextures(1, &depthCubemapID);
        glDeleteFramebuffers(1, &framebuffer);
        depthCubemapID = 0;
        framebuffer = 0;
        throw std::runtime_error("Point-light shadow cubemap framebuffer is incomplete");
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
}

PointShadowMap::~PointShadowMap()
{
    if (depthCubemapID)
        glDeleteTextures(1, &depthCubemapID);
    if (framebuffer)
        glDeleteFramebuffers(1, &framebuffer);
}

PointShadowMap::PointShadowMap(PointShadowMap&& other) noexcept
    : framebuffer(std::exchange(other.framebuffer, 0)),
      depthCubemapID(std::exchange(other.depthCubemapID, 0)),
      resolution(std::exchange(other.resolution, 0))
{
}

PointShadowMap& PointShadowMap::operator=(PointShadowMap&& other) noexcept
{
    if (this != &other)
    {
        if (depthCubemapID)
            glDeleteTextures(1, &depthCubemapID);
        if (framebuffer)
            glDeleteFramebuffers(1, &framebuffer);

        framebuffer = std::exchange(other.framebuffer, 0);
        depthCubemapID = std::exchange(other.depthCubemapID, 0);
        resolution = std::exchange(other.resolution, 0);
    }
    return *this;
}

void PointShadowMap::beginFace(std::size_t faceIndex) const
{
    const std::size_t idx = std::min<std::size_t>(faceIndex, 5);
    glViewport(0, 0, static_cast<GLsizei>(resolution), static_cast<GLsizei>(resolution));
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_DEPTH_ATTACHMENT,
        static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + idx),
        depthCubemapID,
        0
    );
    glClear(GL_DEPTH_BUFFER_BIT);
}

void PointShadowMap::end(int viewportWidth, int viewportHeight) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, viewportWidth, viewportHeight);
}

GLuint PointShadowMap::cubemapTexture() const
{
    return depthCubemapID;
}

unsigned int PointShadowMap::getResolution() const
{
    return resolution;
}

bool PointShadowMap::validate(std::string* outReason) const
{
    if (framebuffer == 0 || depthCubemapID == 0 || resolution == 0)
    {
        if (outReason)
            *outReason = "PointShadowMap has invalid GL handles or zero resolution";
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        if (outReason)
            *outReason = "PointShadowMap framebuffer incomplete (status=" + std::to_string(status) + ")";
        return false;
    }

    return true;
}

std::array<glm::mat4, 6> PointShadowMap::shadowTransforms(
    const glm::vec3& lightPos,
    float nearPlane,
    float farPlane
)
{
    const glm::mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, nearPlane, farPlane);
    return {
        proj * glm::lookAt(lightPos, lightPos + glm::vec3( 1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        proj * glm::lookAt(lightPos, lightPos + glm::vec3(-1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        proj * glm::lookAt(lightPos, lightPos + glm::vec3( 0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)),
        proj * glm::lookAt(lightPos, lightPos + glm::vec3( 0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)),
        proj * glm::lookAt(lightPos, lightPos + glm::vec3( 0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        proj * glm::lookAt(lightPos, lightPos + glm::vec3( 0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f))
    };
}
