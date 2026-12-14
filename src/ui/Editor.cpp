#include "Editor.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Scene.hpp"
#include "renderer/Camera.hpp"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <utility>

Editor::Editor(GLFWwindow* w) : window(w) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui::GetIO().IniFilename = nullptr;
    if (!ImGui_ImplGlfw_InitForOpenGL(w, true)) {
        ImGui::DestroyContext();
        throw std::runtime_error("ImGui GLFW initialization failed");
    }
    if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
        ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
        throw std::runtime_error("ImGui OpenGL initialization failed");
    }
}
Editor::~Editor() {
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
}
void Editor::begin(Scene& scene, Camera& camera, RenderConfig& cfg, const RenderStats& stats, int width, int height, bool captured) {
    ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
    if (captured) return;
    ImGui::SetNextWindowSize(ImVec2(365,650), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(12,12), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Rasterizer | Scene editor")) {
        ImGui::TextUnformatted("F10: switch editor / fly camera");
        ImGui::TextUnformatted("F12: clean scene screenshot");
        ImGui::Text("%.1f FPS | CPU %.2f ms | GPU %.2f ms", stats.fps, stats.cpuFrameMs, stats.gpuFrameMs);
        ImGui::Text("Visible: %zu / %zu | Draws: %llu", stats.visibleItems, stats.totalItems, static_cast<unsigned long long>(stats.drawCalls));
        if (ImGui::CollapsingHeader("Scene", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::InputText("Model path", path.data(), path.size());
            // Construct a replacement first; an import failure leaves the old scene intact.
            if (ImGui::Button("Load model")) {
                try {
                    Scene replacement; replacement.loadModel(path.data());
                    replacement.configureImportedView(float(width)/std::max(height,1));
                    if (cfg.enableProbes) replacement.useImportedProbe();
                    scene.replaceWith(std::move(replacement));
                    camera.lookAt(scene.suggestedCameraPosition(),scene.suggestedCameraTarget());
                    camera.setMovementSpeed(std::max(.1f,glm::length(scene.suggestedCameraPosition()-scene.suggestedCameraTarget())*.6f));
                    status="Model loaded";
                } catch (const std::exception& e) { status=e.what(); }
            }
            if (ImGui::Button("Frame scene")) camera.lookAt(scene.suggestedCameraPosition(),scene.suggestedCameraTarget());
            if (!status.empty()) ImGui::TextWrapped("%s",status.c_str());
            if (ImGui::TreeNode("Downloaded assets")) {
                const char* names[]={"Sponza/glTF/Sponza.gltf","CarConcept/glTF-Binary/CarConcept.glb","AntiqueCamera/glTF/AntiqueCamera.gltf","ToyCar/glTF-Binary/ToyCar.glb"};
                for (auto name:names) {
                    auto file=std::filesystem::path(RENDERER_ASSET_DIR)/"external/khronos/Models"/name;
                    if (ImGui::Selectable(name)) {
                        auto value=file.string();
                        if (value.size()<path.size()) { path.fill(0); std::copy(value.begin(),value.end(),path.begin()); }
                    }
                }
                ImGui::TreePop();
            }
        }
        if (ImGui::CollapsingHeader("Lighting and camera", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Exposure",&cfg.exposure,.05f,5.f);
            ImGui::SliderFloat("IBL",&cfg.iblIntensity,0.f,3.f);
            auto sun=scene.directionalLight();
            if (ImGui::SliderFloat("Sun intensity",&sun.intensity,0.f,10.f)) scene.setDirectionalLight(sun);
            ImGui::Checkbox("Skybox",&cfg.enableSkybox);
            if (ImGui::Button("PBR")) cfg.applyStylePreset(ShadingMode::PBR);
            ImGui::SameLine(); if (ImGui::Button("Toon")) cfg.applyStylePreset(ShadingMode::Toon);
        }
        if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
            for (auto name:{"low","medium","high","ultra"}) { if (ImGui::Button(name)) cfg.applyQualityPreset(name); if (std::string(name)!="ultra") ImGui::SameLine(); }
            ImGui::Checkbox("SSAO",&cfg.enableSSAO); ImGui::SliderInt("AO samples",&cfg.ssaoSamples,4,16);
            ImGui::Checkbox("FXAA",&cfg.enableFXAA); ImGui::Checkbox("PCSS",&cfg.enablePCSS);
            ImGui::Checkbox("Bloom",&cfg.enableBloom); ImGui::SliderFloat("Bloom strength",&cfg.bloomStrength,0.f,1.f);
            ImGui::Checkbox("Transmission",&cfg.enableTransmission);
            ImGui::Checkbox("Planar reflections",&cfg.enablePlanar); ImGui::SliderInt("Planar resolution %",&cfg.planarPercent,25,100);
            if (ImGui::Checkbox("Local probes",&cfg.enableProbes) && cfg.enableProbes && !scene.reflectionProbe()) scene.useImportedProbe();
            int mode=cfg.enableTemporalSSR?3:cfg.enableDedicatedSSR?2:cfg.enableSSR?1:0;
            if (ImGui::Combo("SSR",&mode,"Off\0Legacy\0Hi-Z\0Temporal\0")) { cfg.enableSSR=mode==1; cfg.enableDedicatedSSR=mode>=2; cfg.enableTemporalSSR=mode==3; }
            ImGui::SliderInt("SSR steps",&cfg.ssrSteps,8,64);
            int view=int(cfg.debugView);
            if (ImGui::Combo("Debug view",&view,"Final\0Normals\0Shadow\0HDR\0Bloom\0AO\0")) cfg.debugView=static_cast<DebugViewMode>(view);
            ImGui::Checkbox("Wireframe",&cfg.enableWireframe);
        }
        if (ImGui::CollapsingHeader("GPU profiler")) {
            ImGui::Checkbox("Profile GPU",&cfg.profileGPU);
            if (stats.gpuPasses.valid) for (int i=0;i<GpuProfiler::Count;++i) {
                ImGui::Text("%s: %.2f ms",GpuProfiler::names[i],stats.gpuPasses.ms[i]);
                ImGui::ProgressBar(float(std::min(1.0,stats.gpuPasses.ms[i]/std::max(stats.gpuFrameMs,.001))),ImVec2(-1,5),"");
            } else ImGui::TextUnformatted("No GPU sample yet");
        }
        if (ImGui::Button("Quit")) glfwSetWindowShouldClose(window,GLFW_TRUE);
    }
    ImGui::End();
}
void Editor::draw() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
