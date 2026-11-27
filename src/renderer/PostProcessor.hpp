
#pragma once

#include <glad/gl.h>
#include "RenderConfig.hpp"
#include "Shader.hpp"

class PostProcessor {
public:
    PostProcessor(int width, int height);
    ~PostProcessor();

    PostProcessor(const PostProcessor&) = delete;
    PostProcessor& operator=(const PostProcessor&) = delete;

    void resize(int width, int height);
    void beginScenePass() const;
    void endScenePassAndRender(const RenderConfig& config, const Shader& blurShader, const Shader& postShader) const;

private:
    void createResources();
    void destroyResources();

    int m_width = 0;
    int m_height = 0;

    GLuint m_hdrFbo = 0;
    GLuint m_colorBuffers[2] = {0, 0};
    GLuint m_rboDepth = 0;

    GLuint m_pingpongFbo[2] = {0, 0};
    GLuint m_pingpongBuffers[2] = {0, 0};

    GLuint m_fullscreenVao = 0;
};
