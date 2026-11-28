#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "renderer/Camera.hpp"
#include "renderer/RenderConfig.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Scene.hpp"
#include "renderer/ThreadPool.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    struct BenchResult
    {
        std::size_t threads = 1;
        double sceneUpdateMs = 0.0;
        double cullAndPrepMs = 0.0;
        double cpuWorkloadMs = 0.0;
        double wallFrameMs = 0.0;
        double fps = 0.0;
        std::size_t visibleItems = 0;
        std::size_t shadowItems = 0;
        std::vector<std::uint8_t> framebuffer;
        glm::mat4 sampleTransform{1.0f};
    };

    BenchResult runBenchmark(
        Renderer& renderer,
        GLFWwindow* window,
        int width,
        int height,
        std::size_t objectCount,
        int measureFrames,
        std::size_t threadCount
    )
    {
        ThreadPool pool(threadCount);
        renderer.setThreadPool(threadCount > 1 ? &pool : nullptr);

        Camera camera(glm::vec3(0.0f, 0.0f, 20.0f));
        RenderConfig config = RenderConfig::realisticPreset();

        Scene scene;
        scene.loadBenchmarkScene(objectCount);

        for (int i = 0; i < 5; ++i)
        {
            scene.update(static_cast<float>(i) * 0.016f, threadCount > 1 ? &pool : nullptr);
            renderer.render(scene, camera, config, width, height);
            glfwSwapBuffers(window);
        }

        double sumUpdateMs = 0.0;
        double sumCullMs = 0.0;
        double sumWallMs = 0.0;
        std::size_t visibleItems = 0;
        std::size_t shadowItems = 0;

        using Clock = std::chrono::steady_clock;
        for (int i = 0; i < measureFrames; ++i)
        {
            const float simTime = static_cast<float>(i + 5) * 0.016f;
            const auto frameStart = Clock::now();

            const auto updStart = Clock::now();
            scene.update(simTime, threadCount > 1 ? &pool : nullptr);
            const double updMs =
                std::chrono::duration<double, std::milli>(Clock::now() - updStart).count();

            renderer.render(scene, camera, config, width, height);
            glfwSwapBuffers(window);

            const double wallMs =
                std::chrono::duration<double, std::milli>(Clock::now() - frameStart).count();

            const RenderStats& stats = renderer.lastStats();
            sumUpdateMs += updMs;
            sumCullMs += stats.cullAndPrepMs;
            sumWallMs += wallMs;
            visibleItems = stats.visibleItems;
            shadowItems = stats.shadowItems;
        }

        // Render one deterministic check frame and read back framebuffer
        scene.update(1.5f, threadCount > 1 ? &pool : nullptr);
        renderer.render(scene, camera, config, width, height);
        glFinish();

        BenchResult result;
        result.threads = threadCount;
        const double n = static_cast<double>(measureFrames);
        result.sceneUpdateMs = sumUpdateMs / n;
        result.cullAndPrepMs = sumCullMs / n;
        result.cpuWorkloadMs = result.sceneUpdateMs + result.cullAndPrepMs;
        result.wallFrameMs = sumWallMs / n;
        result.fps = 1000.0 / result.wallFrameMs;
        result.visibleItems = visibleItems;
        result.shadowItems = shadowItems;
        result.sampleTransform = scene.items()[objectCount / 2].transform;

        result.framebuffer.resize(static_cast<std::size_t>(width * height * 3));
        glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, result.framebuffer.data());

        renderer.setThreadPool(nullptr);
        return result;
    }

    double maxPixelDiff(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b)
    {
        int maxDiff = 0;
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            const int d = std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
            if (d > maxDiff)
                maxDiff = d;
        }
        return static_cast<double>(maxDiff);
    }

    float maxMatDiff(const glm::mat4& a, const glm::mat4& b)
    {
        float maxDiff = 0.0f;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                maxDiff = std::max(maxDiff, std::abs(a[c][r] - b[c][r]));
        return maxDiff;
    }
}

int main(int argc, char* argv[])
{
    const std::size_t objectCount = (argc > 1) ? static_cast<std::size_t>(std::stoul(argv[1])) : 50000;
    const int measureFrames = (argc > 2) ? std::stoi(argv[2]) : 60;

    if (!glfwInit())
        return -1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    constexpr int width = 1280;
    constexpr int height = 720;
    GLFWwindow* window = glfwCreateWindow(width, height, "Multithreading Benchmark", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    if (!gladLoadGL(glfwGetProcAddress))
    {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }
    glfwSwapInterval(0);

    int exitCode = 0;
    {
        Renderer renderer(width, height, RENDERER_ASSET_DIR);

        const std::vector<std::size_t> threadCounts = {1, 2, 4, 8};
        std::vector<BenchResult> results;
        results.reserve(threadCounts.size());

        for (std::size_t threads : threadCounts)
        {
            results.push_back(
                runBenchmark(renderer, window, width, height, objectCount, measureFrames, threads)
            );
        }

        const BenchResult& baseline = results.front();

        std::cout << "\nBenchmark: " << objectCount << " objects, "
                  << baseline.visibleItems << " visible, "
                  << measureFrames << " frames (" << width << "x" << height << ")\n";
        std::cout << "GL Renderer: " << glGetString(GL_RENDERER) << "\n\n";

        std::cout << std::left
                  << std::setw(9) << "Threads"
                  << std::setw(12) << "Update(ms)"
                  << std::setw(12) << "Cull(ms)"
                  << std::setw(14) << "CPUWork(ms)"
                  << std::setw(12) << "Frame(ms)"
                  << std::setw(10) << "FPS"
                  << std::setw(12) << "CPUSpeedup"
                  << std::setw(14) << "ScalingEff"
                  << "Consistency\n";

        for (const BenchResult& r : results)
        {
            const double speedup = baseline.cpuWorkloadMs / r.cpuWorkloadMs;
            const double efficiencyPct = (speedup / static_cast<double>(r.threads)) * 100.0;
            const double pxDiff = maxPixelDiff(baseline.framebuffer, r.framebuffer);
            const float matDiff = maxMatDiff(baseline.sampleTransform, r.sampleTransform);
            const bool consistent =
                (r.visibleItems == baseline.visibleItems) &&
                (r.shadowItems == baseline.shadowItems) &&
                (pxDiff == 0.0) &&
                (matDiff < 1e-6f);

            if (!consistent)
                exitCode = 1;

            const std::string effStr = [&]()
            {
                std::ostringstream oss;
                oss << std::fixed << std::setprecision(1) << efficiencyPct << "%";
                return oss.str();
            }();

            std::cout << std::fixed << std::setprecision(3)
                      << std::left
                      << std::setw(9) << r.threads
                      << std::setw(12) << r.sceneUpdateMs
                      << std::setw(12) << r.cullAndPrepMs
                      << std::setw(14) << r.cpuWorkloadMs
                      << std::setw(12) << r.wallFrameMs
                      << std::setw(10) << std::setprecision(1) << r.fps
                      << std::setw(12) << std::setprecision(2) << speedup
                      << std::setw(14) << effStr
                      << (consistent ? "PASS (exact)" : "FAIL")
                      << " (pxDiff=" << std::setprecision(0) << pxDiff << ")\n";
        }
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
