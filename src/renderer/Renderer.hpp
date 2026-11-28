#pragma once

#include "Camera.hpp"
#include "Frustum.hpp"
#include "GLResource.hpp"
#include "IBL.hpp"
#include "PostProcessor.hpp"
#include "RenderConfig.hpp"
#include "Scene.hpp"
#include "Shader.hpp"
#include "ShadowMap.hpp"
#include "ThreadPool.hpp"

#include <cstdint>
#include <string>
#include <vector>

struct RenderStats
{
    double cullAndPrepMs = 0.0;
    double shadowPassMs = 0.0;
    double scenePassMs = 0.0;
    double postPassMs = 0.0;
    double totalCpuRenderMs = 0.0;
    double cpuFrameMs = 0.0;
    double gpuFrameMs = 0.0;
    double fps = 0.0;
    std::size_t totalItems = 0;
    std::size_t visibleItems = 0;
    std::size_t shadowItems = 0;
    std::uint64_t drawCalls = 0;
};

class Renderer
{
public:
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

    std::size_t renderShadowPass(
        const Scene& scene,
        const glm::mat4& lightSpaceMatrix,
        int viewportWidth,
        int viewportHeight
    );

    void renderScenePass(
        const Scene& scene,
        const glm::mat4& view,
        const glm::mat4& projection,
        const glm::mat4& lightSpaceMatrix,
        const RenderConfig& config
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

    static void applyMaterial(const Shader& shader, const MaterialParams& mat);
    static void drawItem(const RenderItem& item, const Shader& shader, bool bindTextures);

    Shader m_sceneShader;
    Shader m_depthShader;
    Shader m_outlineShader;
    Shader m_blurShader;
    Shader m_postShader;

    ShadowMap m_shadowMap;
    PostProcessor m_postProcessor;
    IBL m_ibl;

    ScopedQuery m_gpuQueries[3];
    std::size_t m_queryWriteIndex = 0;
    std::uint64_t m_completedFrames = 0;
    bool m_gpuTimerSupported = false;
    double m_lastGpuFrameMs = 0.0;
    double m_smoothedFps = 0.0;
    double m_lastFrameTimeSec = 0.0;

    const Scene* m_lastScene = nullptr;
    std::uint64_t m_renderedShadowVersion = 0;
    std::uint64_t m_shadowPassCount = 0;

    ThreadPool* m_threadPool = nullptr;
    std::vector<std::size_t> m_visibleIndices;
    std::vector<std::size_t> m_shadowIndices;
    std::vector<std::vector<std::size_t>> m_cullBuckets;
    std::vector<std::pair<float, std::size_t>> m_sortScratch;
    RenderStats m_stats{};
};
