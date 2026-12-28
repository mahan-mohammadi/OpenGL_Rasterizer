#pragma once

#include "GLResource.hpp"
#include <glm/glm.hpp>
#include <string>
#include <cstdint>

struct AdvancedSystemStats
{
    std::uint64_t clipmapVertices = 0;
    std::uint64_t oceanFftDispatches = 0;
    std::uint64_t cloudPixels = 0;
    std::uint64_t particleCount = 0;
    double cpuSubmitMs = 0.0;
    bool initialized = false;
};

// OpenGL 4.3 GPU workloads used by the advanced renderer. The screen-space
// effects operate on the HDR scene target; world simulation buffers are kept
// GPU-resident; procedural-world clipmap and ocean buffers are rendered directly.
class AdvancedSystems
{
public:
    AdvancedSystems(const std::string& assetDirectory, int width, int height);
    ~AdvancedSystems();
    AdvancedSystems(const AdvancedSystems&) = delete;
    AdvancedSystems& operator=(const AdvancedSystems&) = delete;

    bool valid() const { return m_valid; }
    const std::string& error() const { return m_error; }
    void resize(int width, int height);
    void execute(GLuint sceneFramebuffer, GLuint sceneColorTexture, GLuint sceneBrightTexture,
                 const glm::mat4& view, const glm::mat4& projection,
                 const glm::vec3& cameraPosition, float deltaSeconds,
                 const std::string& qualityPreset, bool drawProceduralWorld);
    const AdvancedSystemStats& stats() const { return m_stats; }

private:
    GLuint compileCompute(const std::string& path);
    GLuint compileGraphics(const std::string& vertexPath, const std::string& fragmentPath);
    void createResources();
    void destroyResources();
    void runWorldSimulation(const glm::vec3& cameraPosition, float dt, const std::string& qualityPreset);
    void drawWorldSurfaces(GLuint sceneFramebuffer, const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPosition);
    void runScreenEffects(GLuint sceneFramebuffer, GLuint sceneColorTexture, GLuint sceneBrightTexture,
                          const glm::mat4& view, const glm::mat4& projection,
                          const glm::vec3& cameraPosition, float dt,
                          const std::string& qualityPreset);

    std::string m_shaderDirectory;
    int m_width = 0, m_height = 0;
    int m_volumeWidth = 0, m_volumeHeight = 0;
    bool m_valid = false;
    std::string m_error;
    GLuint m_clipmapProgram = 0, m_oceanInitProgram = 0, m_oceanFftProgram = 0;
    GLuint m_clipmapDrawProgram = 0, m_oceanDrawProgram = 0;
    GLuint m_cloudProgram = 0, m_contactProgram = 0, m_motionProgram = 0;
    GLuint m_sssProgram = 0, m_particleComputeProgram = 0, m_particleDrawProgram = 0;
    ScopedBuffer m_clipmapBuffer, m_particleBuffer;
    ScopedFramebuffer m_copyFramebuffer;
    ScopedVertexArray m_particleVao, m_worldVao;
    ScopedTexture m_oceanA, m_oceanB, m_depthTexture, m_sceneCopy, m_effectOutput, m_cloudTexture, m_smokeTexture;
    int m_oceanResolution = 0;
    GLuint m_oceanFinalTexture = 0;
    int m_particleCapacity = 0;
    float m_particleTime = 0.0f;
    glm::mat4 m_previousViewProjection{1.0f};
    bool m_hasPreviousCamera = false;
    AdvancedSystemStats m_stats{};
};
