#include "IBL.hpp"
#include "GLResource.hpp"
#include "HdrImage.hpp"
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <memory>

#include <glm/gtc/matrix_transform.hpp>
#include <stb_image.h>

#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace
{
    constexpr unsigned int ENV_SIZE = 512;
    constexpr unsigned int IRRADIANCE_SIZE = 32;
    constexpr unsigned int PREFILTER_SIZE = 128;
    constexpr unsigned int PREFILTER_MIP_LEVELS = 5;
    constexpr unsigned int BRDF_LUT_SIZE = 512;

    std::array<glm::mat4, 6> captureViews()
    {
        return {
            glm::lookAt(glm::vec3(0.0f), glm::vec3( 1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f))
        };
    }

    GLuint createCubemapTexture(unsigned int size, bool mipmapped)
    {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_CUBE_MAP, tex);

        for (unsigned int i = 0; i < 6; ++i)
        {
            glTexImage2D(
                GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
                0,
                GL_RGBA16F,
                static_cast<GLsizei>(size),
                static_cast<GLsizei>(size),
                0,
                GL_RGBA,
                GL_FLOAT,
                nullptr
            );
        }

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(
            GL_TEXTURE_CUBE_MAP,
            GL_TEXTURE_MIN_FILTER,
            mipmapped ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR
        );
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        if (mipmapped)
            glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        return tex;
    }
}

IBL::IBL(const std::string& shaderDirectory)
    : m_shaderDir(shaderDirectory),
      m_skyboxShader(shaderDirectory + "skybox.vert", shaderDirectory + "skybox.frag")
{
    createUnitCube();
    glGenVertexArrays(1, &m_fullscreenVAO);
}

IBL::~IBL()
{
    destroyResources();

    if (m_cubeVAO)
        glDeleteVertexArrays(1, &m_cubeVAO);
    if (m_cubeVBO)
        glDeleteBuffers(1, &m_cubeVBO);
    if (m_fullscreenVAO)
        glDeleteVertexArrays(1, &m_fullscreenVAO);
}

IBL::IBL(IBL&& other) noexcept
    : m_shaderDir(std::move(other.m_shaderDir)),
      m_skyboxShader(std::move(other.m_skyboxShader)),
      m_cubeVAO(std::exchange(other.m_cubeVAO, 0)),
      m_cubeVBO(std::exchange(other.m_cubeVBO, 0)),
      m_fullscreenVAO(std::exchange(other.m_fullscreenVAO, 0)),
      m_envCubemap(std::exchange(other.m_envCubemap, 0)),
      m_irradianceMap(std::exchange(other.m_irradianceMap, 0)),
      m_prefilterMap(std::exchange(other.m_prefilterMap, 0)),
      m_brdfLUT(std::exchange(other.m_brdfLUT, 0))
{
}

IBL& IBL::operator=(IBL&& other) noexcept
{
    if (this != &other)
    {
        destroyResources();
        if (m_cubeVAO)
            glDeleteVertexArrays(1, &m_cubeVAO);
        if (m_cubeVBO)
            glDeleteBuffers(1, &m_cubeVBO);
        if (m_fullscreenVAO)
            glDeleteVertexArrays(1, &m_fullscreenVAO);

        m_shaderDir = std::move(other.m_shaderDir);
        m_skyboxShader = std::move(other.m_skyboxShader);
        m_cubeVAO = std::exchange(other.m_cubeVAO, 0);
        m_cubeVBO = std::exchange(other.m_cubeVBO, 0);
        m_fullscreenVAO = std::exchange(other.m_fullscreenVAO, 0);
        m_envCubemap = std::exchange(other.m_envCubemap, 0);
        m_irradianceMap = std::exchange(other.m_irradianceMap, 0);
        m_prefilterMap = std::exchange(other.m_prefilterMap, 0);
        m_brdfLUT = std::exchange(other.m_brdfLUT, 0);
    }
    return *this;
}

bool IBL::validate(std::string* outReason) const
{
    if (!m_skyboxShader.isValid() || m_cubeVAO == 0 || m_fullscreenVAO == 0 ||
        m_envCubemap == 0 || m_irradianceMap == 0 || m_prefilterMap == 0 || m_brdfLUT == 0)
    {
        if (outReason)
            *outReason = "IBL maps or shaders are not initialized";
        return false;
    }
    return true;
}

void IBL::createUnitCube()
{
    constexpr float vertices[] = {
        -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,

        -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,

         1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,

        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,

        -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,

        -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f
    };

    glGenVertexArrays(1, &m_cubeVAO);
    glGenBuffers(1, &m_cubeVBO);

    glBindVertexArray(m_cubeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_cubeVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glBindVertexArray(0);
}

void IBL::destroyResources()
{
    if (m_envCubemap)
        glDeleteTextures(1, &m_envCubemap);
    if (m_irradianceMap)
        glDeleteTextures(1, &m_irradianceMap);
    if (m_prefilterMap)
        glDeleteTextures(1, &m_prefilterMap);
    if (m_brdfLUT)
        glDeleteTextures(1, &m_brdfLUT);

    m_envCubemap = 0;
    m_irradianceMap = 0;
    m_prefilterMap = 0;
    m_brdfLUT = 0;
}

void IBL::buildProcedural(
    const glm::vec3& sunDirection,
    const glm::vec3& sunColor,
    int viewportWidth,
    int viewportHeight
)
{
    destroyResources();

    Shader envShader(m_shaderDir + "cubemap.vert", m_shaderDir + "env_procedural.frag");
    m_envCubemap = createCubemapTexture(ENV_SIZE, true);

    ScopedFramebuffer captureFBO;
    ScopedRenderbuffer captureRBO;
    glGenFramebuffers(1, captureFBO.ptr());
    glGenRenderbuffers(1, captureRBO.ptr());

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO.get());
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO.get());
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, ENV_SIZE, ENV_SIZE);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO.get());

    const glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    const auto views = captureViews();

    glDisable(GL_CULL_FACE);
    glViewport(0, 0, ENV_SIZE, ENV_SIZE);

    envShader.use();
    envShader.setMat4("uProjection", captureProjection);
    envShader.setVec3("uSunDirection", sunDirection);
    envShader.setVec3("uSunColor", sunColor);

    glBindVertexArray(m_cubeVAO);
    for (unsigned int i = 0; i < 6; ++i)
    {
        envShader.setMat4("uView", views[i]);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
            m_envCubemap,
            0
        );
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    glBindVertexArray(0);

    glBindTexture(GL_TEXTURE_CUBE_MAP, m_envCubemap);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    captureRBO.reset();
    captureFBO.reset();

    bakeIBLMaps(viewportWidth, viewportHeight);
}

void IBL::buildFromEquirectangular(
    const std::string& hdrPath,
    int viewportWidth,
    int viewportHeight
)
{
    destroyResources();

    int width=0,height=0,nrComponents=0;
    HdrImage exr;
    std::unique_ptr<float, decltype(&stbi_image_free)> stb(nullptr, &stbi_image_free);
    auto extension=std::filesystem::path(hdrPath).extension().string();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});
    if(extension==".exr") {
        exr=loadExrEnvironment(hdrPath); width=exr.width; height=exr.height; nrComponents=3;
    } else {
        stbi_set_flip_vertically_on_load(true);
        stb.reset(stbi_loadf(hdrPath.c_str(),&width,&height,&nrComponents,0));
        stbi_set_flip_vertically_on_load(false);
    }
    const float* data=extension==".exr" ? exr.rgb.data() : stb.get();
    if (!data) throw std::runtime_error("Failed to load HDR environment map: " + hdrPath);

    GLenum format = GL_RGB;
    if (nrComponents == 1)
        format = GL_RED;
    else if (nrComponents == 2)
        format = GL_RG;
    else if (nrComponents == 3)
        format = GL_RGB;
    else if (nrComponents == 4)
        format = GL_RGBA;

    ScopedTexture hdrTexture;
    glGenTextures(1, hdrTexture.ptr());
    glBindTexture(GL_TEXTURE_2D, hdrTexture.get());
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, format, GL_FLOAT, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    stb.reset(); exr.rgb.clear();

    Shader equirectShader(m_shaderDir + "cubemap.vert", m_shaderDir + "equirect_to_cubemap.frag");
    m_envCubemap = createCubemapTexture(ENV_SIZE, true);

    ScopedFramebuffer captureFBO;
    ScopedRenderbuffer captureRBO;
    glGenFramebuffers(1, captureFBO.ptr());
    glGenRenderbuffers(1, captureRBO.ptr());

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO.get());
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO.get());
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, ENV_SIZE, ENV_SIZE);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO.get());

    const glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    const auto views = captureViews();

    glDisable(GL_CULL_FACE);
    glViewport(0, 0, ENV_SIZE, ENV_SIZE);

    equirectShader.use();
    equirectShader.setInt("uEquirectangularMap", 0);
    equirectShader.setMat4("uProjection", captureProjection);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTexture.get());

    glBindVertexArray(m_cubeVAO);
    for (unsigned int i = 0; i < 6; ++i)
    {
        equirectShader.setMat4("uView", views[i]);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
            m_envCubemap,
            0
        );
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    glBindVertexArray(0);

    glBindTexture(GL_TEXTURE_2D, 0);
    hdrTexture.reset();

    glBindTexture(GL_TEXTURE_CUBE_MAP, m_envCubemap);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    captureRBO.reset();
    captureFBO.reset();

    bakeIBLMaps(viewportWidth, viewportHeight);
}

void IBL::bakeIBLMaps(int viewportWidth, int viewportHeight)
{
    Shader irradianceShader(m_shaderDir + "cubemap.vert", m_shaderDir + "irradiance_convolution.frag");
    Shader prefilterShader(m_shaderDir + "cubemap.vert", m_shaderDir + "prefilter_env.frag");
    Shader brdfShader(m_shaderDir + "fullscreen.vert", m_shaderDir + "brdf_lut.frag");

    m_irradianceMap = createCubemapTexture(IRRADIANCE_SIZE, false);
    m_prefilterMap = createCubemapTexture(PREFILTER_SIZE, true);

    glGenTextures(1, &m_brdfLUT);
    glBindTexture(GL_TEXTURE_2D, m_brdfLUT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, BRDF_LUT_SIZE, BRDF_LUT_SIZE, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);

    ScopedFramebuffer captureFBO;
    ScopedRenderbuffer captureRBO;
    glGenFramebuffers(1, captureFBO.ptr());
    glGenRenderbuffers(1, captureRBO.ptr());

    const glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    const auto views = captureViews();

    glDisable(GL_CULL_FACE);

    // 1. Diffuse irradiance cubemap convolution
    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO.get());
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO.get());
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, IRRADIANCE_SIZE, IRRADIANCE_SIZE);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO.get());
    glViewport(0, 0, IRRADIANCE_SIZE, IRRADIANCE_SIZE);

    irradianceShader.use();
    irradianceShader.setInt("uEnvironmentMap", 0);
    irradianceShader.setMat4("uProjection", captureProjection);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_envCubemap);

    glBindVertexArray(m_cubeVAO);
    for (unsigned int i = 0; i < 6; ++i)
    {
        irradianceShader.setMat4("uView", views[i]);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
            m_irradianceMap,
            0
        );
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Specular prefiltered environment cubemap across roughness mip levels
    prefilterShader.use();
    prefilterShader.setInt("uEnvironmentMap", 0);
    prefilterShader.setMat4("uProjection", captureProjection);
    prefilterShader.setFloat("uResolution", static_cast<float>(ENV_SIZE));

    for (unsigned int mip = 0; mip < PREFILTER_MIP_LEVELS; ++mip)
    {
        const unsigned int mipSize = PREFILTER_SIZE >> mip;
        glBindRenderbuffer(GL_RENDERBUFFER, captureRBO.get());
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipSize, mipSize);
        glViewport(0, 0, static_cast<GLsizei>(mipSize), static_cast<GLsizei>(mipSize));

        const float roughness = static_cast<float>(mip) / static_cast<float>(PREFILTER_MIP_LEVELS - 1);
        prefilterShader.setFloat("uRoughness", roughness);

        for (unsigned int i = 0; i < 6; ++i)
        {
            prefilterShader.setMat4("uView", views[i]);
            glFramebufferTexture2D(
                GL_FRAMEBUFFER,
                GL_COLOR_ATTACHMENT0,
                GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
                m_prefilterMap,
                static_cast<GLint>(mip)
            );
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    // 3. Split-sum 2D BRDF integration lookup table
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO.get());
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, BRDF_LUT_SIZE, BRDF_LUT_SIZE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_brdfLUT, 0);
    glViewport(0, 0, BRDF_LUT_SIZE, BRDF_LUT_SIZE);

    glDisable(GL_DEPTH_TEST);
    brdfShader.use();
    glBindVertexArray(m_fullscreenVAO);
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    captureRBO.reset();
    captureFBO.reset();

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glViewport(0, 0, viewportWidth, viewportHeight);
}

bool IBL::prefilterProbe(GLuint source, GLuint target, int size) const
{
    if (!source || !target || source == target || size < 16) return false;
    Shader filter(m_shaderDir + "cubemap.vert", m_shaderDir + "prefilter_env.frag");
    ScopedFramebuffer fbo;
    glGenFramebuffers(1, fbo.ptr());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, target);
    for (int mip = 0; mip < int(PREFILTER_MIP_LEVELS); ++mip)
        for (int face = 0; face < 6; ++face)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, mip, GL_RGBA16F,
                         size >> mip, size >> mip, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, PREFILTER_MIP_LEVELS - 1);
    glBindTexture(GL_TEXTURE_CUBE_MAP, source);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo.get());
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_STENCIL_TEST);
    filter.use();
    filter.setInt("uEnvironmentMap", 0); filter.setInt("uProbeFilter", 1);
    filter.setFloat("uResolution", float(size));
    filter.setMat4("uProjection", glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f));
    const auto views = captureViews();
    glBindVertexArray(m_cubeVAO);
    bool ok = true;
    for (int mip = 0; mip < int(PREFILTER_MIP_LEVELS) && ok; ++mip) {
        glViewport(0, 0, size >> mip, size >> mip);
        filter.setFloat("uRoughness", float(mip) / float(PREFILTER_MIP_LEVELS - 1));
        for (int face = 0; face < 6; ++face) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, target, mip);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { ok = false; break; }
            filter.setMat4("uView", views[face]);
            glClear(GL_COLOR_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    return ok;
}

void IBL::bind(const Shader& sceneShader) const
{
    sceneShader.setInt("uIrradianceMap", 5);
    sceneShader.setInt("uPrefilterMap", 6);
    sceneShader.setInt("uBrdfLUT", 7);

    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_irradianceMap);

    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_prefilterMap);

    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, m_brdfLUT);

    glActiveTexture(GL_TEXTURE0);
}

void IBL::unbind() const
{
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, 0);

    glActiveTexture(GL_TEXTURE0);
}

void IBL::renderSkybox(
    const glm::mat4& view,
    const glm::mat4& projection,
    float intensity,
    bool enableAtmosphere,
    const glm::vec3& sunDirection,
    const glm::vec3& sunColor,
    float rayleighScale,
    float mieScale,
    bool enableClouds,
    float cloudCoverage,
    float cloudDensity,
    int cloudSteps,
    float timeSec,
    float bloomThreshold
) const
{
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);

    m_skyboxShader.use();
    m_skyboxShader.setMat4("uView", view);
    m_skyboxShader.setMat4("uProjection", projection);
    m_skyboxShader.setFloat("uIntensity", intensity);
    m_skyboxShader.setInt("uEnvironmentMap", 0);
    m_skyboxShader.setInt("uEnableAtmosphere", enableAtmosphere ? 1 : 0);
    m_skyboxShader.setVec3("uSunDirection", sunDirection);
    m_skyboxShader.setVec3("uSunColor", sunColor);
    m_skyboxShader.setFloat("uRayleighScale", rayleighScale);
    m_skyboxShader.setFloat("uMieScale", mieScale);
    m_skyboxShader.setInt("uEnableClouds", enableClouds ? 1 : 0);
    m_skyboxShader.setFloat("uCloudCoverage", cloudCoverage);
    m_skyboxShader.setFloat("uCloudDensity", cloudDensity);
    m_skyboxShader.setInt("uCloudSteps", cloudSteps);
    m_skyboxShader.setFloat("uTime", timeSec);
    m_skyboxShader.setFloat("uBloomThreshold", bloomThreshold);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_envCubemap);

    glBindVertexArray(m_cubeVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);

    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDepthFunc(GL_LESS);
}
