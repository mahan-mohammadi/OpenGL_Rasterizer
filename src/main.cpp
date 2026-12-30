#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "game/PlayerController.hpp"
#include "renderer/Camera.hpp"
#include "renderer/GLDebug.hpp"
#include "renderer/RenderConfig.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Scene.hpp"
#include "renderer/ThreadPool.hpp"
#include "world/WorldShowcase.hpp"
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
        PlayerController* player = nullptr;
        bool firstMouse = true;
        bool cameraCaptured = true;
        bool windowFocused = true;
        bool playerMode = false;
        bool uiEnabled = false;
        bool fixedCamera = false;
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
        std::string sceneName = "survival";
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
        int bloomLevels = 5;
        float bloomStrength = -1.0f;
        bool ssao = false;
        int ssaoPercent = 100, ssaoSamples = 16;
        bool profileGPU = false;
        bool noTransmission = false;
        bool ssr = false;
        bool dedicatedSSR = false;
        bool temporalSSR = false;
        bool probes = false;
        int probeSize = 128;
        bool planar = false;
        int planarPercent = 100;
        bool fixedCamera = false;
        bool flyMode = false;
        bool ui = false;
        int ssrSteps = 32;
        bool fxaa = false;
        bool pcss = false;
        float shadowLightAngle = 2.0f;
        bool startStylized = false;
        bool wireframe = false;
        bool showStats = false;
        bool atmosphere = false;
        bool clouds = false;
        bool godRays = false;
        bool anamorphic = false;
        bool motionBloom = false;
        bool agx = false;
        bool clipmapLOD = false;
        std::string colorGrade = "neutral";
        std::optional<glm::vec3> sunDir;
        DebugViewMode debugView = DebugViewMode::None;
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
        for(int i=1;i<argc;++i) if(std::string(argv[i])=="--quality" && i+1<argc) {
            RenderConfig preset;
            if (!preset.applyQualityPreset(argv[++i])) { std::cerr << "Unknown --quality preset\n"; continue; }
            options.ssaoPercent=preset.ssaoPercent; options.ssaoSamples=preset.ssaoSamples;
            options.ssrSteps=preset.ssrSteps; options.planarPercent=preset.planarPercent;
            options.probeSize=preset.probeSize; options.bloomLevels=preset.bloomLevels;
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
            else if (arg == "--atmosphere") { options.atmosphere = true; }
            else if (arg == "--clouds") { options.clouds = true; options.atmosphere = true; }
            else if (arg == "--god-rays") { options.godRays = true; }
            else if (arg == "--anamorphic") { options.anamorphic = true; }
            else if (arg == "--motion-bloom") { options.motionBloom = true; }
            else if (arg == "--agx") { options.agx = true; }
            else if (arg == "--clipmap-lod") { options.clipmapLOD = true; }
            else if (arg == "--color-grade" && i + 1 < argc) { options.colorGrade = argv[++i]; }
            else if (arg == "--sun-dir" && i + 3 < argc) {
                glm::vec3 d(
                    std::strtof(argv[i + 1], nullptr),
                    std::strtof(argv[i + 2], nullptr),
                    std::strtof(argv[i + 3], nullptr)
                );
                if (glm::length(d) > 1e-4f) options.sunDir = glm::normalize(d);
                i += 3;
            }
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
            else if (arg == "--fly") { options.flyMode = true; }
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

    void windowFocusCallback(GLFWwindow* window, int focused)
    {
        auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
        if (!state)
            return;

        state->windowFocused = (focused == GLFW_TRUE);
        state->firstMouse = true;
        state->prevKeys.fill(false);

        if (!state->windowFocused)
        {
            if (state->player)
                state->player->clearTransientInput();
            if (state->cameraCaptured)
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
        else if (state->cameraCaptured && !state->fixedCamera && !state->uiEnabled)
        {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        }
    }

    void mouseCallback(GLFWwindow* window, double xpos, double ypos)
    {
        auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
        if (!state || !state->camera || !state->cameraCaptured || !state->windowFocused)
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
        if (state && state->camera && state->cameraCaptured && state->windowFocused)
            state->camera->processMouseScroll(static_cast<float>(yOffset));
    }

    void loadPrimaryScene(Scene& scene, const std::string& modelPath)
    {
        if (!modelPath.empty())
        {
            scene.loadModel(modelPath);
            return;
        }
        scene.loadSurvivalWorld();
    }

    PlayerInput processInput(
        GLFWwindow* window,
        InputState& inputState,
        Camera& camera,
        PlayerController& player,
        Scene& scene,
        RenderConfig& config,
        const CliOptions& options,
        const RenderStats& lastStats,
        float deltaTime
    )
    {
        PlayerInput playerInput;
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        const bool sprinting =
            (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
             glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
        const float speedBoost = sprinting ? 3.0f : 1.0f;

        if (inputState.keyJustPressed(window, GLFW_KEY_V))
        {
            if (scene.hasCollision())
            {
                inputState.playerMode = !inputState.playerMode;
                if (inputState.playerMode)
                {
                    player.placeFromEye(camera.getPosition(), &scene.collisionWorld());
                    player.syncCamera(camera);
                    std::cout << "[Mode] First-Person Player (grounded physics)\n";
                }
                else
                {
                    player.clearTransientInput();
                    std::cout << "[Mode] Free-Fly Camera\n";
                }
            }
            else
            {
                std::cout << "[Mode] Current scene has no collision geometry; staying in Free-Fly Camera\n";
            }
        }

        if (inputState.playerMode && scene.hasCollision())
        {
            playerInput.forward = (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS);
            playerInput.backward = (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS);
            playerInput.left = (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS);
            playerInput.right = (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS);
            playerInput.sprint = sprinting;
            playerInput.jumpPressed = inputState.keyJustPressed(window, GLFW_KEY_SPACE);
        }
        else
        {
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
        }

        auto resetToSceneView = [&](bool forcePlayerMode)
        {
            camera.lookAt(scene.suggestedCameraPosition(), scene.suggestedCameraTarget());
            if (scene.hasCollision() && (forcePlayerMode || inputState.playerMode))
            {
                inputState.playerMode = true;
                player.respawn(scene.spawnPosition(), &scene.collisionWorld());
                player.syncCamera(camera);
            }
            else
            {
                inputState.playerMode = false;
                player.clearTransientInput();
            }
        };

        if (inputState.keyJustPressed(window, GLFW_KEY_R))
            resetToSceneView(false);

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
            resetToSceneView(options.modelPath.empty() && !options.flyMode);
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F2))
        {
            scene.loadBenchmarkScene(options.stressObjects > 0 ? options.stressObjects : 10000);
            resetToSceneView(false);
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F3))
        {
            scene.loadShowcaseRealistic();
            config.applyStylePreset(ShadingMode::PBR);
            resetToSceneView(false);
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F4))
        {
            scene.loadShowcaseStylized();
            config.applyStylePreset(ShadingMode::Toon);
            resetToSceneView(false);
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_F5))
        {
            scene.loadSurvivalWorld();
            config.applyStylePreset(ShadingMode::PBR);
            resetToSceneView(!options.flyMode);
        }

        if (inputState.keyJustPressed(window, GLFW_KEY_P))
            printTelemetry(lastStats, config);

        if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS)
            config.exposure = std::max(0.1f, config.exposure - deltaTime);

        if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS)
            config.exposure = std::min(5.0f, config.exposure + deltaTime);

        return playerInput;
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

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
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

    glfwSwapInterval(0);

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);

    const char* glVendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVersion = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const std::string rendererStr = glRenderer ? glRenderer : "Unknown";
    const char* gpuProfile =
        (rendererStr.find("NVIDIA") != std::string::npos) ? "NVIDIA Discrete GPU" :
        (rendererStr.find("Intel") != std::string::npos) ? "Intel Integrated GPU" :
        (rendererStr.find("AMD") != std::string::npos || rendererStr.find("Radeon") != std::string::npos) ? "AMD GPU" :
        (rendererStr.find("llvmpipe") != std::string::npos || rendererStr.find("Software") != std::string::npos) ? "Software Renderer" :
        "OpenGL GPU";

    std::cout << "GL Vendor:   " << (glVendor ? glVendor : "Unknown") << '\n';
    std::cout << "GL Renderer: " << rendererStr << " [" << gpuProfile << "]\n";
    std::cout << "GL Version:  " << (glVersion ? glVersion : "Unknown") << '\n';
    std::cout << "Framebuffer: " << width << "x" << height << '\n';

#ifndef NDEBUG
    GLDebug::install(false);
#endif

    Camera camera(glm::vec3(0.0f, 0.0f, options.stressObjects > 0 ? 20.0f : 5.0f));
    PlayerController player;

    InputState inputState;
    inputState.camera = options.fixedCamera ? nullptr : &camera;
    inputState.player = &player;
    inputState.cameraCaptured = !options.fixedCamera && !options.ui;
    inputState.windowFocused = (glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE);
    inputState.uiEnabled = options.ui;
    inputState.fixedCamera = options.fixedCamera;

    glfwSetWindowUserPointer(window, &inputState);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetWindowFocusCallback(window, windowFocusCallback);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);
    if (inputState.cameraCaptured)
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    int exitCode = 0;

    try
    {
        const std::size_t threadCount = (options.threads > 0)
            ? static_cast<std::size_t>(options.threads)
            : std::max<std::size_t>(1, std::thread::hardware_concurrency());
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
        if (options.exposureOverride > 0.0f) renderConfig.exposure = options.exposureOverride;
        if (options.iblOverride >= 0.0f) renderConfig.iblIntensity = options.iblOverride;
        if (options.hideSkybox) renderConfig.enableSkybox = false;
        renderConfig.bloomPyramid = options.bloomPyramid;
        renderConfig.bloomLevels = options.bloomLevels;
        if (options.bloomPyramid) renderConfig.enableBloom = true;
        if (options.noBloom) renderConfig.enableBloom = false;
        if (options.bloomStrength >= 0.0f) renderConfig.bloomStrength = options.bloomStrength;
        if (options.atmosphere) renderConfig.enableAtmosphere = true;
        if (options.clouds) { renderConfig.enableClouds = true; renderConfig.enableAtmosphere = true; }
        if (options.godRays) renderConfig.enableGodRays = true;
        if (options.anamorphic) renderConfig.enableAnamorphic = true;
        if (options.motionBloom) renderConfig.enableMotionBloom = true;
        if (options.agx) renderConfig.toneMapMode = ToneMapMode::AgX;
        if (options.colorGrade == "teal-orange") renderConfig.colorGradePreset = ColorGradePreset::TealOrange;
        else if (options.colorGrade == "moody") renderConfig.colorGradePreset = ColorGradePreset::MoodyFilm;
        else if (options.colorGrade == "golden") renderConfig.colorGradePreset = ColorGradePreset::GoldenHour;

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
        std::unique_ptr<WorldShowcase> worldShowcase;
        if (options.sceneName == "world")
        {
            scene.clear();
            DirectionalLight sun;
            // Physical afternoon daylight (~5700K) at ~34 deg elevation for strong architectural shadows.
            sun.direction = options.sunDir.value_or(glm::normalize(glm::vec3(-0.56f, -0.56f, -0.61f)));
            sun.color = glm::vec3(1.0f, 0.94f, 0.86f);
            sun.intensity = 2.65f;
            sun.cascadeMaxDistance = 120.0f;
            scene.setDirectionalLight(sun);
            scene.setSuggestedCamera(glm::vec3(-96.0f, 36.0f, 114.0f), glm::vec3(-2.0f, 13.0f, 8.0f));
            renderConfig.enableAtmosphere = true;
            renderConfig.enableClouds = true;
            renderConfig.enableSSAO = true;
            renderConfig.ssaoRadius = 1.65f;
            renderConfig.ssaoStrength = 1.45f;
            renderConfig.shadowLightAngle = 0.55f;
            renderConfig.iblIntensity = 0.55f;
            renderConfig.exposure = 0.82f;
            renderConfig.enableBloom = true;
            renderConfig.bloomPyramid = true;
            renderConfig.bloomThreshold = 1.35f;
            renderConfig.bloomStrength = 0.06f;
            renderConfig.aerialPerspective = 0.22f;
            renderConfig.rayleighScale = 1.05f;
            renderConfig.mieScale = 0.72f;
            renderConfig.contrast = 1.08f;
            renderConfig.saturation = 0.94f;
            renderConfig.colorTemp = 0.04f;
            renderConfig.vignette = 0.12f;
            if (!options.godRays) renderConfig.enableGodRays = false;
            if (options.colorGrade == "neutral") renderConfig.colorGradePreset = ColorGradePreset::Neutral;
            renderConfig.toneMapMode = options.agx ? ToneMapMode::AgX : ToneMapMode::ACES;

            worldShowcase = std::make_unique<WorldShowcase>(RENDERER_ASSET_DIR);
            worldShowcase->showClipmapLOD = options.clipmapLOD;
            worldShowcase->initialize();
            renderer.setWorldShowcase(worldShowcase.get());
        }
        else if (options.sceneName == "demo")
        {
            scene.loadDefaultDemo();
        }
        else if (!options.modelPath.empty())
        {
            scene.loadModel(options.modelPath);
        }
        else
        {
            scene.loadSurvivalWorld();
        }

        scene.configureImportedView(static_cast<float>(width) / std::max(1,height));
        if (options.importedProbe) scene.useImportedProbe();
        if (options.sunIntensity >= 0.0f) {
            auto sun = scene.directionalLight(); sun.intensity=options.sunIntensity; scene.setDirectionalLight(sun);
        }
        if (options.sunDir.has_value()) {
            auto sun = scene.directionalLight(); sun.direction = *options.sunDir; scene.setDirectionalLight(sun);
        }
        const auto eye=options.eye.value_or(scene.suggestedCameraPosition());
        const auto target=options.target.value_or(scene.suggestedCameraTarget());
        if (glm::length(eye-target)<1e-6f) throw std::runtime_error("Camera eye and target coincide");
        camera.lookAt(eye,target);
        const float sceneSpan = glm::length(scene.suggestedCameraPosition() - scene.suggestedCameraTarget());
        camera.setMovementSpeed(std::max(0.1f, sceneSpan * 0.6f));

        const bool useInitialPlayerMode =
            scene.hasCollision() && !options.flyMode && !options.fixedCamera && options.recordDemoDir.empty();
        inputState.playerMode = useInitialPlayerMode;
        if (useInitialPlayerMode)
        {
            if (options.eye.has_value())
                player.placeFromEye(eye, &scene.collisionWorld());
            else
                player.respawn(scene.spawnPosition(), &scene.collisionWorld());
            player.syncCamera(camera);
            std::cout << "[Controls] WASD move | Mouse look | Space jump | Shift sprint | V free-fly | R respawn | Esc quit\n";
        }

        constexpr float kFixedDt = 1.0f / 120.0f;
        constexpr float kMaxFrameDt = 0.1f;
        constexpr int kMaxSubsteps = 8;
        float physicsAccumulator = 0.0f;
        bool pendingJump = false;

        float lastFrame = (!options.recordDemoDir.empty())
            ? 0.0f
            : static_cast<float>(glfwGetTime());
        float lastTitleUpdate = lastFrame;
        int renderedFrames = 0;

        while (!glfwWindowShouldClose(window))
        {
            const float currentFrame = (!options.recordDemoDir.empty())
                ? static_cast<float>(renderedFrames) / 30.0f
                : static_cast<float>(glfwGetTime());
            const float rawDeltaTime = currentFrame - lastFrame;
            const float deltaTime = std::clamp(rawDeltaTime, 0.0f, kMaxFrameDt);
            lastFrame = currentFrame;

            glfwPollEvents();
#ifdef RENDERER_HAS_UI
            if (editor && inputState.keyJustPressed(window, GLFW_KEY_F10)) {
                inputState.cameraCaptured = !inputState.cameraCaptured && !options.fixedCamera;
                inputState.firstMouse = true;
                glfwSetInputMode(window, GLFW_CURSOR, inputState.cameraCaptured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
            }
#endif
            PlayerInput playerInput;
            if (options.recordDemoDir.empty())
            {
                if (!options.fixedCamera && inputState.cameraCaptured && inputState.windowFocused)
                {
                    playerInput = processInput(
                        window, inputState, camera, player, scene, renderConfig,
                        options, renderer.lastStats(), deltaTime
                    );
                }
                else if (!options.ui && inputState.windowFocused && glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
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
                const glm::vec3 camTarget = scene.suggestedCameraTarget();
                camera.lookAt(
                    camTarget + glm::vec3(
                        std::sin(phaseAngle) * orbitRadius,
                        camHeight - camTarget.y,
                        std::cos(phaseAngle) * orbitRadius
                    ),
                    camTarget
                );
            }

            if (worldShowcase)
                worldShowcase->update(deltaTime);
            // Fixed-timestep physics update separated from rendering
            if (inputState.playerMode && scene.hasCollision() && options.recordDemoDir.empty())
            {
                if (!inputState.windowFocused)
                    pendingJump = false;
                else if (playerInput.jumpPressed)
                    pendingJump = true;

                physicsAccumulator = std::min(physicsAccumulator + deltaTime, kFixedDt * static_cast<float>(kMaxSubsteps));
                int steps = 0;
                while (physicsAccumulator >= kFixedDt && steps < kMaxSubsteps)
                {
                    playerInput.jumpPressed = pendingJump;
                    pendingJump = false;
                    player.fixedUpdate(kFixedDt, camera.getYaw(), playerInput, &scene.collisionWorld());
                    physicsAccumulator -= kFixedDt;
                    ++steps;
                }
                player.syncCamera(camera);
            }
            else
            {
                physicsAccumulator = 0.0f;
                pendingJump = false;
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
                      << "OpenGL Survival | " << stats.fps << " FPS"
                      << " | " << (inputState.playerMode ? (player.isGrounded() ? "[FP Ground]" : "[FP Air]") : "[FLY]")
                      << " | Pos (" << player.position().x << "," << player.position().y << "," << player.position().z << ")"
                      << " | CPU: " << std::setprecision(2) << stats.cpuFrameMs << " ms"
                      << " | Draws: " << stats.drawCalls
                      << " | " << (renderConfig.shadingMode == ShadingMode::PBR ? "Realistic" : "Stylized")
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
