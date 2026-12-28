#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "renderer/Camera.hpp"
#include "renderer/RenderConfig.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Scene.hpp"
#include "renderer/ThreadPool.hpp"
#ifdef RENDERER_HAS_UI
#include "ui/Editor.hpp"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <sstream>
#include <string>
#include <thread>

namespace
{
    struct InputState
    {
        Camera* camera = nullptr;
        Renderer* renderer = nullptr;
        bool firstMouse = true;
        bool cameraCaptured = true;
        double lastX = 0.0;
        double lastY = 0.0;
        std::array<bool, GLFW_KEY_LAST + 1> prevKeys{};

        bool keyJustPressed(GLFWwindow* window, int key)
        {
            const bool pressed = glfwGetKey(window, key) == GLFW_PRESS;
            const bool triggered = pressed && !prevKeys[static_cast<std::size_t>(key)];
            prevKeys[static_cast<std::size_t>(key)] = pressed;
            return triggered;
        }
    };

    struct CliOptions
    {
        std::string modelPath;
        std::optional<glm::vec3> eye, target;
        bool importedProbe = false;
        float sunIntensity = -1.0f;
        std::string hdrEnvPath;
        std::string screenshotPath;
        std::string recordDemoDir;
        std::string sceneName = "demo";
        int windowWidth = 1280;
        int windowHeight = 720;
        int maxFrames = 0;
        int threads = 0;
        std::size_t stressObjects = 0;
        float exposureOverride = -1.0f;
        float iblOverride = -1.0f;
        bool hideSkybox = false;
        bool bloomPyramid = false;
        bool noBloom = false;
        int bloomLevels = 3;
        float bloomStrength = -1.0f;
        bool ssao = false;
        int ssaoPercent = 50, ssaoSamples = 8;
        bool profileGPU = false;
        bool noTransmission = false;
        bool ssr = false;
        bool dedicatedSSR = false;
        bool temporalSSR = false;
        bool probes = false;
        int probeSize = 64;
        bool planar = false;
        int planarPercent = 50;
        bool fixedCamera = false;
        bool ui = false;
        int ssrSteps = 8;
        bool fxaa = false;
        bool pcss = false;
        float shadowLightAngle = 2.0f;
        bool startStylized = false;
        bool wireframe = false;
        bool showStats = false;
        bool advancedBenchmark = false;
        DebugViewMode debugView = DebugViewMode::None;
        std::string qualityPreset = "low";
    };

    DebugViewMode parseInspectTarget(const std::string& name)
    {
        if (name == "ao") return DebugViewMode::AmbientOcclusion;
        if (name == "normals")
            return DebugViewMode::Normals;
        if (name == "shadow")
            return DebugViewMode::ShadowMap;
        if (name == "hdr")
            return DebugViewMode::HDRColor;
        if (name == "bloom")
            return DebugViewMode::BloomBright;
        return DebugViewMode::None;
    }

    CliOptions parseArgs(int argc, char* argv[])
    {
        CliOptions options;
        for (int i = 1; i < argc; ++i) {
            if (std::string(argv[i]) == "--quality" && i + 1 < argc) {
                options.qualityPreset = argv[++i];
                RenderConfig preset;
                if (!preset.applyQualityPreset(options.qualityPreset))
                    throw std::runtime_error("Unknown --quality preset: " + options.qualityPreset);
                options.ssaoPercent = preset.ssaoPercent;
                options.ssaoSamples = preset.ssaoSamples;
                options.ssrSteps = preset.ssrSteps;
                options.planarPercent = preset.planarPercent;
                options.probeSize = preset.probeSize;
                options.bloomLevels = preset.bloomLevels;
            }
        }

        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "--camera-eye" || arg == "--camera-target") {
                if (i + 3 >= argc) throw std::runtime_error(arg + " requires three numbers");
                glm::vec3 v;
                for (int k=0;k<3;++k) {
                    std::size_t end=0; std::string token=argv[++i];
                    v[k]=std::stof(token,&end);
                    if (end!=token.size() || !std::isfinite(v[k])) throw std::runtime_error("Invalid camera coordinate");
                }
                if (arg=="--camera-eye") options.eye=v; else options.target=v;
            }
            else if (arg == "--auto-probe") { options.importedProbe=true; options.probes=true; }
            else if (arg == "--sun-intensity" && i+1<argc) {
                options.sunIntensity=std::stof(argv[++i]);
                if (!std::isfinite(options.sunIntensity) || options.sunIntensity<0) throw std::runtime_error("Invalid sun intensity");
            }
            else if (arg == "--env" && i + 1 < argc)
            {
                options.hdrEnvPath = argv[++i];
            }
            else if (arg == "--screenshot" && i + 1 < argc)
            {
                options.screenshotPath = argv[++i];
            }
            else if (arg == "--record-demo" && i + 1 < argc)
            {
                options.recordDemoDir = argv[++i];
            }
            else if (arg == "--scene" && i + 1 < argc)
            {
                options.sceneName = argv[++i];
            }
            else if (arg == "--width" && i + 1 < argc)
            {
                options.windowWidth = std::max(1, std::atoi(argv[++i]));
            }
            else if (arg == "--height" && i + 1 < argc)
            {
                options.windowHeight = std::max(1, std::atoi(argv[++i]));
            }
            else if (arg == "--benchmark-advanced")
            {
                options.advancedBenchmark = true; options.profileGPU = true; options.fixedCamera = true;
                options.maxFrames = 240; options.showStats = true;
                if (options.sceneName == "demo") options.sceneName = "world";
            }
            else if (arg == "--frames" && i + 1 < argc)
            {
                options.maxFrames = std::max(0, std::atoi(argv[++i]));
            }
            else if (arg == "--threads" && i + 1 < argc)
            {
                options.threads = std::max(1, std::atoi(argv[++i]));
            }
            else if (arg == "--stress" && i + 1 < argc)
            {
                options.stressObjects = static_cast<std::size_t>(std::max(1, std::atoi(argv[++i])));
            }
            else if (arg == "--exposure" && i + 1 < argc)
            {
                char* end = nullptr;
                const char* value = argv[++i];
                const float v = std::strtof(value, &end);
                if (end != value && *end == '\0' && std::isfinite(v) && v > 0.0f)
                    options.exposureOverride = std::clamp(v, 0.05f, 10.0f);
                else std::cerr << "Invalid --exposure value\n";
            }
            else if (arg == "--ibl-intensity" && i + 1 < argc)
            {
                char* end = nullptr;
                const char* value = argv[++i];
                const float v = std::strtof(value, &end);
                if (end != value && *end == '\0' && std::isfinite(v) && v >= 0.0f)
                    options.iblOverride = v;
                else std::cerr << "Invalid --ibl-intensity value\n";
            }
            else if (arg == "--bloom-pyramid") { options.bloomPyramid = true; }
            else if (arg == "--no-bloom") { options.noBloom = true; }
            else if (arg == "--bloom-levels" && i + 1 < argc) {
                options.bloomLevels = std::clamp(std::atoi(argv[++i]), 1, 6);
            }
            else if (arg == "--bloom-strength" && i + 1 < argc) {
                char* end = nullptr;
                const char* value = argv[++i];
                const float v = std::strtof(value, &end);
                if (end != value && *end == '\0' && std::isfinite(v) && v >= 0.0f)
                    options.bloomStrength = std::clamp(v, 0.0f, 1.0f);
                else std::cerr << "Invalid --bloom-strength value\n";
            }
            else if (arg == "--no-skybox") { options.hideSkybox = true; }
            else if (arg == "--pcss") { options.pcss = true; }
            else if (arg == "--shadow-light-angle" && i + 1 < argc) {
                char* end = nullptr;
                const char* value = argv[++i];
                const float v = std::strtof(value, &end);
                if (end != value && *end == '\0' && std::isfinite(v) && v >= 0.1f && v <= 8.0f)
                    options.shadowLightAngle = v;
                else std::cerr << "Invalid --shadow-light-angle (0.1 to 8 degrees)\n";
            }
            else if (arg == "--fxaa") { options.fxaa = true; }
            else if (arg == "--ssr") { options.ssr = true; }
            else if (arg == "--ssr-hiz") { options.dedicatedSSR = true; }
            else if (arg == "--ssr-temporal") { options.dedicatedSSR = true; options.temporalSSR = true; }
            else if (arg == "--probes") { options.probes = true; }
            else if (arg == "--probe-size" && i + 1 < argc) { options.probeSize = std::atoi(argv[++i]); }
            else if (arg == "--planar") { options.planar = true; }
            else if (arg == "--planar-percent" && i + 1 < argc) { options.planarPercent = std::clamp(std::atoi(argv[++i]), 25, 100); }
            else if (arg == "--ui") { options.ui = true; }
            else if (arg == "--fixed-camera") { options.fixedCamera = true; }
            else if (arg == "--ssr-steps" && i + 1 < argc) { options.ssrSteps = std::clamp(std::atoi(argv[++i]), 8, 64); }
            else if (arg == "--no-transmission") { options.noTransmission = true; }
            else if (arg == "--quality" && i+1<argc) { ++i; }
            else if (arg == "--ssao-percent" && i+1<argc) { options.ssaoPercent=std::clamp(std::atoi(argv[++i]),50,100); }
            else if (arg == "--ssao-samples" && i+1<argc) { options.ssaoSamples=std::clamp(std::atoi(argv[++i]),4,16); }
            else if (arg == "--profile-gpu") { options.profileGPU=true; }
            else if (arg == "--ssao") { options.ssao = true; }
            else if (arg == "--stylized")
            {
                options.startStylized = true;
            }
            else if (arg == "--wireframe")
            {
                options.wireframe = true;
            }
            else if (arg == "--normals")
            {
                options.debugView = DebugViewMode::Normals;
            }
            else if (arg == "--inspect" && i + 1 < argc)
            {
                options.debugView = parseInspectTarget(argv[++i]);
            }
            else if (arg == "--stats")
            {
                options.showStats = true;
            }
            else if (!arg.empty() && arg[0] != '-' && options.modelPath.empty())
            {
                options.modelPath = arg;
            }
        }

        return options;
    }

    const char* debugViewName(DebugViewMode mode)
    {
        switch (mode)
        {
            case DebugViewMode::AmbientOcclusion: return "AmbientOcclusion";
            case DebugViewMode::None: return "Final";
            case DebugViewMode::Normals: return "Normals";
            case DebugViewMode::ShadowMap: return "ShadowMap";
            case DebugViewMode::HDRColor: return "HDRColor";
            case DebugViewMode::BloomBright: return "BloomBright";
        }
        return "Final";
    }

    void printTelemetry(const RenderStats& stats, const RenderConfig& config)
    {
        std::cout << std::fixed << std::setprecision(2)
                  << "[Stats] FPS: " << stats.fps
                  << " | CPU: " << stats.cpuFrameMs << " ms"
                  << " | GPU: " << stats.gpuFrameMs << " ms"
                  << " | Advanced particles: " << stats.advanced.particleCount
                  << " | Clipmap vertices: " << stats.advanced.clipmapVertices
                  << " | Ocean FFT dispatches: " << stats.advanced.oceanFftDispatches
                  << " | Advanced CPU submit: " << stats.advanced.cpuSubmitMs << " ms"
                  << " | HDR copies: " << stats.transmissionCopies
                  << " | SSR copies: " << stats.ssrCopies
                  << " | SSR draws: " << stats.ssrDraws
                  << " | HiZ passes: " << stats.hizPasses
                  << " | Dedicated SSR: " << stats.dedicatedSSR
                  << " | Temporal SSR: " << stats.temporalSSR
                  << " | SSR history: " << stats.ssrHistory
                  << " | Probe active: " << stats.probeActive
                  << " | Probe faces: " << stats.probeFaces
                  << " | Probe draws: " << stats.probeDraws
                  << " | Planar captures: " << stats.planarCaptures
                  << " | Planar draws: " << stats.planarDraws
                  << " | Clipmap verts: " << stats.advanced.clipmapVertices
                  << " | Ocean FFT dispatches: " << stats.advanced.oceanFftDispatches
                  << " | Particles: " << stats.advanced.particleCount
                  << " | Advanced submit: " << stats.advanced.cpuSubmitMs << " ms"
                  << " | Draws: " << stats.drawCalls
                  << " | Visible: " << stats.visibleItems << "/" << stats.totalItems
                  << " | Style: " << (config.shadingMode == ShadingMode::PBR ? "Realistic" : "Stylized")
                  << " | View: " << debugViewName(config.debugView)
                  << (config.enableWireframe ? " [Wireframe]" : "")
                  << '\n';
        if (config.profileGPU) {
            if (!stats.gpuPasses.valid) std::cout << "[GPU passes] pending or unsupported\n";
            else {
                std::cout << "[GPU passes] sample " << stats.gpuPasses.frame;
                for (int i=0;i<GpuProfiler::Count;++i)
                    std::cout << " | " << GpuProfiler::names[i] << ": " << stats.gpuPasses.ms[i] << " ms";
                std::cout << '\n';
            }
        }
    }

    void framebufferSizeCallback(GLFWwindow* window, int width, int height)
    {
        glViewport(0, 0, width, height);
        auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
        if (state && state->renderer)
            state->renderer->resize(width, height);
    }

    void mouseCallback(GLFWwindow* window, double xpos, double ypos)
    {
        auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
        if (!state || !state->camera || !state->cameraCaptured)
            return;

        if (state->firstMouse)
        {
            state->lastX = xpos;
            state->lastY = ypos;
            state->firstMouse = false;
        }

        const float xOffset = static_cast<float>(xpos - state->lastX);
        const float yOffset = static_cast<float>(state->lastY - ypos);

        state->lastX = xpos;
        state->lastY = ypos;

        state->camera->processMouseMovement(xOffset, yOffset);
    }

    void scrollCallback(GLFWwindow* window, double, double yOffset)
    {
        auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
        if (state && state->camera && state->cameraCaptured)
            state->camera->processMouseScroll(static_cast<float>(yOffset));
    }

    void loadPrimaryScene(Scene& scene, const std::string& modelPath)
    {
        if (!modelPath.empty())
        {
            scene.loadModel(modelPath);
            return;
        }
        scene.loadDefaultDemo();
    }

    void processInput(
        GLFWwindow* window,
        InputState& inputState,
        Camera& camera,
        Scene& scene,
        RenderConfig& config,
        const CliOptions& options,
        const RenderStats& lastStats,
        float deltaTime
    )
    {
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        const float speedBoost =
            (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
             glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) ? 3.0f : 1.0f;

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Forward, deltaTime, speedBoost);

        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Backward, deltaTime, speedBoost);

        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Left, deltaTime, speedBoost);

        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Right, deltaTime, speedBoost);

        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Up, deltaTime, speedBoost);

        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Down, deltaTime, speedBoost);

        if (inputState.keyJustPressed(window, GLFW_KEY_R))
            camera.lookAt(scene.suggestedCameraPosition(), scene.suggestedCameraTarget());

        if (inputState.keyJustPressed(window, GLFW_KEY_1))
            config.applyStylePreset(ShadingMode::PBR);

        if (inputState.keyJustPressed(window, GLFW_KEY_2))
            config.applyStylePreset(ShadingMode::Toon);

        if (inputState.keyJustPressed(window, GLFW_KEY_TAB))
        {
            const ShadingMode next = (config.shadingMode == ShadingMode::PBR)
                ? ShadingMode::Toon
                : ShadingMode::PBR;
            config.applyStylePreset(next);
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_3) ||
            inputState.keyJustPressed(window, GLFW_KEY_0))
        {
            config.debugView = DebugViewMode::None;
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_4) ||
            inputState.keyJustPressed(window, GLFW_KEY_Z))
        {
            config.enableWireframe = !config.enableWireframe;
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_5) ||
            inputState.keyJustPressed(window, GLFW_KEY_N))
        {
            config.debugView = (config.debugView == DebugViewMode::Normals)
                ? DebugViewMode::None
                : DebugViewMode::Normals;
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_6))
        {
            config.debugView = (config.debugView == DebugViewMode::ShadowMap)
                ? DebugViewMode::None
                : DebugViewMode::ShadowMap;
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_7))
        {
            config.debugView = (config.debugView == DebugViewMode::HDRColor)
                ? DebugViewMode::None
                : DebugViewMode::HDRColor;
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_8))
        {
            config.debugView = (config.debugView == DebugViewMode::BloomBright)
                ? DebugViewMode::None
                : DebugViewMode::BloomBright;
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F1))
        {
            loadPrimaryScene(scene, options.modelPath);
            camera.lookAt(scene.suggestedCameraPosition(), scene.suggestedCameraTarget());
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F2))
        {
            scene.loadBenchmarkScene(options.stressObjects > 0 ? options.stressObjects : 10000);
            camera.lookAt(scene.suggestedCameraPosition(), scene.suggestedCameraTarget());
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F3))
        {
            scene.loadShowcaseRealistic();
            config.applyStylePreset(ShadingMode::PBR);
            camera.lookAt(scene.suggestedCameraPosition(), scene.suggestedCameraTarget());
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F4))
        {
            scene.loadShowcaseStylized();
            config.applyStylePreset(ShadingMode::Toon);
            camera.lookAt(scene.suggestedCameraPosition(), scene.suggestedCameraTarget());
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_P))
            printTelemetry(lastStats, config);

        if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS)
            config.exposure = std::max(0.1f, config.exposure - deltaTime);

        if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS)
            config.exposure = std::min(5.0f, config.exposure + deltaTime);
    }
}

int main(int argc, char* argv[])
{
    CliOptions options;
    try { options = parseArgs(argc, argv); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }

#ifndef RENDERER_HAS_UI
    if (options.ui) { std::cerr << "Reconfigure with -DRENDERER_ENABLE_UI=ON for --ui\n"; return 1; }
#endif
    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    // Advanced renderer paths use compute shaders, SSBOs and image load/store.
    // OpenGL 4.3 Core is the minimum supported context from this revision onward.
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef GLFW_SCALE_FRAMEBUFFER
    glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_FALSE);
#endif

    GLFWwindow* window = glfwCreateWindow(
        options.windowWidth, options.windowHeight, "OpenGL Renderer", nullptr, nullptr
    );

    if (!window)
    {
        std::cerr << "Failed to create window\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);

    if (!gladLoadGL(glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    GLint glMajor = 0, glMinor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &glMajor);
    glGetIntegerv(GL_MINOR_VERSION, &glMinor);
    if (glMajor < 4 || (glMajor == 4 && glMinor < 3))
    {
        std::cerr << "OpenGL 4.3 Core is required; driver supplied "
                  << glMajor << '.' << glMinor << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    glfwSwapInterval(0);

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);

    std::cout << "GL Vendor: " << glGetString(GL_VENDOR) << '\n';
    std::cout << "GL Renderer: " << glGetString(GL_RENDERER) << '\n';
    std::cout << "GL Version: " << glGetString(GL_VERSION) << " (Core "
              << glMajor << '.' << glMinor << ")\n";
    std::cout << "GLSL Version: " << glGetString(GL_SHADING_LANGUAGE_VERSION) << '\n';
    GLint maxComputeInvocations = 0;
    glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &maxComputeInvocations);
    std::cout << "Compute shader workgroup invocation limit: " << maxComputeInvocations << '\n';
    std::cout << "Quality preset: " << options.qualityPreset << '\n';
    std::cout << "Framebuffer: " << width << "x" << height << '\n';

    Camera camera(glm::vec3(0.0f, 0.0f, options.stressObjects > 0 ? 20.0f : 5.0f));

    InputState inputState;
    inputState.camera = options.fixedCamera ? nullptr : &camera;
    inputState.cameraCaptured = !options.fixedCamera && !options.ui;

    glfwSetWindowUserPointer(window, &inputState);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);
    if (inputState.cameraCaptured)
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    int exitCode = 0;

    try
    {
        // Leave headroom for the driver, window system and foreground tasks.
        const std::size_t detectedThreads = std::max<std::size_t>(1, std::thread::hardware_concurrency());
        const std::size_t threadCount = (options.threads > 0)
            ? static_cast<std::size_t>(options.threads)
            : std::min<std::size_t>(6, detectedThreads);
        ThreadPool threadPool(threadCount);

        Renderer renderer(width, height, RENDERER_ASSET_DIR, options.hdrEnvPath);
        renderer.setThreadPool(&threadPool);
        inputState.renderer = &renderer;

        RenderConfig renderConfig = options.startStylized
            ? RenderConfig::stylizedPreset()
            : RenderConfig::realisticPreset();
        renderConfig.enableSSAO = options.ssao;
        renderConfig.ssaoPercent=options.ssaoPercent; renderConfig.ssaoSamples=options.ssaoSamples;
        renderConfig.profileGPU=options.profileGPU;
        renderConfig.enableTransmission = !options.noTransmission;
        renderConfig.enableSSR = options.ssr;
        renderConfig.enableDedicatedSSR = options.dedicatedSSR;
        renderConfig.enableTemporalSSR = options.temporalSSR;
        renderConfig.enableProbes = options.probes;
        renderConfig.probeSize = options.probeSize;
        renderConfig.enablePlanar = options.planar;
        renderConfig.planarPercent = options.planarPercent;
        renderConfig.ssrSteps = options.ssrSteps;
        renderConfig.enableFXAA = options.fxaa;
        renderConfig.enablePCSS = options.pcss;
        renderConfig.shadowLightAngle = options.shadowLightAngle;
        renderConfig.enableWireframe = options.wireframe;
        renderConfig.debugView = options.debugView;
        if (!renderConfig.applyQualityPreset(options.qualityPreset))
            throw std::runtime_error("Invalid quality preset: " + options.qualityPreset);
        // Preserve explicit command-line overrides after applying the preset.
        renderConfig.ssaoPercent = options.ssaoPercent;
        renderConfig.ssaoSamples = options.ssaoSamples;
        renderConfig.ssrSteps = options.ssrSteps;
        renderConfig.planarPercent = options.planarPercent;
        renderConfig.probeSize = options.probeSize;
        renderConfig.bloomLevels = options.bloomLevels;
        if (options.exposureOverride > 0.0f) renderConfig.exposure = options.exposureOverride;
        if (options.iblOverride >= 0.0f) renderConfig.iblIntensity = options.iblOverride;
        if (options.hideSkybox) renderConfig.enableSkybox = false;
        renderConfig.bloomPyramid = options.bloomPyramid;
        renderConfig.bloomLevels = options.bloomLevels;
        if (options.bloomPyramid) renderConfig.enableBloom = true;
        if (options.noBloom) renderConfig.enableBloom = false;
        if (options.bloomStrength >= 0.0f) renderConfig.bloomStrength = options.bloomStrength;

        std::string validationReport;
        if (!renderer.validatePipeline(renderConfig, &validationReport))
        {
            throw std::runtime_error("Render pipeline validation failed: " + validationReport);
        }

#ifdef RENDERER_HAS_UI
        std::optional<Editor> editor;
        if (options.ui) editor.emplace(window);
#endif
        Scene scene;
        if (!options.recordDemoDir.empty())
        {
            std::filesystem::create_directories(options.recordDemoDir);
            scene.loadShowcaseRealistic();
            renderConfig = RenderConfig::realisticPreset();
        }
        else if (options.stressObjects > 0 || options.sceneName == "stress")
        {
            scene.loadBenchmarkScene(options.stressObjects > 0 ? options.stressObjects : 10000);
        }
        else if (options.sceneName == "world")
        {
            scene.loadProceduralWorld();
            renderConfig = RenderConfig::realisticPreset();
            renderConfig.enableSSAO = true;
            renderConfig.enablePCSS = true;
            renderConfig.enableDedicatedSSR = true;
        }
        else if (options.sceneName == "realistic")
        {
            scene.loadShowcaseRealistic();
        }
        else if (options.sceneName == "neon" || options.sceneName == "gallery")
        {
            scene.loadGallery(options.sceneName == "neon");
        }
        else if (options.sceneName == "reflection")
        {
            scene.loadReflectionLab();
        }
        else if (options.sceneName == "materials")
        {
            scene.loadAdvancedMaterialLab();
        }
        else if (options.sceneName == "optics")
        {
            scene.loadOpticsLab();
        }
        else if (options.sceneName == "temple")
        {
            scene.loadAncientTemple();
        }
        else if (options.sceneName == "cavern")
        {
            scene.loadCrystalCavern();
        }
        else if (options.sceneName == "stylized")
        {
            scene.loadShowcaseStylized();
        }
        else
        {
            loadPrimaryScene(scene, options.modelPath);
        }

        scene.configureImportedView(static_cast<float>(width) / std::max(1,height));
        if (options.importedProbe) scene.useImportedProbe();
        if (options.sunIntensity >= 0.0f) {
            auto sun = scene.directionalLight(); sun.intensity=options.sunIntensity; scene.setDirectionalLight(sun);
        }
        const auto eye=options.eye.value_or(scene.suggestedCameraPosition());
        const auto target=options.target.value_or(scene.suggestedCameraTarget());
        if (glm::length(eye-target)<1e-6f) throw std::runtime_error("Camera eye and target coincide");
        camera.lookAt(eye,target);
        const float sceneSpan = glm::length(scene.suggestedCameraPosition() - scene.suggestedCameraTarget());
        camera.setMovementSpeed(std::max(0.1f, sceneSpan * 0.6f));

        float lastFrame = 0.0f;
        float lastTitleUpdate = 0.0f;
        int renderedFrames = 0;

        while (!glfwWindowShouldClose(window))
        {
            const float currentFrame = (!options.recordDemoDir.empty())
                ? static_cast<float>(renderedFrames) / 30.0f
                : static_cast<float>(glfwGetTime());
            const float deltaTime = currentFrame - lastFrame;
            lastFrame = currentFrame;

            glfwPollEvents();
#ifdef RENDERER_HAS_UI
            if (editor && inputState.keyJustPressed(window, GLFW_KEY_F10)) {
                inputState.cameraCaptured = !inputState.cameraCaptured && !options.fixedCamera;
                inputState.firstMouse = true;
                glfwSetInputMode(window, GLFW_CURSOR, inputState.cameraCaptured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
            }
#endif
            if (options.recordDemoDir.empty())
            {
                if (!options.fixedCamera && inputState.cameraCaptured)
                    processInput(
                        window, inputState, camera, scene, renderConfig,
                        options, renderer.lastStats(), deltaTime
                    );
                else if (!options.ui && glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
                    glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
            else
            {
                if (renderedFrames == 60)
                {
                    // Switch the exact same realistic scene to Stylized Toon mode
                    renderConfig = RenderConfig::stylizedPreset();
                }
                else if (renderedFrames == 120)
                {
                    // Transition to the dedicated Stylized Crystal Sanctuary diorama
                    scene.loadShowcaseStylized();
                    renderConfig = RenderConfig::stylizedPreset();
                }

                const float phaseAngle = static_cast<float>(renderedFrames) * 0.032f;
                const float orbitRadius = (renderedFrames < 120) ? 8.2f : 8.6f;
                const float camHeight = (renderedFrames < 120) ? 2.65f : 3.05f;
                const glm::vec3 target = scene.suggestedCameraTarget();
                camera.lookAt(
                    target + glm::vec3(
                        std::sin(phaseAngle) * orbitRadius,
                        camHeight - target.y,
                        std::cos(phaseAngle) * orbitRadius
                    ),
                    target
                );
            }

            glfwGetFramebufferSize(window, &width, &height);
            if (width == 0 || height == 0)
            {
                glfwSwapBuffers(window);
                continue;
            }

#ifdef RENDERER_HAS_UI
            if (editor) editor->begin(scene, camera, renderConfig, renderer.lastStats(), width, height, inputState.cameraCaptured);
#endif
            const auto updStart = std::chrono::steady_clock::now();
            scene.update(currentFrame, &threadPool);
            const double cpuUpdateMs =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - updStart).count();

            renderer.render(scene, camera, renderConfig, width, height, cpuUpdateMs);

            const int targetFrames = (!options.recordDemoDir.empty())
                ? 180
                : ((!options.screenshotPath.empty() && options.maxFrames == 0) ? 5 : options.maxFrames);
            const int nextFrameCount = renderedFrames + 1;

            if (!options.recordDemoDir.empty())
            {
                std::ostringstream fname;
                fname << options.recordDemoDir << "/frame_"
                      << std::setw(4) << std::setfill('0') << renderedFrames << ".png";
                if (!Renderer::saveScreenshotPNG(fname.str(), width, height))
                    std::cerr << "Failed to save demo frame: " << fname.str() << '\n';
            }

            if (inputState.keyJustPressed(window, GLFW_KEY_F12))
            {
                const std::string outPath = "screenshot_" + std::to_string(nextFrameCount) + ".png";
                if (Renderer::saveScreenshotPNG(outPath, width, height))
                    std::cout << "Saved screenshot: " << outPath << '\n';
            }

            if (targetFrames > 0 && nextFrameCount >= targetFrames && !options.screenshotPath.empty())
            {
                if (Renderer::saveScreenshotPNG(options.screenshotPath, width, height))
                    std::cout << "Saved screenshot: " << options.screenshotPath << '\n';
                else
                    std::cerr << "Failed to save screenshot: " << options.screenshotPath << '\n';
            }

#ifdef RENDERER_HAS_UI
            if (editor) editor->draw();
#endif
            glfwSwapBuffers(window);
            renderedFrames = nextFrameCount;

            if (currentFrame - lastTitleUpdate >= 0.5f)
            {
                const RenderStats& stats = renderer.lastStats();
                std::ostringstream title;
                title << std::fixed << std::setprecision(1)
                      << "OpenGL Renderer | " << stats.fps << " FPS"
                      << " | CPU: " << std::setprecision(2) << stats.cpuFrameMs << " ms"
                      << " | GPU: " << stats.gpuFrameMs << " ms"
                      << " | Clipmap verts: " << stats.advanced.clipmapVertices
                  << " | Ocean FFT dispatches: " << stats.advanced.oceanFftDispatches
                  << " | Particles: " << stats.advanced.particleCount
                  << " | Advanced submit: " << stats.advanced.cpuSubmitMs << " ms"
                  << " | Draws: " << stats.drawCalls
                      << " | " << (renderConfig.shadingMode == ShadingMode::PBR ? "Realistic" : "Stylized")
                      << " | " << debugViewName(renderConfig.debugView)
                      << (renderConfig.enableWireframe ? " [Wire]" : "");
                glfwSetWindowTitle(window, title.str().c_str());
                lastTitleUpdate = currentFrame;
            }

            if (targetFrames > 0 && renderedFrames >= targetFrames)
            {
                if (options.showStats)
                    printTelemetry(renderer.lastStats(), renderConfig);
                glfwSetWindowShouldClose(window, true);
            }
        }
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Renderer error: " << exception.what() << '\n';
        exitCode = -1;
    }

    inputState.renderer = nullptr;
    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
