#include "Renderer.hpp"

#include <glm/gtc/matrix_transform.hpp>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <iostream>

Renderer::Renderer(
    int width,
    int height,
    const std::string& assetDirectory,
    const std::string& hdrEnvironmentPath
)
    : m_sceneShader(assetDirectory + "/shaders/scene.vert", assetDirectory + "/shaders/scene.frag"),
      m_depthShader(assetDirectory + "/shaders/depth.vert", assetDirectory + "/shaders/depth.frag"),
      m_outlineShader(assetDirectory + "/shaders/outline.vert", assetDirectory + "/shaders/outline.frag"),
      m_blurShader(assetDirectory + "/shaders/fullscreen.vert", assetDirectory + "/shaders/blur.frag"),
      m_postShader(assetDirectory + "/shaders/fullscreen.vert", assetDirectory + "/shaders/postprocess.frag"),
      m_shadowMap(2048),
      m_postProcessor(width, height),
      m_ibl(assetDirectory + "/shaders/")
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

    const DirectionalLight defaultLight;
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

    if (!m_sceneShader.isValid() || !m_depthShader.isValid() ||
        !m_outlineShader.isValid() || !m_blurShader.isValid() || !m_postShader.isValid())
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

    const glm::mat4 lightSpaceMatrix =
        scene.directionalLight().lightSpaceMatrix(m_shadowMap.getResolution());
    const bool needShadowPass =
        (m_lastScene != &scene || m_renderedShadowVersion != scene.shadowVersion());

    if (needShadowPass)
    {
        const auto shadowCullStart = Clock::now();
        const Frustum lightFrustum = Frustum::fromViewProjection(lightSpaceMatrix);
        prepareCulledIndices(scene, lightFrustum, true, m_shadowIndices);
        m_stats.cullAndPrepMs +=
            std::chrono::duration<double, std::milli>(Clock::now() - shadowCullStart).count();

        const auto shadowStart = Clock::now();
        m_stats.shadowItems = renderShadowPass(scene, lightSpaceMatrix, viewportWidth, viewportHeight);
        m_stats.shadowPassMs =
            std::chrono::duration<double, std::milli>(Clock::now() - shadowStart).count();
        m_stats.drawCalls += m_stats.shadowItems;
        m_lastScene = &scene;
        m_renderedShadowVersion = scene.shadowVersion();
        ++m_shadowPassCount;
    }

    const float aspect = static_cast<float>(viewportWidth) / static_cast<float>(viewportHeight);
    const glm::mat4 projection = camera.getProjectionMatrix(aspect, 0.1f, scene.suggestedFarPlane());
    const glm::mat4 view = camera.getViewMatrix();
    const glm::vec3 cameraPosition = glm::vec3(glm::inverse(view)[3]);
    const Frustum cameraFrustum = Frustum::fromViewProjection(projection * view);

    const auto cullStart = Clock::now();
    prepareCulledIndices(scene, cameraFrustum, false, m_visibleIndices);

    // Front-to-back sort for early-Z depth rejection while preserving deterministic tie-breaking.
    if (m_visibleIndices.size() > 1)
    {
        const auto& items = scene.items();
        m_sortScratch.resize(m_visibleIndices.size());
        for (std::size_t i = 0; i < m_visibleIndices.size(); ++i)
        {
            const std::size_t idx = m_visibleIndices[i];
            const glm::vec3 delta = items[idx].worldBounds.center - cameraPosition;
            m_sortScratch[i] = {glm::dot(delta, delta), idx};
        }
        std::sort(
            m_sortScratch.begin(),
            m_sortScratch.end(),
            [](const auto& a, const auto& b)
            {
                if (a.first != b.first)
                    return a.first < b.first;
                return a.second < b.second;
            }
        );
        for (std::size_t i = 0; i < m_visibleIndices.size(); ++i)
            m_visibleIndices[i] = m_sortScratch[i].second;
    }

    m_stats.cullAndPrepMs += std::chrono::duration<double, std::milli>(Clock::now() - cullStart).count();
    m_stats.visibleItems = m_visibleIndices.size();

    const auto sceneStart = Clock::now();
    m_postProcessor.beginScenePass();

    if (safeConfig.enableWireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    renderScenePass(scene, view, projection, lightSpaceMatrix, safeConfig);
    m_stats.drawCalls += m_visibleIndices.size();

    if (safeConfig.enableWireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    if (safeConfig.enableOutlines && safeConfig.debugView == DebugViewMode::None)
    {
        renderOutlinePass(scene, view, projection, safeConfig);
        m_stats.drawCalls += m_visibleIndices.size();
    }

    if (safeConfig.enableSkybox && safeConfig.debugView == DebugViewMode::None)
    {
        m_ibl.renderSkybox(view, projection, safeConfig.iblIntensity);
        ++m_stats.drawCalls;
    }
    m_stats.scenePassMs = std::chrono::duration<double, std::milli>(Clock::now() - sceneStart).count();

    const auto postStart = Clock::now();
    m_postProcessor.endScenePassAndRender(
        safeConfig,
        m_blurShader,
        m_postShader,
        m_shadowMap.depthTexture()
    );
    ++m_stats.drawCalls; // fullscreen post-process pass
    m_stats.postPassMs = std::chrono::duration<double, std::milli>(Clock::now() - postStart).count();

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
            if (requireShadowCaster && !items[i].castsShadow)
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
                if (requireShadowCaster && !items[i].castsShadow)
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

std::size_t Renderer::renderShadowPass(
    const Scene& scene,
    const glm::mat4& lightSpaceMatrix,
    int viewportWidth,
    int viewportHeight
)
{
    m_shadowMap.begin(lightSpaceMatrix);
    glEnable(GL_DEPTH_TEST);
    glCullFace(GL_FRONT);

    m_depthShader.use();
    m_depthShader.setMat4("uLightSpace", lightSpaceMatrix);

    const auto& items = scene.items();
    for (std::size_t idx : m_shadowIndices)
    {
        const RenderItem& item = items[idx];
        m_depthShader.setMat4("uModel", item.transform);
        drawItem(item, m_depthShader, false);
    }

    m_shadowMap.end(viewportWidth, viewportHeight);
    glCullFace(GL_BACK);
    return m_shadowIndices.size();
}

void Renderer::renderScenePass(
    const Scene& scene,
    const glm::mat4& view,
    const glm::mat4& projection,
    const glm::mat4& lightSpaceMatrix,
    const RenderConfig& config
)
{
    const glm::vec3 cameraPosition = glm::vec3(glm::inverse(view)[3]);
    const auto& items = scene.items();

    m_sceneShader.use();
    m_sceneShader.setMat4("uView", view);
    m_sceneShader.setMat4("uProjection", projection);
    m_sceneShader.setMat4("uLightSpace", lightSpaceMatrix);
    m_sceneShader.setVec3("viewPos", cameraPosition);
    m_sceneShader.setInt("uDebugView", static_cast<int>(config.debugView));
    configureLighting(scene, config);

    m_sceneShader.setInt("shadowMap", 4);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, m_shadowMap.depthTexture());

    m_ibl.bind(m_sceneShader);

    const bool writeStencil = config.enableOutlines && config.debugView == DebugViewMode::None;
    if (writeStencil)
    {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_ALWAYS, 1, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glStencilMask(0xFF);
    }

    for (std::size_t idx : m_visibleIndices)
    {
        const RenderItem& item = items[idx];
        applyMaterial(m_sceneShader, item.material);
        m_sceneShader.setMat4("uModel", item.transform);
        m_sceneShader.setMat3("uNormalMatrix", item.normalMatrix);
        drawItem(item, m_sceneShader, true);
    }

    m_ibl.unbind();
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, 0);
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

    for (std::size_t idx : m_visibleIndices)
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
    constexpr std::size_t maxPointLights = 4;

    m_sceneShader.setInt("uShadingMode", static_cast<int>(config.shadingMode));
    m_sceneShader.setInt("uToonBands", config.toonBands);
    m_sceneShader.setFloat("uBloomThreshold", config.bloomThreshold);
    m_sceneShader.setFloat("uIBLIntensity", config.iblIntensity);

    m_sceneShader.setVec3("directionalLight.direction", dirLight.direction);
    m_sceneShader.setVec3("directionalLight.color", dirLight.color);
    m_sceneShader.setFloat("directionalLight.intensity", dirLight.intensity);

    const std::size_t lightCount = std::min(lights.size(), maxPointLights);
    m_sceneShader.setInt("numPointLights", static_cast<int>(lightCount));

    static const std::array<std::array<std::string, 3>, maxPointLights> lightUniformNames = {{
        {"pointLights[0].position", "pointLights[0].color", "pointLights[0].intensity"},
        {"pointLights[1].position", "pointLights[1].color", "pointLights[1].intensity"},
        {"pointLights[2].position", "pointLights[2].color", "pointLights[2].intensity"},
        {"pointLights[3].position", "pointLights[3].color", "pointLights[3].intensity"}
    }};

    for (std::size_t i = 0; i < lightCount; ++i)
    {
        m_sceneShader.setVec3(lightUniformNames[i][0], lights[i].position);
        m_sceneShader.setVec3(lightUniformNames[i][1], lights[i].color);
        m_sceneShader.setFloat(lightUniformNames[i][2], lights[i].intensity);
    }
}

void Renderer::applyMaterial(const Shader& shader, const MaterialParams& mat)
{
    shader.setVec3("uAlbedo", mat.albedo);
    shader.setFloat("uMetallic", mat.metallic);
    shader.setFloat("uRoughness", mat.roughness);
    shader.setFloat("uAO", mat.ao);
    shader.setVec3("uEmissive", mat.emissive);
    shader.setVec3("uRimColor", mat.rimColor);
    shader.setFloat("uRimStrength", mat.rimStrength);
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

void Renderer::drawItem(const RenderItem& item, const Shader& shader, bool bindTextures)
{
    if (item.model)
        item.model->draw(shader, bindTextures);
    else if (item.mesh)
        item.mesh->draw(shader, bindTextures);
}
