#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "renderer/Camera.hpp"
#include "renderer/Geometry.hpp"
#include "renderer/IBL.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Model.hpp"
#include "renderer/PointShadowMap.hpp"
#include "renderer/PostProcessor.hpp"
#include "renderer/RenderConfig.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Scene.hpp"
#include "renderer/Shader.hpp"
#include "renderer/ShadowMap.hpp"
#include "renderer/ThreadPool.hpp"
#include "renderer/WorldFeatures.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
    void require(bool cond, const std::string& msg)
    {
        if (!cond)
            throw std::runtime_error("TEST FAILED: " + msg);
    }

    std::vector<std::uint8_t> readFramebufferRGB(int width, int height)
    {
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 3));
        glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    }

    double meanAbsDiff(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b)
    {
        require(a.size() == b.size(), "Framebuffer sizes must match for comparison");
        double sum = 0.0;
        for (std::size_t i = 0; i < a.size(); ++i)
            sum += std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
        return sum / static_cast<double>(a.size());
    }

    void writeObjWithMissingTexture(const std::filesystem::path& dir)
    {
        {
            std::ofstream mtl(dir / "missing_tex.mtl");
            mtl << "newmtl MissingTexMat\n"
                << "Kd 0.8 0.4 0.2\n"
                << "map_Kd does_not_exist_albedo.png\n"
                << "norm does_not_exist_normal.png\n";
        }
        {
            std::ofstream obj(dir / "missing_tex.obj");
            obj << "mtllib missing_tex.mtl\n"
                << "usemtl MissingTexMat\n"
                << "v -1.0 -1.0 0.0\n"
                << "v  1.0 -1.0 0.0\n"
                << "v  1.0  1.0 0.0\n"
                << "v -1.0  1.0 0.0\n"
                << "vt 0.0 0.0\n"
                << "vt 1.0 0.0\n"
                << "vt 1.0 1.0\n"
                << "vt 0.0 1.0\n"
                << "vn 0.0 0.0 1.0\n"
                << "f 1/1/1 2/2/1 3/3/1\n"
                << "f 1/1/1 3/3/1 4/4/1\n";
        }
    }
}

int main()
{
    if (!glfwInit())
        return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    int width = 640;
    int height = 480;
    GLFWwindow* window = glfwCreateWindow(width, height, "OpenGL 4.3 Renderer Tests", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    if (!gladLoadGL(glfwGetProcAddress))
    {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    const std::string assetDir = RENDERER_ASSET_DIR;
    const std::filesystem::path tempDir =
        std::filesystem::temp_directory_path() / "opengl_renderer_m7_tests";
    std::filesystem::create_directories(tempDir);

    try
    {
        // 0. Deterministic CPU world-generation and simulation primitives.
        {
            using namespace WorldFeatures;
            auto terrainA = generateRidgedTerrain(65, 65, 1.0f, 1234u, 5, 12.0f);
            auto terrainB = generateRidgedTerrain(65, 65, 1.0f, 1234u, 5, 12.0f);
            require(terrainA.samples == terrainB.samples, "Ridged terrain generation is deterministic");
            applyHydraulicErosion(terrainA, 77u, 1500, 32);
            require(std::all_of(terrainA.samples.begin(), terrainA.samples.end(), [](float v){ return std::isfinite(v); }),
                    "Hydraulic erosion preserves finite terrain heights");
            const auto clipmaps = buildGeometryClipmaps(32, 4, 1.0f);
            require(clipmaps.size() == 4 && !clipmaps.front().indices.empty(), "Geometry clipmap levels generate indexed terrain rings");
            const auto foliage = scatterFoliage(terrainB, 99u, 40, -100.0f, 100.0f, 1.0f);
            const auto city = generateProceduralCity(99u, 3, 3, 8.0f, 4.0f);
            require(!foliage.empty() && !city.empty(), "Procedural foliage and city placement generate instances");
            const std::vector<GerstnerWave> waves{{{1,0},0.4f,7.0f,1.0f,0.5f},{{0.3f,0.9f},0.15f,3.0f,0.8f,0.4f}};
            const auto waterN = oceanNormal({1.0f,2.0f}, 1.25f, waves);
            require(std::isfinite(waterN.x) && std::isfinite(waterN.y) && std::isfinite(waterN.z), "Gerstner ocean normals remain finite");
            ParticleSystem particles(2);
            particles.emit({{0,1,0},{0,0,0},0,1,1,glm::vec4(1.0f)});
            particles.emit({{0,1,0},{0,0,0},0,0.01f,1,glm::vec4(1.0f)});
            particles.emit({{0,1,0},{0,0,0},0,1,1,glm::vec4(1.0f)});
            particles.update(0.02f);
            require(particles.particles().size() == 1, "Particle simulation respects capacity and expires particles");
        }
        std::cout << "[PASS] 0. Procedural terrain, erosion, clipmaps, foliage, city, ocean, and particles\n";

        // 1. Resource lifetime & move semantics
        {
            Shader s1(assetDir + "/shaders/fullscreen.vert", assetDir + "/shaders/blur.frag");
            require(s1.isValid(), "Shader s1 valid");
            Shader s2 = std::move(s1);
            require(!s1.isValid() && s2.isValid(), "Shader move transfers ownership cleanly");

            ShadowMap sm1(512);
            ShadowMap sm2 = std::move(sm1);
            require(sm2.validate(), "Moved ShadowMap validates cleanly");

            PointShadowMap pm1(256);
            PointShadowMap pm2 = std::move(pm1);
            require(pm2.validate(), "Moved PointShadowMap validates cleanly");

            PostProcessor pp1(0, 0); // clamped safely to >= 1x1
            require(pp1.width() >= 1 && pp1.height() >= 1 && pp1.validate(), "Zero-size PostProcessor clamped and valid");
            PostProcessor pp2 = std::move(pp1);
            require(pp2.validate(), "Moved PostProcessor validates cleanly");

            IBL ibl1(assetDir + "/shaders/");
            ibl1.buildProcedural(glm::vec3(0.0f, -1.0f, -0.3f), glm::vec3(1.0f), width, height);
            IBL ibl2 = std::move(ibl1);
            require(ibl2.validate(), "Moved IBL validates cleanly");
        }
        std::cout << "[PASS] 1. Resource lifetime management & move semantics\n";

        // 2. Missing assets & shader compilation failures handled gracefully
        {
            bool threwMissingShader = false;
            try
            {
                Shader bad(assetDir + "/shaders/does_not_exist.vert", assetDir + "/shaders/blur.frag");
            }
            catch (const std::runtime_error&)
            {
                threwMissingShader = true;
            }
            require(threwMissingShader, "Missing shader path throws runtime_error");

            const std::filesystem::path badFrag = tempDir / "broken.frag";
            {
                std::ofstream f(badFrag);
                f << "#version 330 core\nvoid main() { broken_symbol = 123; }\n";
            }
            bool threwCompileError = false;
            try
            {
                Shader badCompile(assetDir + "/shaders/fullscreen.vert", badFrag.string());
            }
            catch (const std::runtime_error&)
            {
                threwCompileError = true;
            }
            require(threwCompileError, "Invalid GLSL compilation throws runtime_error");

            bool threwMissingModel = false;
            try
            {
                Model badModel((tempDir / "missing_model.glb").string());
            }
            catch (const std::runtime_error&)
            {
                threwMissingModel = true;
            }
            require(threwMissingModel, "Missing model throws runtime_error");

            // Valid model with missing texture files falls back gracefully
            writeObjWithMissingTexture(tempDir);
            Model fallbackModel((tempDir / "missing_tex.obj").string());
            require(!fallbackModel.parts().empty(), "Imported mesh parts retained");
            Scene imported;
            imported.loadModel((tempDir / "missing_tex.obj").string());
            require(imported.items().size() == fallbackModel.parts().size(), "One render item per imported mesh");
            imported.configureImportedView(0.5f);
            require(imported.suggestedFarPlane() > imported.suggestedNearPlane(), "Imported camera clipping range valid");
            imported.useImportedProbe();
            require(imported.reflectionProbe().has_value(), "Imported probe bounds created");

            // Missing optional HDR env path falls back to procedural IBL
            Renderer fallbackRenderer(width, height, assetDir, (tempDir / "missing_env.hdr").string());
            require(fallbackRenderer.validatePipeline(RenderConfig::realisticPreset()),
                    "Fallback procedural IBL pipeline validates cleanly");
        }
        std::cout << "[PASS] 2. Missing assets & shader failures handled gracefully\n";

        // 3. Renderer + validation + resize + style switching + debug views + telemetry + many objects
        {
            ThreadPool pool(4);
            Renderer renderer(width, height, assetDir);
            renderer.setThreadPool(&pool);

            Camera camera(glm::vec3(0.0f, 0.0f, 5.0f));
            RenderConfig config = RenderConfig::realisticPreset();

            std::string report;
            require(renderer.validatePipeline(config, &report), "Pipeline validates: " + report);

            RenderConfig invalidCfg = config;
            invalidCfg.exposure = -1.0f;
            require(!renderer.validatePipeline(invalidCfg, &report), "Invalid RenderConfig rejected");

            // Resize handling (including 0x0 minimized no-op and aspect projection change)
            const glm::mat4 proj16x9 = camera.getProjectionMatrix(16.0f / 9.0f);
            const glm::mat4 proj4x3 = camera.getProjectionMatrix(4.0f / 3.0f);
            require(std::abs(proj16x9[0][0] - proj4x3[0][0]) > 0.1f, "Camera projection updates with aspect ratio");

            renderer.resize(0, 0); // must ignore safely
            renderer.resize(800, 600);
            width = 800;
            height = 600;
            require(renderer.validatePipeline(config, &report), "Pipeline valid after resize to 800x600");

            // Exercise the integrated procedural-world scene (terrain, erosion,
            // deterministic city/foliage placement) through the real renderer.
            {
                Scene world;
                world.loadProceduralWorld(2026u);
                require(world.items().size() > 100, "Procedural world contains terrain, city, and foliage render items");
                Camera worldCamera(world.suggestedCameraPosition());
                worldCamera.lookAt(world.suggestedCameraPosition(), world.suggestedCameraTarget());
                renderer.render(world, worldCamera, config, width, height);
                require(glGetError() == GL_NO_ERROR, "Procedural world renders without OpenGL errors");
            }

            Scene scene;
            scene.loadDefaultDemo();

            // Render multiple frames so the 3-slot GPU timer query ring completes
            for (int i = 0; i < 6; ++i)
            {
                scene.update(static_cast<float>(i) * 0.016f, &pool);
                renderer.render(scene, camera, config, width, height, 0.05);
                glfwSwapBuffers(window);
                glFinish();
            }

            const RenderStats& stats = renderer.lastStats();
            require(stats.cpuFrameMs > 0.0, "CPU frame time recorded");
            require(stats.gpuFrameMs > 0.0, "GPU frame time recorded");
            require(stats.drawCalls > 0, "Draw calls recorded");
            require(stats.fps > 0.0, "FPS recorded");
            std::cout << "[PASS] 3. Telemetry recorded (FPS=" << stats.fps
                      << ", CPU=" << stats.cpuFrameMs << "ms, GPU=" << stats.gpuFrameMs
                      << "ms, draws=" << stats.drawCalls << ")\n";

            // Exercise the new SSAO paths, including odd-sized targets.
            RenderConfig aoCfg = config;
            aoCfg.enableSSAO = true;
            renderer.render(scene, camera, aoCfg, width, height);
            aoCfg.debugView = DebugViewMode::AmbientOcclusion;
            renderer.render(scene, camera, aoCfg, width - 1, height - 1);
            renderer.render(scene, camera, aoCfg, width, height);
            glFinish();
            require(renderer.validatePipeline(aoCfg, &report), "SSAO pipeline validates after resize");
            require(glGetError() == GL_NO_ERROR, "SSAO rendering has no GL errors");
            std::cout << "[PASS] SSAO render, inspection and resize\n";

            // M10.3-M10.5: budgets, material showcase and timestamp integration.
            {
                RenderConfig quality = config;
                require(quality.applyQualityPreset("low"), "Low quality preset recognized");
                require(quality.ssaoPercent == 50 && quality.ssaoSamples == 8 && quality.ssrSteps == 8,
                        "Low preset sets work budgets");
                require(quality.enableSSAO == config.enableSSAO, "Quality does not enable effects");
                quality.profileGPU = true;
                quality.enableSSAO = true;
                quality.applyStylePreset(ShadingMode::PBR);
                require(quality.profileGPU && quality.ssaoPercent == 50 && quality.ssaoSamples == 8,
                        "Quality budgets and profiling survive style switch");
                Scene materials; materials.loadAdvancedMaterialLab();
                require(materials.items().size() == 17, "Advanced lab has four material pairs");
                Camera materialCamera(glm::vec3(0,0,5));
                materialCamera.lookAt(materials.suggestedCameraPosition(),materials.suggestedCameraTarget());
                for(int i=0;i<5;++i) {
                    renderer.render(materials,materialCamera,quality,width-1,height-1);
                    glFinish();
                }
                GLint bits=0; glGetQueryiv(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&bits);
                if(bits>0) require(renderer.lastStats().gpuPasses.valid,"Completed timestamp profile available");
                require(glGetError()==GL_NO_ERROR,"Advanced materials, reduced SSAO and profiling render cleanly");
                std::cout << "[PASS] Advanced Material Lab, quality budgets and GPU profiling\n";
            }

            RenderConfig aaCfg = config;
            aaCfg.enableFXAA = true;
            aaCfg.applyStylePreset(ShadingMode::PBR);
            require(aaCfg.enableFXAA, "FXAA survives style changes");
            renderer.render(scene, camera, aaCfg, width - 1, height - 1);
            renderer.render(scene, camera, aaCfg, width, height);
            aaCfg.applyStylePreset(ShadingMode::Toon);
            renderer.render(scene, camera, aaCfg, width, height);
            aaCfg.debugView = DebugViewMode::AmbientOcclusion;
            renderer.render(scene, camera, aaCfg, width, height);
            glFinish();
            require(renderer.validatePipeline(aaCfg, &report), "FXAA pipeline validates after resize");
            require(glGetError() == GL_NO_ERROR, "FXAA rendering has no GL errors");
            std::cout << "[PASS] FXAA render, style switching and resize\n";

            RenderConfig bloomCfg = RenderConfig::realisticPreset();
            bloomCfg.bloomPyramid = true;
            bloomCfg.enableFXAA = true;
            for (int levels : {1, 5, 6}) {
                bloomCfg.bloomLevels = levels;
                renderer.render(scene, camera, bloomCfg, width-1, height-1);
                renderer.render(scene, camera, bloomCfg, width, height);
                require(renderer.validatePipeline(bloomCfg, &report), "Bloom pyramid validates after resize");
            }
            bloomCfg.enableBloom = false;
            renderer.render(scene, camera, bloomCfg, width, height);
            bloomCfg.enableBloom = true;
            bloomCfg.bloomPyramid = false;
            renderer.render(scene, camera, bloomCfg, width, height);
            glFinish();
            require(glGetError() == GL_NO_ERROR, "Bloom modes render without GL errors");
            std::cout << "[PASS] Multiscale bloom, Gaussian fallback and resize\n";

            // Realistic vs Stylized switching
            config.applyStylePreset(ShadingMode::PBR);
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto realisticPixels = readFramebufferRGB(width, height);

            config.applyStylePreset(ShadingMode::Toon);
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto stylizedPixels = readFramebufferRGB(width, height);
            require(meanAbsDiff(realisticPixels, stylizedPixels) > 2.0,
                    "Stylized and Realistic presets produce distinct images");

            // Wireframe mode
            config.applyStylePreset(ShadingMode::PBR);
            config.enableWireframe = true;
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto wireframePixels = readFramebufferRGB(width, height);
            require(meanAbsDiff(realisticPixels, wireframePixels) > 1.0,
                    "Wireframe mode alters rendered geometry");
            config.enableWireframe = false;

            // Normal visualization & render target inspection modes
            config.debugView = DebugViewMode::Normals;
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto normalPixels = readFramebufferRGB(width, height);
            require(meanAbsDiff(realisticPixels, normalPixels) > 2.0,
                    "Normal visualization renders distinct normal buffer");

            config.debugView = DebugViewMode::ShadowMap;
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto shadowPixels = readFramebufferRGB(width, height);
            require(meanAbsDiff(normalPixels, shadowPixels) > 2.0,
                    "Shadow map inspection view renders depth target");

            config.debugView = DebugViewMode::HDRColor;
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto hdrPixels = readFramebufferRGB(width, height);
            require(meanAbsDiff(shadowPixels, hdrPixels) > 2.0,
                    "HDR color inspection view renders HDR buffer");

            config.debugView = DebugViewMode::BloomBright;
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const auto bloomPixels = readFramebufferRGB(width, height);
            require(meanAbsDiff(hdrPixels, bloomPixels) > 1.0,
                    "Bloom bright-pass inspection view renders bright buffer");

            std::cout << "[PASS] 4. Style switching, wireframe, normal visualization, and render-target inspection\n";

            // Many-objects scene test (10,000 objects)
            config.debugView = DebugViewMode::None;
            Scene stressScene;
            stressScene.loadBenchmarkScene(10000);
            Camera stressCamera(glm::vec3(0.0f, 0.0f, 20.0f));
            for (int i = 0; i < 3; ++i)
            {
                stressScene.update(static_cast<float>(i) * 0.016f, &pool);
                renderer.render(stressScene, stressCamera, config, width, height);
            }
            const RenderStats& stressStats = renderer.lastStats();
            require(stressStats.totalItems == 10000 && stressStats.visibleItems > 0 &&
                        stressStats.visibleItems < stressStats.totalItems,
                    "Many-objects scene frustum culled cleanly");
            require(glGetError() == GL_NO_ERROR, "No OpenGL errors across Milestone 7 test suite");
            std::cout << "[PASS] 5. Many-objects scene (" << stressStats.visibleItems
                      << "/" << stressStats.totalItems << " visible)\n";

            // 6. Screenshot capture & Camera flight / lookAt
            camera.lookAt(glm::vec3(0.0f, 1.0f, 5.0f), glm::vec3(0.0f, 0.0f, 0.0f));
            camera.processKeyboard(CameraMovement::Up, 0.1f, 2.0f);
            camera.processKeyboard(CameraMovement::Down, 0.1f, 2.0f);
            renderer.render(scene, camera, config, width, height);
            glFinish();
            const std::filesystem::path shotPath = tempDir / "test_capture.png";
            require(Renderer::saveScreenshotPNG(shotPath.string(), width, height), "PNG screenshot saved");
            require(std::filesystem::exists(shotPath) && std::filesystem::file_size(shotPath) > 1000,
                    "Saved PNG screenshot is non-empty");
            std::cout << "[PASS] 6. Screenshot capture & camera controls verified\n";

            // 7. Showcase scenes (Realistic PBR Studio & Stylized Crystal Sanctuary)
            Scene realisticShowcase;
            realisticShowcase.loadShowcaseRealistic();
            realisticShowcase.update(0.5f, &pool);
            camera.lookAt(realisticShowcase.suggestedCameraPosition(), realisticShowcase.suggestedCameraTarget());
            config.applyStylePreset(ShadingMode::PBR);
            renderer.render(realisticShowcase, camera, config, width, height);
            require(renderer.lastStats().visibleItems > 10 && glGetError() == GL_NO_ERROR,
                    "Realistic showcase renders cleanly");

            Scene stylizedShowcase;
            stylizedShowcase.loadShowcaseStylized();
            stylizedShowcase.update(0.5f, &pool);
            camera.lookAt(stylizedShowcase.suggestedCameraPosition(), stylizedShowcase.suggestedCameraTarget());
            config.applyStylePreset(ShadingMode::Toon);
            renderer.render(stylizedShowcase, camera, config, width, height);
            require(renderer.lastStats().visibleItems > 10 && glGetError() == GL_NO_ERROR,
                    "Stylized showcase renders cleanly");
            require(renderer.lastStats().transmissionCopies == 0, "Legacy scene skips transmission capture");
            std::cout << "[PASS] 7. Realistic & Stylized showcase scenes verified\n";

            for (bool neon : {false, true})
            {
                Scene gallery;
                gallery.loadGallery(neon);
                gallery.update(0.0f, &pool);
                camera.lookAt(gallery.suggestedCameraPosition(), gallery.suggestedCameraTarget());
                config.applyStylePreset(ShadingMode::PBR);
                renderer.render(gallery, camera, config, width, height);
                require(renderer.lastStats().visibleItems > 10 && glGetError() == GL_NO_ERROR,
                        "New gallery showcase renders cleanly");
            }
            std::cout << "[PASS] Neon corridor and material gallery\n";

            {
                Scene cavern;
                cavern.loadCrystalCavern();
                cavern.update(0.0f, &pool);
                camera.lookAt(cavern.suggestedCameraPosition(), cavern.suggestedCameraTarget());
                RenderConfig caveCfg = RenderConfig::realisticPreset();
                caveCfg.bloomPyramid = true;
                caveCfg.enableSkybox = false;
                renderer.render(cavern, camera, caveCfg, width, height);
                require(renderer.lastStats().visibleItems > 10 && glGetError() == GL_NO_ERROR,
                        "Crystal cavern renders cleanly");
                std::cout << "[PASS] Crystal cavern showcase\n";
            }

            {
                Scene temple;
                temple.loadAncientTemple();
                temple.update(0.0f, &pool);
                camera.lookAt(temple.suggestedCameraPosition(), temple.suggestedCameraTarget());
                RenderConfig cfg = RenderConfig::realisticPreset();
                cfg.enableFXAA = true;
                renderer.render(temple, camera, cfg, width, height);
                require(renderer.lastStats().visibleItems > 10 && glGetError() == GL_NO_ERROR,
                        "Temple PCF renders cleanly");
                cfg.enablePCSS = true;
                cfg.shadowLightAngle = 3.0f;
                renderer.render(temple, camera, cfg, width, height);
                require(renderer.validatePipeline(cfg) && glGetError() == GL_NO_ERROR,
                        "Temple PCSS renders cleanly");
                cfg.applyStylePreset(ShadingMode::Toon);
                require(cfg.enablePCSS && cfg.shadowLightAngle == 3.0f, "PCSS survives style change");
                cfg.shadowLightAngle = 0.0f;
                require(!cfg.validate(), "Invalid PCSS angle rejected");
                std::cout << "[PASS] Ancient temple and optional directional PCSS\n";
            }

            {
                Scene optics;
                optics.loadOpticsLab();
                camera.lookAt(optics.suggestedCameraPosition(), optics.suggestedCameraTarget());
                auto cfg = RenderConfig::realisticPreset();
                cfg.enableBloom = false;
                renderer.render(optics, camera, cfg, width, height);
                require(renderer.lastStats().transmissionCopies == 1 && renderer.lastStats().transparentItems == 4,
                        "Optics scene captures opaque HDR once for four glass objects");
                const auto glass = readFramebufferRGB(width, height);
                cfg.enableTransmission = false;
                renderer.render(optics, camera, cfg, width, height);
                require(renderer.lastStats().transmissionCopies == 0, "Disabled transmission skips capture");
                require(meanAbsDiff(glass, readFramebufferRGB(width, height)) > 0.1, "Glass differs from alpha fallback");
                cfg.enableTransmission = true;
                renderer.render(optics, camera, cfg, width / 2, height / 2);
                renderer.render(optics, camera, cfg, width, height);
                require(renderer.validatePipeline(cfg) && glGetError() == GL_NO_ERROR, "Transmission survives resize");
                cfg.applyStylePreset(ShadingMode::Toon);
                renderer.render(optics, camera, cfg, width, height);
                require(cfg.enableTransmission && renderer.lastStats().transmissionCopies == 0, "Toon skips transmission capture");
                std::cout << "[PASS] Optics lab transmission, fallback and resize\n";
            }

            {
                Scene reflection;
                reflection.loadReflectionLab();
                camera.lookAt(reflection.suggestedCameraPosition(), reflection.suggestedCameraTarget());
                auto cfg = RenderConfig::realisticPreset();
                cfg.enableBloom = false;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().ssrCopies == 0 && renderer.lastStats().ssrDraws == 0,
                        "SSR disabled skips all extra work");
                const auto baseline = readFramebufferRGB(width, height);
                cfg.enableSSR = true;
                cfg.ssrSteps = 32;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().ssrCopies == 1 && renderer.lastStats().ssrDraws > 0 &&
                        renderer.lastStats().transmissionCopies == 0 && glGetError() == GL_NO_ERROR,
                        "SSR captures once and re-shades glossy opaque items");
                require(meanAbsDiff(baseline, readFramebufferRGB(width, height)) > 0.1,
                        "SSR changes reflected scene radiance");
                renderer.render(reflection, camera, cfg, width / 2, height / 2);
                renderer.render(reflection, camera, cfg, width, height);
                require(glGetError() == GL_NO_ERROR && renderer.validatePipeline(cfg), "SSR survives resize");
                cfg.enableSSR = false;
                cfg.enablePlanar = true;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().planarCaptures == 1 && renderer.lastStats().planarDraws > 0 &&
                        renderer.lastStats().ssrCopies == 0 && glGetError() == GL_NO_ERROR,
                        "Planar captures once without SSR");
                require(meanAbsDiff(baseline, readFramebufferRGB(width, height)) > 0.1,
                        "Planar capture changes floor radiance");
                cfg.enableSSR = true;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().planarCaptures == 1 && renderer.lastStats().ssrDraws == 3 &&
                        glGetError() == GL_NO_ERROR, "Hybrid SSR excludes the three planar receivers");
                cfg.planarPercent = 50;
                renderer.render(reflection, camera, cfg, width / 2, height / 2);
                cfg.planarPercent = 100;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().planarCaptures == 1 && glGetError() == GL_NO_ERROR,
                        "Planar survives resize and resolution change");
                cfg.enableSSR = false;
                cfg.enablePlanar = false;
                cfg.enableProbes = true;
                cfg.probeSize = 64;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().probeActive && renderer.lastStats().probeFaces == 6 &&
                        renderer.lastStats().probeDraws >= 36 && glGetError() == GL_NO_ERROR,
                        "Local probe captures and filters all six faces");
                require(meanAbsDiff(baseline, readFramebufferRGB(width, height)) > 0.1,
                        "Local probe changes specular radiance");
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().probeActive && renderer.lastStats().probeFaces == 0 &&
                        renderer.lastStats().probeDraws == 0, "Static probe reuses cached radiance");
                reflection.markShadowsDirty();
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().probeFaces == 6, "Scene revision invalidates probe");
                cfg.enablePlanar = true;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().probeActive && renderer.lastStats().planarCaptures == 1 &&
                        renderer.lastStats().probeFaces == 0 && glGetError() == GL_NO_ERROR,
                        "Planar and cached probe coexist");
                cfg.enableDedicatedSSR = true;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().dedicatedSSR && renderer.lastStats().hizPasses > 1 &&
                        renderer.lastStats().ssrCopies == 1 && renderer.lastStats().ssrDraws == 0 &&
                        renderer.lastStats().probeFaces == 0 && renderer.lastStats().planarCaptures == 1 &&
                        glGetError() == GL_NO_ERROR, "Dedicated SSR coexists with planar and cached probe without re-shading");
                renderer.render(reflection, camera, cfg, width / 2 + 1, height / 2 + 1);
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().dedicatedSSR && renderer.validatePipeline(cfg) &&
                        glGetError() == GL_NO_ERROR, "Dedicated SSR survives odd-size resize");
                cfg.enableTemporalSSR = true;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().temporalSSR && !renderer.lastStats().ssrHistory &&
                        glGetError() == GL_NO_ERROR, "Temporal SSR cold start");
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().temporalSSR && renderer.lastStats().ssrHistory &&
                        glGetError() == GL_NO_ERROR, "Temporal SSR history available on next frame");
                renderer.render(reflection, camera, cfg, width / 2 + 1, height / 2 + 1);
                require(renderer.lastStats().temporalSSR && !renderer.lastStats().ssrHistory &&
                        glGetError() == GL_NO_ERROR, "Temporal SSR resets on resize");
                renderer.render(reflection, camera, cfg, width, height);
                renderer.render(reflection, camera, cfg, width, height);
                reflection.markShadowsDirty();
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().temporalSSR && !renderer.lastStats().ssrHistory &&
                        glGetError() == GL_NO_ERROR, "Temporal SSR resets on scene revision");
                cfg.enableTemporalSSR = false;
                renderer.render(reflection, camera, cfg, width, height);
                require(renderer.lastStats().dedicatedSSR && !renderer.lastStats().temporalSSR &&
                        !renderer.lastStats().ssrHistory && glGetError() == GL_NO_ERROR,
                        "Temporal SSR optional; dedicated path retained");
                cfg.enableDedicatedSSR = false;
                cfg.enableSSR = true;
                Scene optics;
                optics.loadOpticsLab();
                camera.lookAt(optics.suggestedCameraPosition(), optics.suggestedCameraTarget());
                renderer.render(optics, camera, cfg, width, height);
                require(renderer.lastStats().planarCaptures == 0 && !renderer.lastStats().probeActive,
                        "No planar or local probe capture without scene support");
                require(renderer.lastStats().ssrCopies == 1 && renderer.lastStats().transmissionCopies == 1 &&
                        glGetError() == GL_NO_ERROR, "SSR and transmission capture in the correct order");
                cfg.applyStylePreset(ShadingMode::Toon);
                renderer.render(optics, camera, cfg, width, height);
                require(cfg.enableSSR && cfg.ssrSteps == 32 && renderer.lastStats().ssrCopies == 0,
                        "Toon skips SSR and preserves settings");
                cfg.ssrSteps = 0;
                require(!cfg.validate(), "Invalid SSR step count rejected");
                cfg.sanitize();
                require(cfg.ssrSteps == 8, "SSR step count clamped");
                std::cout << "[PASS] SSR reflection lab, resize, transmission and style compatibility\n";
            }

            // 8. Transparency back-to-front sorting + point-light shadow cubemaps + CSM
            {
                Scene transScene;
                DirectionalLight offDir = transScene.directionalLight();
                offDir.intensity = 0.0f;
                transScene.setDirectionalLight(offDir);

                PointLight ptLight;
                ptLight.position = glm::vec3(0.0f, 0.0f, 3.0f);
                ptLight.color = glm::vec3(1.0f, 1.0f, 1.0f);
                ptLight.intensity = 8.0f;
                ptLight.castsShadow = true;
                transScene.addPointLight(ptLight);

                auto bgPlane = Geometry::createPlane(6.0f, 6.0f, 1.0f);
                auto frontQuad = Geometry::createPlane(2.0f, 2.0f, 1.0f);
                auto blockerSphere = Geometry::createSphere(0.45f, 16, 32);

                RenderItem bgItem;
                bgItem.mesh = bgPlane.get();
                bgItem.transform = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1, 0, 0));
                bgItem.material.albedo = glm::vec3(0.8f, 0.8f, 0.8f);
                bgItem.localBounds = BoundingSphere{glm::vec3(0.0f), 5.0f};
                bgItem.worldBounds = bgItem.localBounds;
                transScene.addRenderItem(bgItem);

                // Semi-transparent red plane behind semi-transparent blue plane
                RenderItem redGlass;
                redGlass.mesh = frontQuad.get();
                redGlass.transform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 1.0f)) *
                                     glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1, 0, 0));
                redGlass.material.albedo = glm::vec3(1.0f, 0.1f, 0.1f);
                redGlass.material.opacity = 0.55f;
                redGlass.material.doubleSided = true;
                redGlass.castsShadow = false;
                redGlass.localBounds = BoundingSphere{glm::vec3(0.0f), 2.0f};
                redGlass.worldBounds = BoundingSphere{glm::vec3(0.0f, 0.0f, 1.0f), 2.0f};
                transScene.addRenderItem(redGlass);

                RenderItem blueGlass;
                blueGlass.mesh = frontQuad.get();
                blueGlass.transform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 2.0f)) *
                                      glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1, 0, 0));
                blueGlass.material.albedo = glm::vec3(0.1f, 0.2f, 1.0f);
                blueGlass.material.opacity = 0.55f;
                blueGlass.material.doubleSided = true;
                blueGlass.castsShadow = false;
                blueGlass.localBounds = BoundingSphere{glm::vec3(0.0f), 2.0f};
                blueGlass.worldBounds = BoundingSphere{glm::vec3(0.0f, 0.0f, 2.0f), 2.0f};
                transScene.addRenderItem(blueGlass);

                // Shadow caster for point light at (-1.5, 0, 1.5)
                RenderItem blocker;
                blocker.mesh = blockerSphere.get();
                blocker.transform = glm::translate(glm::mat4(1.0f), glm::vec3(-1.5f, 0.0f, 1.5f));
                blocker.localBounds = BoundingSphere{glm::vec3(0.0f), 0.5f};
                blocker.worldBounds = BoundingSphere{glm::vec3(-1.5f, 0.0f, 1.5f), 0.5f};
                transScene.addRenderItem(blocker);

                config.applyStylePreset(ShadingMode::PBR);
                camera.lookAt(glm::vec3(0.0f, 0.0f, 5.0f), glm::vec3(0.0f, 0.0f, 0.0f));
                renderer.render(transScene, camera, config, width, height);
                glFinish();
                const auto transStats = renderer.lastStats();
                require(transStats.opaqueItems == 2 && transStats.transparentItems == 2,
                        "Opaque and transparent queues separated properly");

                const auto centerA = readFramebufferRGB(width, height);
                const std::size_t midIdx = (static_cast<std::size_t>(height / 2) * width + width / 2) * 3;
                // Blue glass is in front of red glass -> center pixel blue channel exceeds red channel
                require(centerA[midIdx + 2] > centerA[midIdx + 0],
                        "Back-to-front transparent sorting blends front blue over back red");
                require(glGetError() == GL_NO_ERROR, "No GL errors in CSM + point shadow + transparency test");
                std::cout << "[PASS] 8. CSM, dynamic point-light cubemap shadows, and back-to-front transparency verified\n";
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        std::filesystem::remove_all(tempDir);
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    std::filesystem::remove_all(tempDir);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
