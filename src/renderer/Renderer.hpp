#pragma once

#include "Camera.hpp"
#include "Frustum.hpp"
#include "GLResource.hpp"
#include "GpuProfiler.hpp"
#include "IBL.hpp"
#include "PointShadowMap.hpp"
#include "PostProcessor.hpp"
#include "RenderConfig.hpp"
#include "Scene.hpp"
#include "Shader.hpp"
#include "SSAO.hpp"
#include "ScreenReflections.hpp"
#include "ShadowMap.hpp"
#include "ThreadPool.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

class WorldShowcase;

struct RenderStats
{
    double cullAndPrepMs = 0.0;
    double shadowPassMs = 0.0;
    double scenePassMs = 0.0;
    double postPassMs = 0.0;
    std::size_t transmissionCopies = 0;
    std::size_t ssrCopies = 0;
    std::size_t ssrDraws = 0;
    std::size_t hizPasses = 0;
    bool dedicatedSSR = false;
    bool temporalSSR = false;
    bool ssrHistory = false;
    std::size_t probeFaces = 0;
    std::size_t probeDraws = 0;
    bool probeActive = false;
    std::size_t planarCaptures = 0;
    std::size_t planarDraws = 0;
    double totalCpuRenderMs = 0.0;
    double cpuFrameMs = 0.0;
    double gpuFrameMs = 0.0;
    GpuProfiler::Result gpuPasses;
    double fps = 0.0;
    std::size_t totalItems = 0;
    std::size_t visibleItems = 0;
    std::size_t opaqueItems = 0;
    std::size_t transparentItems = 0;
    std::size_t shadowItems = 0;
    std::uint64_t drawCalls = 0;
};

class Renderer
{
public:
    static constexpr std::size_t kMaxPointLights = 4;
    static constexpr float kPointShadowFarPlane = 30.0f;

    Renderer(
        int width,
        int height,
        const std::string& assetDirectory,
        const std::string& hdrEnvironmentPath = ""
    );

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void resize(int width, int height);
    void setThreadPool(ThreadPool* threadPool);
    void setWorldShowcase(WorldShowcase* world) { m_worldShowcase = world; }

    void render(
        const Scene& scene,
        const Camera& camera,
        const RenderConfig& config,
        int viewportWidth,
        int viewportHeight,
        double cpuUpdateMs = 0.0
    );

    bool validatePipeline(
        const RenderConfig& config,
        std::string* outReport = nullptr
    ) const;

    std::uint64_t shadowPassCount() const;
    const RenderStats& lastStats() const;

    static bool saveScreenshotPNG(const std::string& path, int width, int height);

private:
    void prepareCulledIndices(
        const Scene& scene,
        const Frustum& frustum,
        bool requireShadowCaster,
        std::vector<std::size_t>& outIndices
    );

    std::size_t renderDirectionalCascades(
        const Scene& scene,
        const std::array<glm::mat4, ShadowMap::kCascadeCount>& cascadeMatrices,
        int viewportWidth,
        int viewportHeight
    );

    std::size_t renderPointShadowPasses(
        const Scene& scene,
        int viewportWidth,
        int viewportHeight
    );

    void renderGeometryPass(
        const Scene& scene,
        const std::vector<std::size_t>& indices,
        const glm::mat4& view,
        const glm::mat4& projection,
        const std::array<glm::mat4, ShadowMap::kCascadeCount>& cascadeMatrices,
        const std::array<float, ShadowMap::kCascadeCount>& cascadeSplits,
        const RenderConfig& config,
        bool transparentPass,
        bool reflectionPass = false
    );

    void renderOutlinePass(
        const Scene& scene,
        const glm::mat4& view,
        const glm::mat4& projection,
        const RenderConfig& config
    );

    void configureLighting(
        const Scene& scene,
        const RenderConfig& config
    ) const;

    void captureProbe(const Scene& scene, const RenderConfig& config, int width, int height);
    void capturePlanar(const Scene& scene, const glm::mat4& view,
        const glm::mat4& projection, const RenderConfig& config, int width, int height);
    void captureOpticalBackground();
    static void applyMaterial(const Shader& shader, const MaterialParams& mat);
    static void drawItem(const RenderItem& item, const Shader& shader, bool bindTextures);

    Shader m_sceneShader;
    Shader m_depthShader;
    Shader m_pointDepthShader;
    Shader m_outlineShader;
    Shader m_blurShader;
    Shader m_postShader;
    Shader m_postFxShader;
    Shader m_fxaaShader;

    ShadowMap m_shadowMap;
    std::array<PointShadowMap, kMaxPointLights> m_pointShadowMaps;
    PostProcessor m_postProcessor;
    IBL m_ibl;
    SSAO m_ssao;
    ScreenReflections m_screenReflections;
    RenderConfig m_previousReflectionConfig;
    bool m_ssrWriting = false;
    bool m_ssaoActive = false;
    bool m_transmissionActive = false;
    bool m_probeActive = false, m_probeCapturing = false, m_probeValid = false;
    ScopedTexture m_probeRaw, m_probeFiltered;
    const Scene* m_probeScene = nullptr;
    std::uint64_t m_probeVersion = 0;
    int m_probeSize = 0;
    float m_probeIntensity = -1.0f;
    ReflectionProbe m_probe;
    std::vector<std::size_t> m_probeIndices;
    bool m_planarActive = false, m_planarCapturing = false;
    ScopedFramebuffer m_planarFbo;
    ScopedTexture m_planarColor;
    ScopedRenderbuffer m_planarDepth;
    int m_planarWidth = 0, m_planarHeight = 0;
    glm::mat4 m_planarVP{1.0f};
    std::vector<std::size_t> m_planarIndices;
    ScopedTexture m_transmissionColor, m_transmissionDepth;
    int m_transmissionWidth = 0, m_transmissionHeight = 0;

    ScopedQuery m_gpuQueries[3];
    GpuProfiler m_gpuProfiler;
    std::size_t m_queryWriteIndex = 0;
    std::uint64_t m_completedFrames = 0;
    bool m_gpuTimerSupported = false;
    double m_lastGpuFrameMs = 0.0;
    double m_smoothedFps = 0.0;
    double m_lastFrameTimeSec = 0.0;

    const Scene* m_lastScene = nullptr;
    std::uint64_t m_renderedShadowVersion = 0;
    glm::mat4 m_lastShadowCameraVP{0.0f};
    glm::mat4 m_prevCameraVP{1.0f};
    bool m_hasPrevCameraVP = false;
    float m_elapsedTimeSec = 0.0f;
    std::array<float, ShadowMap::kCascadeCount> m_cachedCascadeSplits{10.0f, 30.0f, 75.0f};
    std::array<glm::mat4, ShadowMap::kCascadeCount> m_cachedCascadeMatrices{
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)
    };
    std::uint64_t m_shadowPassCount = 0;

    std::array<std::uint64_t, kMaxPointLights> m_pointShadowVersion{};
    std::array<glm::vec3, kMaxPointLights> m_pointShadowLastPos{};
    std::array<bool, kMaxPointLights> m_pointShadowActive{};

    ThreadPool* m_threadPool = nullptr;
    WorldShowcase* m_worldShowcase = nullptr;
    std::vector<std::size_t> m_visibleIndices;
    std::vector<std::size_t> m_opaqueIndices;
    std::vector<std::size_t> m_transparentIndices;
    std::vector<std::size_t> m_reflectionIndices;
    std::vector<std::size_t> m_shadowIndices;
    std::vector<std::vector<std::size_t>> m_cullBuckets;
    std::vector<std::pair<float, std::size_t>> m_sortScratch;
    RenderStats m_stats{};
};
