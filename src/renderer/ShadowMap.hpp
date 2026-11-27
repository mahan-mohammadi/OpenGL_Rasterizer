#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

class ShadowMap
{
public:
    explicit ShadowMap(unsigned int resolution = 2048);
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    void begin(const glm::mat4& lightSpaceMatrix);
    void end(int viewportWidth, int viewportHeight) const;

    GLuint depthTexture() const;
    const glm::mat4& lightSpaceMatrix() const;

private:
    GLuint framebuffer = 0;
    GLuint depthTextureID = 0;
    unsigned int resolution = 0;
    glm::mat4 lightSpace = glm::mat4(1.0f);
};
