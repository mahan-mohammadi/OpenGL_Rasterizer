#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <string>

class PointShadowMap
{
public:
    explicit PointShadowMap(unsigned int resolution = 512);
    ~PointShadowMap();

    PointShadowMap(const PointShadowMap&) = delete;
    PointShadowMap& operator=(const PointShadowMap&) = delete;
    PointShadowMap(PointShadowMap&& other) noexcept;
    PointShadowMap& operator=(PointShadowMap&& other) noexcept;

    void beginFace(std::size_t faceIndex) const;
    void end(int viewportWidth, int viewportHeight) const;

    GLuint cubemapTexture() const;
    unsigned int getResolution() const;
    bool validate(std::string* outReason = nullptr) const;

    static std::array<glm::mat4, 6> shadowTransforms(
        const glm::vec3& lightPos,
        float nearPlane,
        float farPlane
    );

private:
    GLuint framebuffer = 0;
    GLuint depthCubemapID = 0;
    unsigned int resolution = 0;
};
