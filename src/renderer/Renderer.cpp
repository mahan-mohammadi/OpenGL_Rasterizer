#include "Renderer.hpp"
#include "world/WorldShowcase.hpp"

#include <glm/gtc/matrix_transform.hpp>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>

namespace
{
    bool mat4NearlyEqual(const glm::mat4& a, const glm::mat4& b, float eps = 1e-5f)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (std::abs(a[c][r] - b[c][r]) > eps)
                    return false;
        return true;
    }

    bool vec3NearlyEqual(const glm::vec3& a, const glm::vec3& b, float eps = 1e-5f)
    {
        return std::abs(a.x - b.x) <= eps &&
               std::abs(a.y - b.y) <= eps &&
               std::abs(a.z - b.z) <= eps;
    }
}

Renderer::Renderer(
    int width,
    int height,
    const std::string& assetDirectory,
    const std::string& hdrEnvironmentPath
)
    : m_sceneShader(assetDirectory + "/shaders/scene.vert", assetDirectory + "/shaders/scene.frag"),
      m_depthShader(assetDirectory + "/shaders/depth.vert", assetDirectory + "/shaders/depth.frag"),
      m_pointDepthShader(assetDirectory + "/shaders/point_depth.vert", assetDirectory + "/shaders/point_depth.frag"),
      m_outlineShader(assetDirectory + "/shaders/outline.vert", assetDirectory + "/shaders/outline.frag"),
      m_blurShader(assetDirectory + "/shaders/fullscreen.vert", assetDirectory + "/shaders/blur.frag"),
      m_postShader(assetDirectory + "/shaders/fullscreen.vert", assetDirectory + "/shaders/postprocess.frag"),
      m_postFxShader(assetDirectory + "/shaders/fullscreen.vert", assetDirectory + "/shaders/post_fx.frag"),
      m_fxaaShader(assetDirectory + "/shaders/fullscreen.vert", assetDirectory + "/shaders/fxaa.frag"),
      m_shadowMap(2048),
      m_pointShadowMaps{PointShadowMap(512), PointShadowMap(512), PointShadowMap(512), PointShadowMap(512)},
      m_postProcessor(width, height),
      m_ibl(assetDirectory + "/shaders/"),
      m_ssao(assetDirectory),
      m_screenReflections(assetDirectory)
{
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    GLint queryBits = 0;
    glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &queryBits);
    m_gpuTimerSupported = (queryBits > 0);
    if (m_gpuTimerSupported)
    {
        GLuint queries[3] = {0, 0, 0};
        glGenQueries(3, queries);
        for (int i = 0; i < 3; ++i)
            m_gpuQueries[i].reset(queries[i]);
    }

    if (!hdrEnvironmentPath.empty())
    {
        try
        {
            m_ibl.buildFromEquirectangular(hdrEnvironmentPath, std::max(1, width), std::max(1, height));
            return;
        }
        catch (const std::exception& e)
        {
            std::cerr << "[Warning] " << e.what()
                      << " — falling back to procedural HDR environment.\n";
        }
    }

    DirectionalLight defaultLight;
    defaultLight.direction = glm::normalize(glm::vec3(-0.56f, -0.56f, -0.61f));
    defaultLight.color = glm::vec3(1.0f, 0.95f, 0.87f);
    m_ibl.buildProcedural(defaultLight.direction, defaultLight.color, std::max(1, width), std::max(1, height));
}

void Renderer::resize(int width, int height)
{
    m_postProcessor.resize(width, height);
}

void Renderer::setThreadPool(ThreadPool* threadPool)
{
    m_threadPool = threadPool;
}

bool Renderer::validatePipeline(const RenderConfig& config, std::string* outReport) const
{
    std::string reason;

    if (!m_sceneShader.isValid() || !m_depthShader.isValid() || !m_pointDepthShader.isValid() ||
        !m_ssao.valid() || (config.enableDedicatedSSR && !m_screenReflections.valid()) || !m_outlineShader.isValid() || !m_blurShader.isValid() || !m_postShader.isValid() || !m_fxaaShader.isValid())
    {
        if (outReport)
            *outReport = "One or more renderer shader programs are invalid";
        return false;
    }

    if (!m_shadowMap.validate(&reason))
    {
        if (outReport)
            *outReport = reason;
        return false;
    }

    for (const PointShadowMap& ptShadow : m_pointShadowMaps)
    {
        if (!ptShadow.validate(&reason))
        {
            if (outReport)
                *outReport = reason;
            return false;
        }
    }

    if (!m_postProcessor.validate(&reason))
    {
        if (outReport)
            *outReport = reason;
        return false;
    }

    if (!m_ibl.validate(&reason))
    {
        if (outReport)
            *outReport = reason;
        return false;
    }

    if (!config.validate(&reason))
    {
        if (outReport)
            *outReport = reason;
        return false;
    }

    if (outReport)
        *outReport = "OK";
    return true;
}

void Renderer::render(
    const Scene& scene,
    const Camera& camera,
    const RenderConfig& config,
    int viewportWidth,
    int viewportHeight,
    double cpuUpdateMs
)
{
    if (viewportWidth <= 0 || viewportHeight <= 0)
        return;

    using Clock = std::chrono::steady_clock;
    const auto renderStart = Clock::now();
    const double nowSec = std::chrono::duration<double>(renderStart.time_since_epoch()).count();

    RenderConfig safeConfig = config;
    safeConfig.sanitize();

    if (m_lastFrameTimeSec > 0.0)
    {
        const double frameDelta = nowSec - m_lastFrameTimeSec;
        if (frameDelta > 1e-6)
        {
            const double instFps = 1.0 / frameDelta;
            m_smoothedFps = (m_smoothedFps <= 0.0) ? instFps : (0.9 * m_smoothedFps + 0.1 * instFps);
        }
    }
    m_lastFrameTimeSec = nowSec;

    m_stats = RenderStats{};
    m_stats.totalItems = scene.items().size();
    m_stats.fps = m_smoothedFps;

    m_postProcessor.resize(viewportWidth, viewportHeight);

    const std::size_t readIndex = (m_queryWriteIndex + 1) % 3;
    if (m_gpuTimerSupported && m_completedFrames >= 3 && m_gpuQueries[readIndex])
    {
        GLint available = GL_FALSE;
        glGetQueryObjectiv(m_gpuQueries[readIndex].get(), GL_QUERY_RESULT_AVAILABLE, &available);
        if (available == GL_TRUE)
        {
            GLuint64 elapsedNs = 0;
            glGetQueryObjectui64v(m_gpuQueries[readIndex].get(), GL_QUERY_RESULT, &elapsedNs);
            m_lastGpuFrameMs = static_cast<double>(elapsedNs) / 1e6;
        }
    }
    m_stats.gpuFrameMs = m_lastGpuFrameMs;

    const bool hasGpuQuery = m_gpuTimerSupported && static_cast<bool>(m_gpuQueries[m_queryWriteIndex]);
    if (hasGpuQuery)
        glBeginQuery(GL_TIME_ELAPSED, m_gpuQueries[m_queryWriteIndex].get());
    m_gpuProfiler.begin(safeConfig.profileGPU);
    m_stats.gpuPasses = m_gpuProfiler.result();

    const float aspect = static_cast<float>(viewportWidth) / static_cast<float>(viewportHeight);
    const float nearPlane = scene.suggestedNearPlane();
    const glm::mat4 projection = camera.getProjectionMatrix(aspect, nearPlane, scene.suggestedFarPlane());
    const glm::mat4 view = camera.getViewMatrix();
    const glm::mat4 cameraVP = projection * view;
    const glm::vec3 cameraPosition = glm::vec3(glm::inverse(view)[3]);

    const bool sceneOrVersionChanged =
        (m_lastScene != &scene || m_renderedShadowVersion != scene.shadowVersion());
    const bool cameraChanged = !mat4NearlyEqual(m_lastShadowCameraVP, cameraVP);

    if (sceneOrVersionChanged || cameraChanged)
    {
        scene.directionalLight().computeCascades(
            view,
            camera.getZoom(),
            aspect,
            nearPlane,
            m_shadowMap.getResolution(),
            m_cachedCascadeSplits,
            m_cachedCascadeMatrices
        );

        const auto shadowStart = Clock::now();
        m_stats.shadowItems += renderDirectionalCascades(
            scene, m_cachedCascadeMatrices, viewportWidth, viewportHeight
        );
        m_stats.shadowPassMs +=
            std::chrono::duration<double, std::milli>(Clock::now() - shadowStart).count();
        m_lastShadowCameraVP = cameraVP;
        ++m_shadowPassCount;
    }

    const auto pointShadowStart = Clock::now();
    const std::size_t pointShadowDraws = renderPointShadowPasses(scene, viewportWidth, viewportHeight);
    if (pointShadowDraws > 0)
    {
        m_stats.shadowItems += pointShadowDraws;
        m_stats.shadowPassMs +=
            std::chrono::duration<double, std::milli>(Clock::now() - pointShadowStart).count();
    }
    m_stats.drawCalls += m_stats.shadowItems;
    m_gpuProfiler.endPass(GpuProfiler::Shadows);

    if (m_lastScene != &scene) m_probeValid = false;
    m_lastScene = &scene;
    m_renderedShadowVersion = scene.shadowVersion();

    const Frustum cameraFrustum = Frustum::fromViewProjection(cameraVP);

    const auto cullStart = Clock::now();
    prepareCulledIndices(scene, cameraFrustum, false, m_visibleIndices);

    const auto& items = scene.items();
    m_opaqueIndices.clear();
    m_transparentIndices.clear();

    if (!m_visibleIndices.empty())
    {
        m_sortScratch.resize(m_visibleIndices.size());
        for (std::size_t i = 0; i < m_visibleIndices.size(); ++i)
        {
            const std::size_t idx = m_visibleIndices[i];
            const glm::vec3 delta = items[idx].worldBounds.center - cameraPosition;
            m_sortScratch[i] = {glm::dot(delta, delta), idx};
        }

        for (const auto& entry : m_sortScratch)
        {
            if (items[entry.second].material.isTransparent())
                m_transparentIndices.push_back(entry.second);
            else
                m_opaqueIndices.push_back(entry.second);
        }

        auto sortByDistance = [&](std::vector<std::size_t>& list, bool backToFront)
        {
            if (list.size() <= 1)
                return;
            m_sortScratch.resize(list.size());
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                const std::size_t idx = list[i];
                const glm::vec3 delta = items[idx].worldBounds.center - cameraPosition;
                m_sortScratch[i] = {glm::dot(delta, delta), idx};
            }
            std::sort(
                m_sortScratch.begin(),
                m_sortScratch.end(),
                [backToFront](const auto& a, const auto& b)
                {
                    if (a.first != b.first)
                        return backToFront ? (a.first > b.first) : (a.first < b.first);
                    return a.second < b.second;
                }
            );
            for (std::size_t i = 0; i < list.size(); ++i)
                list[i] = m_sortScratch[i].second;
        };

        // Opaque front-to-back (Early-Z), transparent back-to-front (painter's order).
        sortByDistance(m_opaqueIndices, false);
        sortByDistance(m_transparentIndices, true);
    }

    m_stats.cullAndPrepMs += std::chrono::duration<double, std::milli>(Clock::now() - cullStart).count();
    m_stats.opaqueItems = m_opaqueIndices.size();
    m_stats.transparentItems = m_transparentIndices.size();
    m_stats.visibleItems = m_visibleIndices.size();

    const auto sceneStart = Clock::now();
    m_ssaoActive = (safeConfig.enableSSAO || safeConfig.debugView == DebugViewMode::AmbientOcclusion)
        && !safeConfig.enableWireframe && (safeConfig.debugView == DebugViewMode::None || safeConfig.debugView == DebugViewMode::AmbientOcclusion);
    if (m_ssaoActive) {
        m_ssao.resize(std::max(1,(viewportWidth*safeConfig.ssaoPercent+99)/100),
                      std::max(1,(viewportHeight*safeConfig.ssaoPercent+99)/100));
        m_ssao.beginGeometry(view, projection);
        const Shader& shader = m_ssao.geometryShader();
        for (auto idx : m_opaqueIndices) {
            const auto& item = scene.items()[idx];
            shader.setMat4("uModel", item.transform);
            shader.setMat3("uNormalMatrix", item.normalMatrix);
            drawItem(item, shader, false);
        }
        m_ssao.evaluate(projection, safeConfig.ssaoRadius, safeConfig.ssaoStrength, safeConfig.ssaoSamples);
        m_stats.drawCalls += m_opaqueIndices.size() + 2;
    }
    m_gpuProfiler.endPass(GpuProfiler::SSAO);
    captureProbe(scene, safeConfig, viewportWidth, viewportHeight);
    m_gpuProfiler.endPass(GpuProfiler::Probes);
    capturePlanar(scene, view, projection, safeConfig, viewportWidth, viewportHeight);
    m_gpuProfiler.endPass(GpuProfiler::Planar);
    m_postProcessor.beginScenePass();
    const bool dedicatedSSR = safeConfig.enableDedicatedSSR && !safeConfig.enableWireframe &&
        !safeConfig.enableOutlines && safeConfig.shadingMode == ShadingMode::PBR &&
        safeConfig.debugView == DebugViewMode::None && !m_opaqueIndices.empty();
    m_ssrWriting = dedicatedSSR && m_screenReflections.beginGeometry(
        m_postProcessor.sceneFramebuffer(), m_postProcessor.width(), m_postProcessor.height());
    const bool dedicatedActive = m_ssrWriting;
    const auto& prevReflection = m_previousReflectionConfig;
    const bool reflectionSettingsChanged =
        prevReflection.ssrSteps != safeConfig.ssrSteps ||
        prevReflection.enablePlanar != safeConfig.enablePlanar ||
        prevReflection.planarPercent != safeConfig.planarPercent ||
        prevReflection.enableProbes != safeConfig.enableProbes ||
        prevReflection.probeSize != safeConfig.probeSize ||
        prevReflection.iblIntensity != safeConfig.iblIntensity ||
        prevReflection.enableSkybox != safeConfig.enableSkybox ||
        prevReflection.enableSSAO != safeConfig.enableSSAO ||
        prevReflection.ssaoPercent != safeConfig.ssaoPercent ||
        prevReflection.ssaoSamples != safeConfig.ssaoSamples ||
        prevReflection.ssaoRadius != safeConfig.ssaoRadius ||
        prevReflection.ssaoStrength != safeConfig.ssaoStrength ||
        prevReflection.enablePCSS != safeConfig.enablePCSS ||
        prevReflection.shadowLightAngle != safeConfig.shadowLightAngle;
    if (!dedicatedActive || sceneOrVersionChanged || reflectionSettingsChanged || !safeConfig.enableTemporalSSR)
        m_screenReflections.invalidateHistory();
    m_previousReflectionConfig = safeConfig;

    if (safeConfig.enableWireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    if (!m_opaqueIndices.empty())
    {
        renderGeometryPass(
            scene, m_opaqueIndices, view, projection,
            m_cachedCascadeMatrices, m_cachedCascadeSplits, safeConfig, false
        );
        m_stats.drawCalls += m_opaqueIndices.size();
    }

    if (m_ssrWriting) {
        m_screenReflections.endGeometry(m_postProcessor.sceneFramebuffer());
        m_ssrWriting = false;
    }
    if (safeConfig.enableWireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    if (safeConfig.enableOutlines && safeConfig.debugView == DebugViewMode::None && !m_opaqueIndices.empty())
    {
        renderOutlinePass(scene, view, projection, safeConfig);
        m_stats.drawCalls += m_opaqueIndices.size();
    }

    if (m_worldShowcase && m_worldShowcase->isInitialized())
    {
        const auto& dl = scene.directionalLight();
        m_worldShowcase->render(
            camera,
            view,
            projection,
            dl.direction,
            dl.color,
            dl.intensity,
            safeConfig,
            m_shadowMap.depthTexture(),
            m_cachedCascadeMatrices,
            m_cachedCascadeSplits
        );
        m_stats.drawCalls += 8;
    }

    if (safeConfig.enableSkybox && safeConfig.debugView == DebugViewMode::None)
    {
        const auto& dl = scene.directionalLight();
        m_ibl.renderSkybox(
            view, projection, safeConfig.iblIntensity,
            safeConfig.enableAtmosphere,
            dl.direction,
            dl.color,
            safeConfig.rayleighScale,
            safeConfig.mieScale,
            safeConfig.enableClouds,
            safeConfig.cloudCoverage,
            safeConfig.cloudDensity,
            safeConfig.cloudSteps,
            m_elapsedTimeSec,
            safeConfig.bloomThreshold
        );
        ++m_stats.drawCalls;
    }

    m_gpuProfiler.endPass(GpuProfiler::Opaque);
    // Re-shade only potentially glossy opaque items against the immutable
    // first-pass HDR snapshot. The original depth buffer rejects hidden surfaces.
    m_reflectionIndices.clear();
    if (dedicatedActive) {
        captureOpticalBackground();
        ++m_stats.ssrCopies;
        m_stats.hizPasses = m_screenReflections.evaluate(m_postProcessor.sceneFramebuffer(),
            m_transmissionColor.get(), m_transmissionDepth.get(), projection, view,
            safeConfig.ssrSteps, safeConfig.bloomThreshold, safeConfig.enableTemporalSSR);
        m_stats.dedicatedSSR = m_stats.hizPasses > 0;
        m_stats.temporalSSR = m_screenReflections.temporalActive();
        m_stats.ssrHistory = m_screenReflections.historyReused();
        if (m_stats.dedicatedSSR) m_stats.drawCalls += m_stats.hizPasses + 2 + (m_stats.temporalSSR ? 1 : 0);
    }
    if (!dedicatedActive && safeConfig.enableSSR && !safeConfig.enableWireframe &&
        safeConfig.shadingMode == ShadingMode::PBR && safeConfig.debugView == DebugViewMode::None)
    {
        for (auto idx : m_opaqueIndices)
            if (!(m_planarActive && items[idx].material.planarReflection) &&
                (items[idx].material.roughness < 0.65f || items[idx].model))
                m_reflectionIndices.push_back(idx);
        if (!m_reflectionIndices.empty())
        {
            captureOpticalBackground();
            ++m_stats.ssrCopies;
            renderGeometryPass(scene, m_reflectionIndices, view, projection,
                m_cachedCascadeMatrices, m_cachedCascadeSplits, safeConfig, false, true);
            m_stats.ssrDraws = m_reflectionIndices.size();
            m_stats.drawCalls += m_stats.ssrDraws;
        }
    }

    m_gpuProfiler.endPass(GpuProfiler::SSR);
    m_transmissionActive = safeConfig.enableTransmission && !safeConfig.enableWireframe &&
        safeConfig.shadingMode == ShadingMode::PBR && safeConfig.debugView == DebugViewMode::None &&
        std::any_of(m_transparentIndices.begin(), m_transparentIndices.end(), [&](std::size_t i) {
            return items[i].material.isTransmissive();
        });
    if (m_transmissionActive)
    {
        captureOpticalBackground();
        ++m_stats.transmissionCopies;
    }

    if (!m_transparentIndices.empty())
    {
        if (safeConfig.enableWireframe)
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

        renderGeometryPass(
            scene, m_transparentIndices, view, projection,
            m_cachedCascadeMatrices, m_cachedCascadeSplits, safeConfig, true
        );
        m_stats.drawCalls += m_transparentIndices.size();

        if (safeConfig.enableWireframe)
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }

    m_stats.scenePassMs = std::chrono::duration<double, std::milli>(Clock::now() - sceneStart).count();

    m_gpuProfiler.endPass(GpuProfiler::Transparency);
    const auto postStart = Clock::now();
    // Compute screen-space sun position for crepuscular god rays.
    glm::vec2 sunScreenUV(0.5f, 0.5f);
    float sunVisible = 0.0f;
    {
        const glm::vec3 sunDir = -glm::normalize(scene.directionalLight().direction);
        const glm::vec3 sunWorld = camera.getPosition() + sunDir * 500.0f;
        const glm::vec4 sunClip = projection * view * glm::vec4(sunWorld, 1.0f);
        if (sunClip.w > 0.0f)
        {
            const glm::vec3 sunNDC = glm::vec3(sunClip) / sunClip.w;
            sunScreenUV = glm::vec2(sunNDC.x, sunNDC.y) * 0.5f + 0.5f;
            const float dx = std::max(0.0f, std::abs(sunScreenUV.x - 0.5f) - 0.5f);
            const float dy = std::max(0.0f, std::abs(sunScreenUV.y - 0.5f) - 0.5f);
            const float edgeFade = 1.0f - std::clamp(std::sqrt(dx * dx + dy * dy) * 1.8f, 0.0f, 1.0f);
            const float forwardFade = std::clamp(glm::dot(camera.getFront(), sunDir) * 2.0f + 0.2f, 0.0f, 1.0f);
            sunVisible = edgeFade * forwardFade;
        }
    }
    // Compute camera velocity screen-space direction for motion bloom.
    glm::vec2 motionDir(0.0f, 0.0f);
    const glm::mat4 curVP = projection * view;
    if (m_hasPrevCameraVP)
    {
        const glm::vec3 focusPt = camera.getPosition() + camera.getFront() * 10.0f;
        const glm::vec4 cCur = curVP * glm::vec4(focusPt, 1.0f);
        const glm::vec4 cPrev = m_prevCameraVP * glm::vec4(focusPt, 1.0f);
        if (cCur.w > 0.0f && cPrev.w > 0.0f)
        {
            const glm::vec2 ndcCur(cCur.x / cCur.w, cCur.y / cCur.w);
            const glm::vec2 ndcPrev(cPrev.x / cPrev.w, cPrev.y / cPrev.w);
            motionDir = (ndcCur - ndcPrev) * 0.5f;
        }
    }
    m_prevCameraVP = curVP;
    m_hasPrevCameraVP = true;
    m_elapsedTimeSec += 1.0f / 60.0f;

    m_postProcessor.endScenePassAndRender(
        safeConfig,
        m_blurShader,
        m_postShader,
        m_fxaaShader,
        m_shadowMap.depthTexture(),
        m_ssaoActive ? m_ssao.texture() : 0,
        &m_postFxShader,
        sunScreenUV,
        sunVisible,
        motionDir
    );
    if (safeConfig.enableBloom && safeConfig.debugView == DebugViewMode::None)
        m_stats.drawCalls += safeConfig.bloomPyramid ? 2 * safeConfig.bloomLevels - 1 : 10;
    ++m_stats.drawCalls; // fullscreen post-process pass
    if (safeConfig.enableFXAA && safeConfig.debugView == DebugViewMode::None)
        ++m_stats.drawCalls;
    m_stats.postPassMs = std::chrono::duration<double, std::milli>(Clock::now() - postStart).count();
    m_gpuProfiler.endPass(GpuProfiler::Post);

    if (hasGpuQuery)
    {
        glEndQuery(GL_TIME_ELAPSED);
        m_queryWriteIndex = (m_queryWriteIndex + 1) % 3;
        ++m_completedFrames;
    }

    m_stats.totalCpuRenderMs = std::chrono::duration<double, std::milli>(Clock::now() - renderStart).count();
    m_stats.cpuFrameMs = cpuUpdateMs + m_stats.totalCpuRenderMs;
}

std::uint64_t Renderer::shadowPassCount() const
{
    return m_shadowPassCount;
}

const RenderStats& Renderer::lastStats() const
{
    return m_stats;
}

void Renderer::prepareCulledIndices(
    const Scene& scene,
    const Frustum& frustum,
    bool requireShadowCaster,
    std::vector<std::size_t>& outIndices
)
{
    const auto& items = scene.items();
    outIndices.clear();

    if (items.empty())
        return;

    constexpr std::size_t minParallelItems = 512;

    if (!m_threadPool || m_threadPool->threadCount() <= 1 || items.size() < minParallelItems)
    {
        outIndices.reserve(items.size());
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            if (requireShadowCaster && (!items[i].castsShadow || items[i].material.isTransparent()))
                continue;
            if (frustum.intersectsSphere(items[i].worldBounds))
                outIndices.push_back(i);
        }
        return;
    }

    const std::size_t numThreads = m_threadPool->threadCount();
    if (m_cullBuckets.size() < numThreads)
        m_cullBuckets.resize(numThreads);

    for (std::size_t t = 0; t < numThreads; ++t)
        m_cullBuckets[t].clear();

    m_threadPool->parallelFor(
        items.size(),
        minParallelItems,
        [&](std::size_t begin, std::size_t end, std::size_t threadIdx)
        {
            auto& bucket = m_cullBuckets[threadIdx];
            for (std::size_t i = begin; i < end; ++i)
            {
                if (requireShadowCaster && (!items[i].castsShadow || items[i].material.isTransparent()))
                    continue;
                if (frustum.intersectsSphere(items[i].worldBounds))
                    bucket.push_back(i);
            }
        }
    );

    std::size_t totalVisible = 0;
    for (std::size_t t = 0; t < numThreads; ++t)
        totalVisible += m_cullBuckets[t].size();

    outIndices.reserve(totalVisible);
    for (std::size_t t = 0; t < numThreads; ++t)
    {
        outIndices.insert(
            outIndices.end(),
            m_cullBuckets[t].begin(),
            m_cullBuckets[t].end()
        );
    }
}

std::size_t Renderer::renderDirectionalCascades(
    const Scene& scene,
    const std::array<glm::mat4, ShadowMap::kCascadeCount>& cascadeMatrices,
    int viewportWidth,
    int viewportHeight
)
{
    std::size_t totalDraws = 0;
    const auto& items = scene.items();

    glEnable(GL_DEPTH_TEST);
    glCullFace(GL_FRONT);
    m_depthShader.use();

    for (std::size_t c = 0; c < ShadowMap::kCascadeCount; ++c)
    {
        const Frustum cascadeFrustum = Frustum::fromViewProjection(cascadeMatrices[c]);
        prepareCulledIndices(scene, cascadeFrustum, true, m_shadowIndices);

        m_shadowMap.beginCascade(c, cascadeMatrices[c]);
        m_depthShader.setMat4("uLightSpace", cascadeMatrices[c]);

        for (std::size_t idx : m_shadowIndices)
        {
            const RenderItem& item = items[idx];
            m_depthShader.setMat4("uModel", item.transform);
            drawItem(item, m_depthShader, false);
        }

        totalDraws += m_shadowIndices.size();
    }

    m_shadowMap.end(viewportWidth, viewportHeight);
    glCullFace(GL_BACK);
    return totalDraws;
}

std::size_t Renderer::renderPointShadowPasses(
    const Scene& scene,
    int viewportWidth,
    int viewportHeight
)
{
    const auto& lights = scene.pointLights();
    const std::size_t count = std::min(lights.size(), kMaxPointLights);
    const auto& items = scene.items();
    std::size_t totalDraws = 0;

    for (std::size_t i = 0; i < count; ++i)
    {
        const PointLight& light = lights[i];
        const bool active = light.castsShadow && light.intensity > 0.0f;
        if (!active)
        {
            m_pointShadowActive[i] = false;
            continue;
        }

        const bool dirty =
            (m_lastScene != &scene) ||
            (!m_pointShadowActive[i]) ||
            (m_pointShadowVersion[i] != scene.shadowVersion()) ||
            (!vec3NearlyEqual(m_pointShadowLastPos[i], light.position));

        if (!dirty)
            continue;

        if (totalDraws == 0)
        {
            glEnable(GL_DEPTH_TEST);
            glCullFace(GL_FRONT);
            m_pointDepthShader.use();
            m_pointDepthShader.setFloat("uFarPlane", kPointShadowFarPlane);
        }

        m_pointDepthShader.setVec3("uLightPos", light.position);
        const auto transforms = PointShadowMap::shadowTransforms(
            light.position, 0.2f, kPointShadowFarPlane
        );

        for (std::size_t face = 0; face < 6; ++face)
        {
            const Frustum faceFrustum = Frustum::fromViewProjection(transforms[face]);
            prepareCulledIndices(scene, faceFrustum, true, m_shadowIndices);

            m_pointShadowMaps[i].beginFace(face);
            m_pointDepthShader.setMat4("uLightSpace", transforms[face]);

            for (std::size_t idx : m_shadowIndices)
            {
                const RenderItem& item = items[idx];
                m_pointDepthShader.setMat4("uModel", item.transform);
                drawItem(item, m_pointDepthShader, false);
            }
            totalDraws += m_shadowIndices.size();
        }

        m_pointShadowMaps[i].end(viewportWidth, viewportHeight);
        m_pointShadowVersion[i] = scene.shadowVersion();
        m_pointShadowLastPos[i] = light.position;
        m_pointShadowActive[i] = true;
    }

    for (std::size_t i = count; i < kMaxPointLights; ++i)
        m_pointShadowActive[i] = false;

    if (totalDraws > 0)
        glCullFace(GL_BACK);

    return totalDraws;
}

void Renderer::captureOpticalBackground()
{
    const int w = m_postProcessor.width(), h = m_postProcessor.height();
    glActiveTexture(GL_TEXTURE0);
    if (!m_transmissionColor) glGenTextures(1, m_transmissionColor.ptr());
    if (!m_transmissionDepth) glGenTextures(1, m_transmissionDepth.ptr());
    if (w != m_transmissionWidth || h != m_transmissionHeight)
    {
        glBindTexture(GL_TEXTURE_2D, m_transmissionColor.get());
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, m_transmissionDepth.get());
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_transmissionWidth = w;
        m_transmissionHeight = h;
    }
    // The HDR framebuffer remains bound; copy to separate textures to avoid feedback.
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindTexture(GL_TEXTURE_2D, m_transmissionColor.get());
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, m_transmissionDepth.get());
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Renderer::captureProbe(const Scene& scene, const RenderConfig& config, int width, int height)
{
    m_probeActive = false;
    // A GLSL 3.3 fragment stage guarantees only 16 texture units. Share the
    // fourth point shadow cubemap slot only when that light has no shadow.
    if (!config.enableProbes || config.enableWireframe || config.shadingMode != ShadingMode::PBR ||
        config.debugView != DebugViewMode::None || !scene.reflectionProbe() ||
        (scene.pointLights().size() >= 4 && scene.pointLights()[3].castsShadow)) return;
    const int size = config.probeSize;
    if (m_probeValid && m_probeScene == &scene && m_probeVersion == scene.shadowVersion() &&
        m_probeSize == size && m_probeIntensity == config.iblIntensity) {
        m_stats.probeActive = m_probeActive = true;
        return;
    }
    m_probeValid = false;
    m_probe = *scene.reflectionProbe();
    if (!m_probeRaw) glGenTextures(1, m_probeRaw.ptr());
    if (!m_probeFiltered) glGenTextures(1, m_probeFiltered.ptr());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_probeRaw.get());
    for (int face = 0; face < 6; ++face)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA16F,
                     size, size, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    ScopedFramebuffer fbo; ScopedRenderbuffer depth;
    glGenFramebuffers(1, fbo.ptr()); glGenRenderbuffers(1, depth.ptr());
    glBindFramebuffer(GL_FRAMEBUFFER, fbo.get());
    glBindRenderbuffer(GL_RENDERBUFFER, depth.get());
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size, size);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth.get());
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    const std::array<glm::vec3,6> dirs{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
    const std::array<glm::vec3,6> ups{{{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}}};
    const glm::mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, scene.suggestedNearPlane(), scene.suggestedFarPlane());
    RenderConfig capture = config; capture.enableOutlines = false;
    m_probeCapturing = true;
    m_planarActive = false; // previous frame's planar texture must not enter the capture
    glViewport(0,0,size,size);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
    glDisable(GL_BLEND); glDisable(GL_STENCIL_TEST);
    bool ok = true;
    for (int face=0; face<6; ++face) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, m_probeRaw.get(), 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { ok = false; break; }
        const glm::mat4 v = glm::lookAt(m_probe.center, m_probe.center + dirs[face], ups[face]);
        prepareCulledIndices(scene, Frustum::fromViewProjection(proj*v), false, m_probeIndices);
        const auto& items = scene.items();
        m_probeIndices.erase(std::remove_if(m_probeIndices.begin(), m_probeIndices.end(), [&](std::size_t i) {
            const auto& item = items[i];
            return !item.isStatic || item.excludeFromProbe || item.material.isTransparent();
        }), m_probeIndices.end());
        glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        renderGeometryPass(scene, m_probeIndices, v, proj, m_cachedCascadeMatrices, m_cachedCascadeSplits, capture, false);
        // Include environment even when the main skybox is hidden: it is radiance, not UI.
        m_ibl.renderSkybox(v, proj, config.iblIntensity);
        ++m_stats.probeFaces;
        m_stats.probeDraws += m_probeIndices.size() + 1;
    }
    m_probeCapturing = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (ok) {
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_CUBE_MAP, m_probeRaw.get());
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP); glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        ok = m_ibl.prefilterProbe(m_probeRaw.get(), m_probeFiltered.get(), size);
        if (ok) m_stats.probeDraws += 30;
    }
    glViewport(0,0,width,height);
    m_stats.drawCalls += m_stats.probeDraws;
    if (ok) {
        m_probeScene = &scene; m_probeVersion = scene.shadowVersion();
        m_probeSize = size; m_probeIntensity = config.iblIntensity;
        m_probeValid = m_probeActive = m_stats.probeActive = true;
    }
}

void Renderer::capturePlanar(const Scene& scene, const glm::mat4& view,
    const glm::mat4& projection, const RenderConfig& config, int width, int height)
{
    m_planarActive = false;
    if (!config.enablePlanar || config.enableWireframe || config.shadingMode != ShadingMode::PBR ||
        config.debugView != DebugViewMode::None || glm::inverse(view)[3].y <= 0.01f)
        return;
    const auto& items = scene.items();
    if (std::none_of(m_opaqueIndices.begin(), m_opaqueIndices.end(), [&](std::size_t i) {
        return items[i].material.planarReflection; })) return;

    const int w = std::max(1, width * config.planarPercent / 100);
    const int h = std::max(1, height * config.planarPercent / 100);
    if (!m_planarFbo || w != m_planarWidth || h != m_planarHeight)
    {
        if (!m_planarFbo) {
            glGenFramebuffers(1, m_planarFbo.ptr());
            glGenTextures(1, m_planarColor.ptr());
            glGenRenderbuffers(1, m_planarDepth.ptr());
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_planarColor.get());
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, m_planarDepth.get());
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, m_planarFbo.get());
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_planarColor.get(), 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_planarDepth.get());
        glDrawBuffer(GL_COLOR_ATTACHMENT0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return; // retain IBL/SSR fallback; retry allocation next frame
        }
        m_planarWidth = w; m_planarHeight = h;
    }

    // Reflect world coordinates across y=0. The negative determinant reverses winding.
    glm::mat4 mirror(1.0f); mirror[1][1] = -1.0f;
    const glm::mat4 reflectedView = view * mirror;
    m_planarVP = projection * reflectedView;
    prepareCulledIndices(scene, Frustum::fromViewProjection(m_planarVP), false, m_planarIndices);
    m_planarIndices.erase(std::remove_if(m_planarIndices.begin(), m_planarIndices.end(), [&](std::size_t i) {
        return items[i].material.planarReflection || items[i].material.isTransparent();
    }), m_planarIndices.end());

    glBindFramebuffer(GL_FRAMEBUFFER, m_planarFbo.get());
    glViewport(0, 0, w, h);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
    glDisable(GL_BLEND); glDisable(GL_STENCIL_TEST);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CW);
    glClearColor(0.035f, 0.045f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    RenderConfig capture = config; capture.enableOutlines = false;
    m_planarCapturing = true;
    glEnable(GL_CLIP_DISTANCE0);
    renderGeometryPass(scene, m_planarIndices, reflectedView, projection,
        m_cachedCascadeMatrices, m_cachedCascadeSplits, capture, false);
    glDisable(GL_CLIP_DISTANCE0);
    if (config.enableSkybox) m_ibl.renderSkybox(reflectedView, projection, config.iblIntensity);
    m_planarCapturing = false;
    glFrontFace(GL_CCW);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_planarColor.get());
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    glViewport(0, 0, width, height);
    m_planarActive = true;
    ++m_stats.planarCaptures;
    m_stats.planarDraws = m_planarIndices.size() + (config.enableSkybox ? 1 : 0);
    m_stats.drawCalls += m_stats.planarDraws;
}

void Renderer::renderGeometryPass(
    const Scene& scene,
    const std::vector<std::size_t>& indices,
    const glm::mat4& view,
    const glm::mat4& projection,
    const std::array<glm::mat4, ShadowMap::kCascadeCount>& cascadeMatrices,
    const std::array<float, ShadowMap::kCascadeCount>& cascadeSplits,
    const RenderConfig& config,
    bool transparentPass,
    bool reflectionPass
)
{
    const glm::vec3 cameraPosition = glm::vec3(glm::inverse(view)[3]);
    const auto& items = scene.items();

    m_sceneShader.use();
    m_sceneShader.setMat4("uView", view);
    m_sceneShader.setMat4("uProjection", projection);
    m_sceneShader.setVec3("viewPos", cameraPosition);
    m_sceneShader.setInt("uDebugView", static_cast<int>(config.debugView));
    configureLighting(scene, config);

    static const std::array<std::string, ShadowMap::kCascadeCount> cascadeMatrixNames = {{
        "uCascadeLightSpaces[0]",
        "uCascadeLightSpaces[1]",
        "uCascadeLightSpaces[2]"
    }};
    static const std::array<std::string, ShadowMap::kCascadeCount> cascadeSplitNames = {{
        "uCascadeSplits[0]",
        "uCascadeSplits[1]",
        "uCascadeSplits[2]"
    }};

    for (std::size_t c = 0; c < ShadowMap::kCascadeCount; ++c)
    {
        m_sceneShader.setMat4(cascadeMatrixNames[c], cascadeMatrices[c]);
        m_sceneShader.setFloat(cascadeSplitNames[c], cascadeSplits[c]);
    }

    m_sceneShader.setInt("uAlbedoMap", 0);
    m_sceneShader.setInt("uNormalMap", 1);
    m_sceneShader.setInt("uMetallicRoughnessMap", 2);
    m_sceneShader.setInt("uAOMap", 3);
    m_sceneShader.setInt("uEmissiveMap", 8);

    m_sceneShader.setInt("shadowMap", 4);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_shadowMap.depthTexture());

    static const std::array<std::string, kMaxPointLights> pointShadowNames = {{
        "uPointShadowMap0",
        "uPointShadowMap1",
        "uPointShadowMap2",
        "uPointShadowMap3"
    }};
    m_sceneShader.setFloat("uPointShadowFarPlane", kPointShadowFarPlane);
    for (std::size_t i = 0; i < kMaxPointLights; ++i)
    {
        const int unit = static_cast<int>(9 + i);
        m_sceneShader.setInt(pointShadowNames[i], unit);
        glActiveTexture(GL_TEXTURE9 + static_cast<GLenum>(i));
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_pointShadowMaps[i].cubemapTexture());
    }

    m_ibl.bind(m_sceneShader);
    const bool useProbe = m_probeActive && !m_probeCapturing;
    m_sceneShader.setInt("uUseProbe", useProbe ? 1 : 0);
    m_sceneShader.setInt("uProbeCapture", m_probeCapturing ? 1 : 0);
    if (useProbe) {
        m_sceneShader.setVec3("uProbeCenter", m_probe.center);
        m_sceneShader.setVec3("uProbeMin", m_probe.boxMin);
        m_sceneShader.setVec3("uProbeMax", m_probe.boxMax);
        m_sceneShader.setFloat("uProbeBlend", m_probe.blendDistance);
        glActiveTexture(GL_TEXTURE12);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_probeFiltered.get());
    }
    m_sceneShader.setInt("uTransmissionColor", 14);
    m_sceneShader.setInt("uTransmissionDepth", 15);
    m_sceneShader.setInt("uUseTransmission", transparentPass && m_transmissionActive ? 1 : 0);
    m_sceneShader.setMat4("uTransmissionVP", projection * view);
    m_sceneShader.setInt("uUseSSR", reflectionPass ? 1 : 0);
    m_sceneShader.setInt("uDedicatedSSR", m_ssrWriting ? 1 : 0);
    m_sceneShader.setInt("uSSRSteps", config.ssrSteps);
    const bool planarPass = m_planarActive && !m_planarCapturing && !transparentPass && !reflectionPass;
    m_sceneShader.setInt("uCaptureClip", m_planarCapturing ? 1 : 0);
    m_sceneShader.setMat4("uPlanarVP", m_planarVP);
    m_sceneShader.setFloat("uPlanarMaxLod", std::floor(std::log2(float(std::max(1, std::max(m_planarWidth, m_planarHeight))))));
    glActiveTexture(GL_TEXTURE14);
    glBindTexture(GL_TEXTURE_2D, planarPass ? m_planarColor.get() :
        ((reflectionPass || (transparentPass && m_transmissionActive)) ? m_transmissionColor.get() : 0));
    glActiveTexture(GL_TEXTURE15);
    glBindTexture(GL_TEXTURE_2D, (reflectionPass || (transparentPass && m_transmissionActive)) ? m_transmissionDepth.get() : 0);
    m_sceneShader.setInt("uScreenAO", 13);
    m_sceneShader.setInt("uUseScreenAO", m_ssaoActive && !transparentPass && !m_planarCapturing && !m_probeCapturing ? 1 : 0);
    m_sceneShader.setFloat("uViewportWidth", float(m_postProcessor.width()));
    m_sceneShader.setFloat("uViewportHeight", float(m_postProcessor.height()));
    glActiveTexture(GL_TEXTURE13);
    glBindTexture(GL_TEXTURE_2D, m_ssaoActive ? m_ssao.texture() : 0);
    glActiveTexture(GL_TEXTURE0);

    if (reflectionPass)
    {
        glDisable(GL_BLEND);
        glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
    }
    else if (transparentPass)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    else
    {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);

        if (config.enableOutlines && config.debugView == DebugViewMode::None)
        {
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(GL_ALWAYS, 1, 0xFF);
            glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
            glStencilMask(0xFF);
        }
    }

    for (std::size_t idx : indices)
    {
        const RenderItem& item = items[idx];
        // The approximation evaluates only the entry surface of closed glass.
        const bool twoSided = item.material.doubleSided &&
            !(m_transmissionActive && item.material.isTransmissive());
        if (twoSided) glDisable(GL_CULL_FACE);

        m_sceneShader.setInt("uUsePlanar", planarPass && item.material.planarReflection ? 1 : 0);
        applyMaterial(m_sceneShader, item.material);
        m_sceneShader.setMat4("uModel", item.transform);
        m_sceneShader.setMat3("uNormalMatrix", item.normalMatrix);
        drawItem(item, m_sceneShader, true);

        if (twoSided) glEnable(GL_CULL_FACE);
    }

    if (transparentPass)
    {
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
    }

    if (reflectionPass)
    {
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
    }

    glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE13);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_ibl.unbind();
    for (std::size_t i = 0; i < kMaxPointLights; ++i)
    {
        glActiveTexture(GL_TEXTURE9 + static_cast<GLenum>(i));
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::renderOutlinePass(
    const Scene& scene,
    const glm::mat4& view,
    const glm::mat4& projection,
    const RenderConfig& config
)
{
    const auto& items = scene.items();

    glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
    glStencilMask(0x00);
    glCullFace(GL_FRONT);

    m_outlineShader.use();
    m_outlineShader.setMat4("uView", view);
    m_outlineShader.setMat4("uProjection", projection);
    m_outlineShader.setFloat("uOutlineWidth", config.outlineWidth);
    m_outlineShader.setVec3("uOutlineColor", config.outlineColor);

    for (std::size_t idx : m_opaqueIndices)
    {
        const RenderItem& item = items[idx];
        m_outlineShader.setMat4("uModel", item.transform);
        m_outlineShader.setMat3("uNormalMatrix", item.normalMatrix);
        drawItem(item, m_outlineShader, false);
    }

    glCullFace(GL_BACK);
    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
}

void Renderer::configureLighting(
    const Scene& scene,
    const RenderConfig& config
) const
{
    const DirectionalLight& dirLight = scene.directionalLight();
    const auto& lights = scene.pointLights();

    m_sceneShader.setInt("uShadingMode", static_cast<int>(config.shadingMode));
    m_sceneShader.setInt("uToonBands", config.toonBands);
    m_sceneShader.setInt("uEnablePCSS", config.enablePCSS ? 1 : 0);
    m_sceneShader.setFloat("uShadowLightAngle", config.shadowLightAngle);
    m_sceneShader.setFloat("uBloomThreshold", config.bloomThreshold);
    m_sceneShader.setFloat("uIBLIntensity", config.iblIntensity);

    m_sceneShader.setVec3("directionalLight.direction", dirLight.direction);
    m_sceneShader.setVec3("directionalLight.color", dirLight.color);
    m_sceneShader.setFloat("directionalLight.intensity", dirLight.intensity);

    const std::size_t lightCount = std::min(lights.size(), kMaxPointLights);
    m_sceneShader.setInt("numPointLights", static_cast<int>(lightCount));

    static const std::array<std::array<std::string, 4>, kMaxPointLights> lightUniformNames = {{
        {"pointLights[0].position", "pointLights[0].color", "pointLights[0].intensity", "pointLights[0].castsShadow"},
        {"pointLights[1].position", "pointLights[1].color", "pointLights[1].intensity", "pointLights[1].castsShadow"},
        {"pointLights[2].position", "pointLights[2].color", "pointLights[2].intensity", "pointLights[2].castsShadow"},
        {"pointLights[3].position", "pointLights[3].color", "pointLights[3].intensity", "pointLights[3].castsShadow"}
    }};

    for (std::size_t i = 0; i < lightCount; ++i)
    {
        m_sceneShader.setVec3(lightUniformNames[i][0], lights[i].position);
        m_sceneShader.setVec3(lightUniformNames[i][1], lights[i].color);
        m_sceneShader.setFloat(lightUniformNames[i][2], lights[i].intensity);
        m_sceneShader.setInt(lightUniformNames[i][3], lights[i].castsShadow ? 1 : 0);
    }
}

void Renderer::applyMaterial(const Shader& shader, const MaterialParams& mat)
{
    shader.setVec3("uAlbedo", mat.albedo);
    shader.setFloat("uMetallic", mat.metallic);
    shader.setFloat("uRoughness", mat.roughness);
    shader.setFloat("uAO", mat.ao);
    shader.setVec3("uEmissive", mat.emissive);
    shader.setFloat("uOpacity", mat.opacity);
    shader.setVec3("uRimColor", mat.rimColor);
    shader.setFloat("uRimStrength", mat.rimStrength);
    shader.setFloat("uTransmission", mat.transmission);
    shader.setFloat("uIOR", mat.ior);
    shader.setFloat("uThickness", mat.thickness);
    shader.setVec3("uAttenuationColor", mat.attenuationColor);
    shader.setFloat("uAttenuationDistance", mat.attenuationDistance);
    shader.setFloat("uDispersion", mat.dispersion);
    shader.setFloat("uClearcoat", mat.clearcoat);
    shader.setFloat("uClearcoatRoughness", mat.clearcoatRoughness);
    shader.setFloat("uAnisotropy", mat.anisotropy);
    shader.setFloat("uAnisotropyRotation", mat.anisotropyRotation);
    shader.setVec3("uSheenColor", mat.sheenColor);
    shader.setFloat("uSheenRoughness", mat.sheenRoughness);
    shader.setFloat("uIridescence", mat.iridescence);
    shader.setFloat("uIridescenceIOR", mat.iridescenceIOR);
    shader.setFloat("uIridescenceThickness", mat.iridescenceThickness);
}

void Renderer::drawItem(const RenderItem& item, const Shader& shader, bool bindTextures)
{
    if (item.model)
        item.model->draw(shader, bindTextures);
    else if (item.mesh)
        item.mesh->draw(shader, bindTextures);
}

bool Renderer::saveScreenshotPNG(const std::string& path, int width, int height)
{
    if (width <= 0 || height <= 0)
        return false;

    std::vector<unsigned char> pixels(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3
    );

    glFinish();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);

    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), width, height, 3, pixels.data(), width * 3) != 0;
}
