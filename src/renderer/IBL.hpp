#pragma once

#include "Shader.hpp"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <string>

class IBL
{
public:
    explicit IBL(const std::string& shaderDirectory);
    ~IBL();

    IBL(const IBL&) = delete;
    IBL& operator=(const IBL&) = delete;
    IBL(IBL&& other) noexcept;
    IBL& operator=(IBL&& other) noexcept;

    bool validate(std::string* outReason = nullptr) const;

    void buildProcedural(
        const glm::vec3& sunDirection,
        const glm::vec3& sunColor,
        int viewportWidth,
        int viewportHeight
    );

    void buildFromEquirectangular(
        const std::string& hdrPath,
        int viewportWidth,
        int viewportHeight
    );

    bool prefilterProbe(GLuint source, GLuint target, int size) const;
    void bind(const Shader& sceneShader) const;
    void unbind() const;

    void renderSkybox(
        const glm::mat4& view,
        const glm::mat4& projection,
        float intensity,
        bool enableAtmosphere = false,
        const glm::vec3& sunDirection = glm::vec3(-0.3f, -1.0f, -0.2f),
        const glm::vec3& sunColor = glm::vec3(1.0f, 0.96f, 0.9f),
        float rayleighScale = 1.0f,
        float mieScale = 1.0f,
        bool enableClouds = false,
        float cloudCoverage = 0.5f,
        float cloudDensity = 0.65f,
        int cloudSteps = 24,
        float timeSec = 0.0f,
        float bloomThreshold = 1.0f
    ) const;

private:
    void createUnitCube();
    void destroyResources();
    void bakeIBLMaps(int viewportWidth, int viewportHeight);

    std::string m_shaderDir;
    Shader m_skyboxShader;

    GLuint m_cubeVAO = 0;
    GLuint m_cubeVBO = 0;
    GLuint m_fullscreenVAO = 0;

    GLuint m_envCubemap = 0;
    GLuint m_irradianceMap = 0;
    GLuint m_prefilterMap = 0;
    GLuint m_brdfLUT = 0;
};
