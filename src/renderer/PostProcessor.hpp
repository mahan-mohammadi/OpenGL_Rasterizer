#pragma once

#include <glad/gl.h>
#include "RenderConfig.hpp"
#include "Shader.hpp"

#include <string>

class PostProcessor {
public:
    PostProcessor(int width, int height);
    ~PostProcessor();

    PostProcessor(const PostProcessor&) = delete;
    PostProcessor& operator=(const PostProcessor&) = delete;
    PostProcessor(PostProcessor&& other) noexcept;
    PostProcessor& operator=(PostProcessor&& other) noexcept;

    void resize(int width, int height);
    void beginScenePass() const;
    void endScenePassAndRender(
        const RenderConfig& config,
        const Shader& blurShader,
        const Shader& postShader,
        const Shader& fxaaShader,
        GLuint shadowDepthTexture = 0,
        GLuint aoTexture = 0
    ) const;

    GLuint sceneFramebuffer() const { return m_hdrFbo; }
    GLuint sceneColorTexture() const { return m_colorBuffers[0]; }
    GLuint sceneBrightTexture() const { return m_colorBuffers[1]; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    bool validate(std::string* outReason = nullptr) const;

private:
    void createResources();
    void destroyResources();

    int m_width = 0;
    int m_height = 0;
    int m_bloomWidth = 0;
    int m_bloomHeight = 0;

    GLuint m_hdrFbo = 0;
    GLuint m_colorBuffers[2] = {0, 0};
    GLuint m_rboDepth = 0;

    GLuint m_pingpongFbo[2] = {0, 0};
    GLuint m_pingpongBuffers[2] = {0, 0};

    static constexpr int PyramidLevels = 6;
    GLuint m_pyramidFbo[PyramidLevels]{};
    GLuint m_pyramidTex[PyramidLevels]{};

    GLuint m_displayFbo = 0;
    GLuint m_displayTexture = 0;
    GLuint m_fullscreenVao = 0;
};
