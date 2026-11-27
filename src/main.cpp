#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "renderer/Shader.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Camera.hpp"
#include "renderer/Model.hpp"
#include "renderer/ShadowMap.hpp"
#include "renderer/RenderConfig.hpp"
#include "renderer/PostProcessor.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace
{
    struct InputState
    {
        Camera* camera = nullptr;
        bool firstMouse = true;
        double lastX = 0.0;
        double lastY = 0.0;
    };

    struct PointLightData
    {
        glm::vec3 position;
        glm::vec3 color;
        float intensity;
    };

    void framebufferSizeCallback(GLFWwindow*, int width, int height)
    {
        glViewport(0, 0, width, height);
    }

    void mouseCallback(GLFWwindow* window, double xpos, double ypos)
    {
        auto* state = static_cast<InputState*>(
            glfwGetWindowUserPointer(window)
        );

        if (!state || !state->camera)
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
        auto* state = static_cast<InputState*>(
            glfwGetWindowUserPointer(window)
        );

        if (state && state->camera)
            state->camera->processMouseScroll(static_cast<float>(yOffset));
    }

    void processInput(
        GLFWwindow* window,
        Camera& camera,
        RenderConfig& config,
        float deltaTime
    )
    {
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Forward, deltaTime);

        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Backward, deltaTime);

        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Left, deltaTime);

        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
            camera.processKeyboard(CameraMovement::Right, deltaTime);

        if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS)
            config = RenderConfig::realisticPreset();

        if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS)
            config = RenderConfig::stylizedPreset();

        if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS)
            config.exposure = std::max(0.1f, config.exposure - deltaTime);

        if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS)
            config.exposure = std::min(5.0f, config.exposure + deltaTime);
    }

    void configureLighting(
        const Shader& shader,
        const RenderConfig& config,
        const std::vector<PointLightData>& lights
    )
    {
        shader.setInt("uShadingMode", static_cast<int>(config.shadingMode));
        shader.setInt("uToonBands", config.toonBands);
        shader.setFloat("uBloomThreshold", config.bloomThreshold);

        shader.setVec3(
            "directionalLight.direction",
            glm::vec3(-0.3f, -1.0f, -0.2f)
        );
        shader.setVec3("directionalLight.color", glm::vec3(1.0f, 0.96f, 0.9f));
        shader.setFloat("directionalLight.intensity", 2.5f);

        shader.setInt("numPointLights", static_cast<int>(lights.size()));

        for (std::size_t i = 0; i < lights.size(); ++i)
        {
            const std::string prefix =
                "pointLights[" + std::to_string(i) + "].";

            shader.setVec3(prefix + "position", lights[i].position);
            shader.setVec3(prefix + "color", lights[i].color);
            shader.setFloat(prefix + "intensity", lights[i].intensity);
        }
    }

    void applyMaterial(const Shader& shader, const MaterialParams& mat, bool hasAlbedoMap)
    {
        shader.setVec3("uAlbedo", mat.albedo);
        shader.setFloat("uMetallic", mat.metallic);
        shader.setFloat("uRoughness", mat.roughness);
        shader.setFloat("uAO", mat.ao);
        shader.setVec3("uRimColor", mat.rimColor);
        shader.setFloat("uRimStrength", mat.rimStrength);
        shader.setInt("uHasAlbedoMap", hasAlbedoMap ? 1 : 0);
        shader.setInt("uAlbedoMap", 0);
    }
}

int main(int argc, char* argv[])
{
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
        1280, 720, "OpenGL Renderer", nullptr, nullptr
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
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);

    std::cout << "GL Renderer: " << glGetString(GL_RENDERER) << '\n';
    std::cout << "Framebuffer: " << width << "x" << height << '\n';

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    Camera camera(glm::vec3(0.0f, 0.0f, 5.0f));

    InputState inputState;
    inputState.camera = &camera;

    glfwSetWindowUserPointer(window, &inputState);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    int exitCode = 0;

    try
    {
        const std::string shaderDirectory =
            std::string(RENDERER_ASSET_DIR) + "/shaders/";

        Shader sceneShader(
            shaderDirectory + "scene.vert",
            shaderDirectory + "scene.frag"
        );

        Shader depthShader(
            shaderDirectory + "depth.vert",
            shaderDirectory + "depth.frag"
        );

        Shader outlineShader(
            shaderDirectory + "outline.vert",
            shaderDirectory + "outline.frag"
        );

        Shader blurShader(
            shaderDirectory + "fullscreen.vert",
            shaderDirectory + "blur.frag"
        );

        Shader postShader(
            shaderDirectory + "fullscreen.vert",
            shaderDirectory + "postprocess.frag"
        );

        ShadowMap shadowMap(1024);
        PostProcessor postProcessor(width, height);
        RenderConfig renderConfig = RenderConfig::realisticPreset();

        std::unique_ptr<Model> importedModel;
        if (argc > 1)
            importedModel = std::make_unique<Model>(argv[1]);

        const std::vector<PointLightData> pointLights = {
            {{ 2.0f,  1.5f,  2.0f}, {1.0f, 0.25f, 0.18f}, 6.0f},
            {{-2.0f,  1.0f,  1.0f}, {0.2f, 0.45f, 1.0f},  6.0f},
            {{ 0.0f,  2.5f, -3.0f}, {0.25f, 1.0f, 0.45f}, 5.0f},
            {{ 2.0f, -1.5f, -2.0f}, {1.0f, 0.65f, 0.2f},  5.0f}
        };

        std::vector<Vertex> vertices = {
            {{-0.5f,-0.5f, 0.5f}, {-1,-1, 1}, {0,0}},
            {{ 0.5f,-0.5f, 0.5f}, { 1,-1, 1}, {1,0}},
            {{ 0.5f, 0.5f, 0.5f}, { 1, 1, 1}, {1,1}},
            {{-0.5f, 0.5f, 0.5f}, {-1, 1, 1}, {0,1}},
            {{-0.5f,-0.5f,-0.5f}, {-1,-1,-1}, {0,0}},
            {{ 0.5f,-0.5f,-0.5f}, { 1,-1,-1}, {1,0}},
            {{ 0.5f, 0.5f,-0.5f}, { 1, 1,-1}, {1,1}},
            {{-0.5f, 0.5f,-0.5f}, {-1, 1,-1}, {0,1}}
        };

        for (Vertex& vertex : vertices)
            vertex.normal = glm::normalize(vertex.normal);

        const std::vector<unsigned int> indices = {
            0,1,2, 2,3,0,
            5,4,7, 7,6,5,
            4,0,3, 3,7,4,
            1,5,6, 6,2,1,
            3,2,6, 6,7,3,
            4,5,1, 1,0,4
        };

        Mesh cube(vertices, indices, {});

        const std::vector<glm::vec3> cubePositions = {
            { 0.0f,  0.0f,  0.0f},
            { 2.0f,  0.0f, -2.0f},
            {-2.0f,  0.0f, -2.0f},
            { 0.0f,  2.0f, -4.0f},
            { 0.0f, -2.0f, -4.0f}
        };

        const std::vector<MaterialParams> cubeMaterials = {
            {{0.85f, 0.25f, 0.2f}, 0.0f, 0.25f, 1.0f, {1.0f, 0.9f, 0.7f}, 0.4f},
            {{0.9f,  0.75f, 0.3f}, 0.9f, 0.2f,  1.0f, {1.0f, 0.95f, 0.8f}, 0.4f},
            {{0.25f, 0.55f, 0.9f}, 0.1f, 0.65f, 1.0f, {0.7f, 0.9f, 1.0f}, 0.4f},
            {{0.8f,  0.8f,  0.85f}, 1.0f, 0.15f, 1.0f, {1.0f, 1.0f, 1.0f}, 0.4f},
            {{0.3f,  0.8f,  0.45f}, 0.0f, 0.85f, 1.0f, {0.8f, 1.0f, 0.85f}, 0.4f}
        };

        const MaterialParams modelMaterial;

        const glm::vec3 lightDirection =
            glm::normalize(glm::vec3(-0.3f, -1.0f, -0.2f));

        const glm::mat4 lightProjection = glm::ortho(
            -12.0f, 12.0f,
            -12.0f, 12.0f,
            1.0f, 30.0f
        );

        const glm::mat4 lightView = glm::lookAt(
            -lightDirection * 15.0f,
            glm::vec3(0.0f),
            glm::vec3(0.0f, 1.0f, 0.0f)
        );

        const glm::mat4 lightSpaceMatrix = lightProjection * lightView;

        auto drawGeometry = [&](const Shader& activeShader, bool bindMaterials, float frameTime)
        {
            if (importedModel)
            {
                if (bindMaterials)
                    applyMaterial(activeShader, modelMaterial, true);
                activeShader.setMat4("uModel", glm::mat4(1.0f));
                importedModel->draw(activeShader);
            }
            else
            {
                for (std::size_t i = 0; i < cubePositions.size(); ++i)
                {
                    if (bindMaterials)
                        applyMaterial(activeShader, cubeMaterials[i], false);

                    glm::mat4 modelMatrix(1.0f);
                    modelMatrix = glm::translate(modelMatrix, cubePositions[i]);

                    const float angle =
                        20.0f * static_cast<float>(i) + frameTime * 30.0f;

                    modelMatrix = glm::rotate(
                        modelMatrix,
                        glm::radians(angle),
                        glm::vec3(0.5f, 1.0f, 0.0f)
                    );

                    activeShader.setMat4("uModel", modelMatrix);
                    cube.draw(activeShader);
                }
            }
        };

        float lastFrame = 0.0f;

        while (!glfwWindowShouldClose(window))
        {
            const float currentFrame = static_cast<float>(glfwGetTime());
            const float deltaTime = currentFrame - lastFrame;
            lastFrame = currentFrame;

            glfwPollEvents();
            processInput(window, camera, renderConfig, deltaTime);

            glfwGetFramebufferSize(window, &width, &height);
            if (width == 0 || height == 0)
            {
                glfwSwapBuffers(window);
                continue;
            }

            postProcessor.resize(width, height);

            shadowMap.begin(lightSpaceMatrix);
            glEnable(GL_DEPTH_TEST);
            glCullFace(GL_FRONT);

            depthShader.use();
            depthShader.setMat4("uLightSpace", lightSpaceMatrix);
            drawGeometry(depthShader, false, currentFrame);

            shadowMap.end(width, height);
            glCullFace(GL_BACK);

            postProcessor.beginScenePass();

            const glm::mat4 projection = glm::perspective(
                glm::radians(camera.getZoom()),
                static_cast<float>(width) / static_cast<float>(height),
                0.1f,
                100.0f
            );

            const glm::mat4 view = camera.getViewMatrix();
            const glm::vec3 cameraPosition = glm::vec3(glm::inverse(view)[3]);

            sceneShader.use();
            sceneShader.setMat4("uView", view);
            sceneShader.setMat4("uProjection", projection);
            sceneShader.setMat4("uLightSpace", lightSpaceMatrix);
            sceneShader.setVec3("viewPos", cameraPosition);
            configureLighting(sceneShader, renderConfig, pointLights);

            sceneShader.setInt("shadowMap", 4);
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, shadowMap.depthTexture());
            glActiveTexture(GL_TEXTURE0);

            if (renderConfig.enableOutlines)
            {
                glEnable(GL_STENCIL_TEST);
                glStencilFunc(GL_ALWAYS, 1, 0xFF);
                glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
                glStencilMask(0xFF);
            }

            drawGeometry(sceneShader, true, currentFrame);

            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, 0);
            glActiveTexture(GL_TEXTURE0);

            if (renderConfig.enableOutlines)
            {
                glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
                glStencilMask(0x00);
                glCullFace(GL_FRONT);

                outlineShader.use();
                outlineShader.setMat4("uView", view);
                outlineShader.setMat4("uProjection", projection);
                outlineShader.setFloat("uOutlineWidth", renderConfig.outlineWidth);
                outlineShader.setVec3("uOutlineColor", renderConfig.outlineColor);
                drawGeometry(outlineShader, false, currentFrame);

                glCullFace(GL_BACK);
                glStencilMask(0xFF);
                glDisable(GL_STENCIL_TEST);
            }

            postProcessor.endScenePassAndRender(renderConfig, blurShader, postShader);

            glfwSwapBuffers(window);
        }
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Renderer error: " << exception.what() << '\n';
        exitCode = -1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
