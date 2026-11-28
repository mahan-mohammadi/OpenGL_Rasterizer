#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <string>

class ShadowMap
{
public:
    static constexpr std::size_t kCascadeCount = 3;

    explicit ShadowMap(unsigned int resolution = 2048);
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;
    ShadowMap(ShadowMap&& other) noexcept;
    ShadowMap& operator=(ShadowMap&& other) noexcept;

    void beginCascade(std::size_t cascadeIndex, const glm::mat4& lightSpaceMatrix);
    void end(int viewportWidth, int viewportHeight) const;

    GLuint depthTexture() const;
    unsigned int getResolution() const;
    bool validate(std::string* outReason = nullptr) const;
    const std::array<glm::mat4, kCascadeCount>& cascadeMatrices() const;

private:
    GLuint framebuffer = 0;
    GLuint depthTextureID = 0;
    unsigned int resolution = 0;
    std::array<glm::mat4, kCascadeCount> cascadeLightSpaces{
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)
    };
};
