#include "AdvancedSystems.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace
{
std::string readText(const std::string& path)
{
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open shader: " + path);
    std::ostringstream out; out << file.rdbuf(); return out.str();
}
void shaderLog(GLuint shader, const std::string& path)
{
    GLint ok = GL_FALSE; glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return;
    GLint n = 0; glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &n);
    std::string log(static_cast<std::size_t>(std::max(1,n)), '\0');
    glGetShaderInfoLog(shader, n, nullptr, log.data());
    throw std::runtime_error(path + ": " + log);
}
void programLog(GLuint program, const std::string& label)
{
    GLint ok = GL_FALSE; glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok) return;
    GLint n = 0; glGetProgramiv(program, GL_INFO_LOG_LENGTH, &n);
    std::string log(static_cast<std::size_t>(std::max(1,n)), '\0');
    glGetProgramInfoLog(program, n, nullptr, log.data());
    throw std::runtime_error(label + ": " + log);
}
}

AdvancedSystems::AdvancedSystems(const std::string& assetDirectory, int width, int height)
    : m_shaderDirectory(assetDirectory + "/shaders/"), m_width(std::max(1,width)), m_height(std::max(1,height))
{
    try
    {
        m_clipmapProgram = compileCompute(m_shaderDirectory + "clipmap_update.comp");
        m_oceanInitProgram = compileCompute(m_shaderDirectory + "ocean_spectrum.comp");
        m_oceanFftProgram = compileCompute(m_shaderDirectory + "ocean_fft.comp");
        m_clipmapDrawProgram = compileGraphics(m_shaderDirectory + "clipmap_surface.vert", m_shaderDirectory + "clipmap_surface.frag");
        m_oceanDrawProgram = compileGraphics(m_shaderDirectory + "ocean_surface.vert", m_shaderDirectory + "ocean_surface.frag");
        m_cloudProgram = compileCompute(m_shaderDirectory + "volumetric_clouds.comp");
        m_contactProgram = compileCompute(m_shaderDirectory + "contact_shadows.comp");
        m_motionProgram = compileCompute(m_shaderDirectory + "motion_blur.comp");
        m_sssProgram = compileCompute(m_shaderDirectory + "subsurface_scattering.comp");
        m_particleComputeProgram = compileCompute(m_shaderDirectory + "particles_update.comp");
        m_particleDrawProgram = compileGraphics(m_shaderDirectory + "particles.vert", m_shaderDirectory + "particles.frag");
        createResources();
        m_valid = true;
        m_stats.initialized = true;
    }
    catch (const std::exception& e) { m_error = e.what(); destroyResources(); }
}

AdvancedSystems::~AdvancedSystems() { destroyResources(); }

GLuint AdvancedSystems::compileCompute(const std::string& path)
{
    const std::string source = readText(path);
    GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
    const char* p = source.c_str(); glShaderSource(shader, 1, &p, nullptr); glCompileShader(shader);
    try { shaderLog(shader, path); } catch (...) { glDeleteShader(shader); throw; }
    GLuint program = glCreateProgram(); glAttachShader(program, shader); glLinkProgram(program); glDeleteShader(shader);
    try { programLog(program, path); } catch (...) { glDeleteProgram(program); throw; }
    return program;
}

GLuint AdvancedSystems::compileGraphics(const std::string& vertexPath, const std::string& fragmentPath)
{
    auto compileStage = [](GLenum type, const std::string& path) {
        const std::string source = readText(path); GLuint s = glCreateShader(type);
        const char* p = source.c_str(); glShaderSource(s,1,&p,nullptr); glCompileShader(s);
        try { shaderLog(s,path); } catch (...) { glDeleteShader(s); throw; } return s;
    };
    GLuint vs = compileStage(GL_VERTEX_SHADER,vertexPath), fs = compileStage(GL_FRAGMENT_SHADER,fragmentPath);
    GLuint p = glCreateProgram(); glAttachShader(p,vs); glAttachShader(p,fs); glLinkProgram(p); glDeleteShader(vs); glDeleteShader(fs);
    try { programLog(p,vertexPath + " + " + fragmentPath); } catch (...) { glDeleteProgram(p); throw; }
    return p;
}

void AdvancedSystems::createResources()
{
    glGenFramebuffers(1,m_copyFramebuffer.ptr());
    glGenBuffers(1,m_clipmapBuffer.ptr());
    constexpr int clipLevels=5, clipSide=129;
    const GLsizeiptr clipBytes=GLsizeiptr(clipLevels*clipSide*clipSide)*sizeof(glm::vec4);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,m_clipmapBuffer.get()); glBufferData(GL_SHADER_STORAGE_BUFFER,clipBytes,nullptr,GL_DYNAMIC_DRAW);
    glGenBuffers(1,m_particleBuffer.ptr());
    m_particleCapacity=8192;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,m_particleBuffer.get());
    glBufferData(GL_SHADER_STORAGE_BUFFER,GLsizeiptr(m_particleCapacity)*sizeof(glm::vec4)*2,nullptr,GL_DYNAMIC_DRAW);
    std::vector<glm::vec4> init(static_cast<std::size_t>(m_particleCapacity)*2);
    for(int i=0;i<m_particleCapacity;++i) { init[i*2]=glm::vec4(0,0,0,0); init[i*2+1]=glm::vec4(0,1,0,0); }
    glBufferSubData(GL_SHADER_STORAGE_BUFFER,0,GLsizeiptr(init.size()*sizeof(glm::vec4)),init.data());
    glGenVertexArrays(1,m_particleVao.ptr()); glGenVertexArrays(1,m_worldVao.ptr());
    resize(m_width,m_height);
    m_oceanResolution=128;
    glGenTextures(1,m_oceanA.ptr()); glGenTextures(1,m_oceanB.ptr());
    for(GLuint t : {m_oceanA.get(),m_oceanB.get()}) {
        glBindTexture(GL_TEXTURE_2D,t); glTexImage2D(GL_TEXTURE_2D,0,GL_RG32F,m_oceanResolution,m_oceanResolution,0,GL_RG,GL_FLOAT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    }
    glBindTexture(GL_TEXTURE_2D,0);
}

void AdvancedSystems::resize(int width,int height)
{
    m_width=std::max(1,width); m_height=std::max(1,height);
    auto alloc=[&](ScopedTexture& tex,GLenum format,GLenum filter) {
        if(!tex) glGenTextures(1,tex.ptr());
        glBindTexture(GL_TEXTURE_2D,tex.get());
        glTexImage2D(GL_TEXTURE_2D,0,format,m_width,m_height,0,format==GL_DEPTH_COMPONENT24?GL_DEPTH_COMPONENT:GL_RGBA,format==GL_DEPTH_COMPONENT24?GL_UNSIGNED_INT:GL_FLOAT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    };
    alloc(m_depthTexture,GL_DEPTH_COMPONENT24,GL_NEAREST); alloc(m_sceneCopy,GL_RGBA16F,GL_LINEAR); alloc(m_effectOutput,GL_RGBA16F,GL_LINEAR);
    m_volumeWidth=std::max(1,m_width/2);m_volumeHeight=std::max(1,m_height/2);
    auto allocVolume=[&](ScopedTexture& tex){if(!tex)glGenTextures(1,tex.ptr());glBindTexture(GL_TEXTURE_2D,tex.get());glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,m_volumeWidth,m_volumeHeight,0,GL_RGBA,GL_FLOAT,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);};
    allocVolume(m_cloudTexture);allocVolume(m_smokeTexture);
    glBindTexture(GL_TEXTURE_2D,0);
}

void AdvancedSystems::runWorldSimulation(const glm::vec3& cameraPosition,float dt,const std::string& quality)
{
    const int side=129, levels=5;
    glUseProgram(m_clipmapProgram); glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,m_clipmapBuffer.get());
    glUniform3fv(glGetUniformLocation(m_clipmapProgram,"uCamera"),1,&cameraPosition[0]);
    glUniform1i(glGetUniformLocation(m_clipmapProgram,"uSide"),side);
    glUniform1i(glGetUniformLocation(m_clipmapProgram,"uLevels"),levels);
    glDispatchCompute((side+7)/8,(side+7)/8,levels); glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    m_stats.clipmapVertices=std::uint64_t(side)*side*levels;

    const int desiredOceanResolution=(quality=="low")?128:((quality=="medium")?256:512);
    if(desiredOceanResolution!=m_oceanResolution) {
        m_oceanResolution=desiredOceanResolution;
        for(GLuint t : {m_oceanA.get(),m_oceanB.get()}) { glBindTexture(GL_TEXTURE_2D,t); glTexImage2D(GL_TEXTURE_2D,0,GL_RG32F,m_oceanResolution,m_oceanResolution,0,GL_RG,GL_FLOAT,nullptr); }
    }
    glUseProgram(m_oceanInitProgram); glBindImageTexture(0,m_oceanA.get(),0,GL_FALSE,0,GL_WRITE_ONLY,GL_RG32F);
    glUniform1i(glGetUniformLocation(m_oceanInitProgram,"uResolution"),m_oceanResolution);
    glUniform1f(glGetUniformLocation(m_oceanInitProgram,"uTime"),m_particleTime);
    glDispatchCompute((m_oceanResolution+7)/8,(m_oceanResolution+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    glUseProgram(m_oceanFftProgram);
    GLuint src=m_oceanA.get(), dst=m_oceanB.get();
    const int fftStages=static_cast<int>(std::round(std::log2(static_cast<float>(m_oceanResolution))));
    glUniform1i(glGetUniformLocation(m_oceanFftProgram,"uResolution"),m_oceanResolution);
    glUniform1i(glGetUniformLocation(m_oceanFftProgram,"uLog2"),fftStages);
    glUniform1i(glGetUniformLocation(m_oceanFftProgram,"uInverse"),1);
    for(int axis=0;axis<2;++axis) {
        glUniform1i(glGetUniformLocation(m_oceanFftProgram,"uHorizontal"),axis==0?1:0);
        glBindImageTexture(0,src,0,GL_FALSE,0,GL_READ_ONLY,GL_RG32F);
        glBindImageTexture(1,dst,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RG32F);
        glUniform1i(glGetUniformLocation(m_oceanFftProgram,"uStage"),-1);
        glDispatchCompute((m_oceanResolution+7)/8,(m_oceanResolution+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        std::swap(src,dst);
        for(int stage=0;stage<fftStages;++stage) {
            glBindImageTexture(0,src,0,GL_FALSE,0,GL_READ_ONLY,GL_RG32F);
            glBindImageTexture(1,dst,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RG32F);
            glUniform1i(glGetUniformLocation(m_oceanFftProgram,"uStage"),stage);
            glUniform1f(glGetUniformLocation(m_oceanFftProgram,"uNormalize"), (axis==1 && stage==fftStages-1) ? (1.0f/float(m_oceanResolution*m_oceanResolution)) : 1.0f);
            glDispatchCompute((m_oceanResolution+7)/8,(m_oceanResolution+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            std::swap(src,dst);
        }
    }
    m_stats.oceanFftDispatches=static_cast<std::uint64_t>(2*(fftStages+1));
    m_oceanFinalTexture=src;
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT);

    m_particleTime += std::clamp(dt,0.0f,0.05f);
    const int particleCount=(quality=="low")?2048:(quality=="medium"?4096:8192);
    glUseProgram(m_particleComputeProgram); glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,m_particleBuffer.get());
    glUniform1f(glGetUniformLocation(m_particleComputeProgram,"uDeltaTime"),std::clamp(dt,0.0f,0.05f));
    glUniform1f(glGetUniformLocation(m_particleComputeProgram,"uTime"),m_particleTime);
    glUniform1i(glGetUniformLocation(m_particleComputeProgram,"uCount"),particleCount);
    glDispatchCompute((particleCount+127)/128,1,1); glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT|GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
    m_stats.particleCount=static_cast<std::uint64_t>(particleCount);
}

void AdvancedSystems::drawWorldSurfaces(GLuint sceneFramebuffer,const glm::mat4& view,const glm::mat4& projection,const glm::vec3& cameraPosition)
{
    glBindFramebuffer(GL_FRAMEBUFFER,sceneFramebuffer); glViewport(0,0,m_width,m_height);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    const glm::mat4 vp=projection*view;
    glBindVertexArray(m_worldVao.get());
    glUseProgram(m_clipmapDrawProgram); glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,m_clipmapBuffer.get());
    glUniformMatrix4fv(glGetUniformLocation(m_clipmapDrawProgram,"uViewProjection"),1,GL_FALSE,&vp[0][0]);
    glUniform1i(glGetUniformLocation(m_clipmapDrawProgram,"uSide"),129);
    for(int level=0;level<5;++level) { glUniform1i(glGetUniformLocation(m_clipmapDrawProgram,"uLevel"),level); glDrawArrays(GL_TRIANGLES,0,128*128*6); }
    glUseProgram(m_oceanDrawProgram); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,m_oceanFinalTexture);
    glUniform1i(glGetUniformLocation(m_oceanDrawProgram,"uDisplacement"),0);
    glUniformMatrix4fv(glGetUniformLocation(m_oceanDrawProgram,"uViewProjection"),1,GL_FALSE,&vp[0][0]);
    glUniform3fv(glGetUniformLocation(m_oceanDrawProgram,"uCamera"),1,&cameraPosition[0]);
    glUniform1f(glGetUniformLocation(m_oceanDrawProgram,"uExtent"),2048.0f);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES,0,128*128*6);
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glBindVertexArray(0); glUseProgram(0);
}

void AdvancedSystems::runScreenEffects(GLuint sceneFramebuffer,GLuint sceneColorTexture,GLuint sceneBrightTexture,
    const glm::mat4& view,const glm::mat4& projection,const glm::vec3& cameraPosition,float dt,const std::string& quality)
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER,sceneFramebuffer); glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindTexture(GL_TEXTURE_2D,m_sceneCopy.get()); glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,m_width,m_height);
    glBindTexture(GL_TEXTURE_2D,m_depthTexture.get()); glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,m_width,m_height);
    glBindTexture(GL_TEXTURE_2D,0);
    GLuint input=m_sceneCopy.get(), output=m_effectOutput.get();
    const int qualitySteps=(quality=="low")?8:(quality=="medium"?16:32);
    glUseProgram(m_contactProgram); glBindImageTexture(0,input,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F); glBindImageTexture(1,output,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,m_depthTexture.get()); glUniform1i(glGetUniformLocation(m_contactProgram,"uDepth"),0);
    glUniform2i(glGetUniformLocation(m_contactProgram,"uSize"),m_width,m_height); glUniform1i(glGetUniformLocation(m_contactProgram,"uSteps"),qualitySteps);
    glDispatchCompute((m_width+7)/8,(m_height+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT); std::swap(input,output);
    glUseProgram(m_sssProgram); glBindImageTexture(0,input,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F); glBindImageTexture(1,output,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D,sceneBrightTexture); glUniform1i(glGetUniformLocation(m_sssProgram,"uSSSMask"),1);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D,m_depthTexture.get()); glUniform1i(glGetUniformLocation(m_sssProgram,"uDepth"),2);
    glUniform2i(glGetUniformLocation(m_sssProgram,"uSize"),m_width,m_height); glUniform1i(glGetUniformLocation(m_sssProgram,"uRadius"),quality=="low"?2:4);
    for(int axis=0;axis<2;++axis){glBindImageTexture(0,input,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F);glBindImageTexture(1,output,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);glUniform1i(glGetUniformLocation(m_sssProgram,"uAxis"),axis);glDispatchCompute((m_width+7)/8,(m_height+7)/8,1);glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);std::swap(input,output);}
    const glm::mat4 vp=projection*view;
    if(!m_hasPreviousCamera) m_previousViewProjection=vp;
    glUseProgram(m_motionProgram); glBindImageTexture(0,input,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F); glBindImageTexture(1,output,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D,m_depthTexture.get()); glUniform1i(glGetUniformLocation(m_motionProgram,"uDepth"),1);
    glUniform2i(glGetUniformLocation(m_motionProgram,"uSize"),m_width,m_height);
    const glm::mat4 invVp=glm::inverse(vp);
    glUniformMatrix4fv(glGetUniformLocation(m_motionProgram,"uInverseViewProjection"),1,GL_FALSE,&invVp[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_motionProgram,"uPreviousViewProjection"),1,GL_FALSE,&m_previousViewProjection[0][0]);
    glUniform1i(glGetUniformLocation(m_motionProgram,"uSamples"),quality=="low"?5:9);
    glDispatchCompute((m_width+7)/8,(m_height+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT); std::swap(input,output);
    glUseProgram(m_cloudProgram); glBindImageTexture(0,m_cloudTexture.get(),0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
    glUniform2i(glGetUniformLocation(m_cloudProgram,"uSize"),m_volumeWidth,m_volumeHeight); glUniform1f(glGetUniformLocation(m_cloudProgram,"uTime"),m_particleTime);
    glUniform1i(glGetUniformLocation(m_cloudProgram,"uSteps"),quality=="low"?8:(quality=="medium"?16:24)); glUniform1i(glGetUniformLocation(m_cloudProgram,"uMode"),0); glUniform1i(glGetUniformLocation(m_cloudProgram,"uComposite"),0);
    glDispatchCompute((m_volumeWidth+7)/8,(m_volumeHeight+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT);
    // A second participating medium uses a compact, turbulent density field for smoke.
    glBindImageTexture(0,m_smokeTexture.get(),0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F); glUniform1i(glGetUniformLocation(m_cloudProgram,"uMode"),1);
    glDispatchCompute((m_volumeWidth+7)/8,(m_volumeHeight+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT);
    // Composite both raymarched media over the HDR scene.
    glUseProgram(m_cloudProgram); glBindImageTexture(0,input,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F); glBindImageTexture(1,output,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
    glBindImageTexture(2,m_cloudTexture.get(),0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F); glBindImageTexture(3,m_smokeTexture.get(),0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F);
    glUniform1i(glGetUniformLocation(m_cloudProgram,"uComposite"),1); glUniform2i(glGetUniformLocation(m_cloudProgram,"uSize"),m_width,m_height);
    glDispatchCompute((m_width+7)/8,(m_height+7)/8,1); glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_TEXTURE_UPDATE_BARRIER_BIT);
    std::swap(input,output);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,m_copyFramebuffer.get());
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,input,0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,sceneFramebuffer); glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glBlitFramebuffer(0,0,m_width,m_height,0,0,m_width,m_height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    const GLenum sceneAttachments[2]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1}; glDrawBuffers(2,sceneAttachments);
    m_stats.cloudPixels=std::uint64_t(m_width)*m_height;
    m_previousViewProjection=vp; m_hasPreviousCamera=true;
    glBindFramebuffer(GL_FRAMEBUFFER,sceneFramebuffer);
    // GPU-simulated particles are rendered as soft, depth-tested point sprites.
    glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND); glDepthMask(GL_FALSE); glEnable(GL_PROGRAM_POINT_SIZE); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(m_particleDrawProgram); glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,m_particleBuffer.get());
    const glm::mat4 vpNow=projection*view;
    glUniformMatrix4fv(glGetUniformLocation(m_particleDrawProgram,"uViewProjection"),1,GL_FALSE,&vpNow[0][0]);
    glUniform1i(glGetUniformLocation(m_particleDrawProgram,"uCount"),static_cast<GLint>(m_stats.particleCount));
    glBindVertexArray(m_particleVao.get()); glDrawArrays(GL_POINTS,0,static_cast<GLsizei>(m_stats.particleCount));
    glBindVertexArray(0); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glUseProgram(0); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D,0); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D,0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,0);
    (void)dt; (void)cameraPosition; (void)sceneColorTexture;
}

void AdvancedSystems::execute(GLuint sceneFramebuffer,GLuint sceneColorTexture,GLuint sceneBrightTexture,const glm::mat4& view,
    const glm::mat4& projection,const glm::vec3& cameraPosition,float dt,const std::string& quality,bool drawProceduralWorld)
{
    if(!m_valid) return;
    const auto start=std::chrono::steady_clock::now();
    runWorldSimulation(cameraPosition,dt,quality);
    if(drawProceduralWorld) drawWorldSurfaces(sceneFramebuffer,view,projection,cameraPosition);
    runScreenEffects(sceneFramebuffer,sceneColorTexture,sceneBrightTexture,view,projection,cameraPosition,dt,quality);
    // Particle simulation and point-sprite rendering are GPU-resident.
    m_stats.cpuSubmitMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}

void AdvancedSystems::destroyResources()
{
    for(GLuint* p : {&m_clipmapProgram,&m_oceanInitProgram,&m_oceanFftProgram,&m_clipmapDrawProgram,&m_oceanDrawProgram,&m_cloudProgram,&m_contactProgram,&m_motionProgram,&m_sssProgram,&m_particleComputeProgram,&m_particleDrawProgram}) if(*p) { glDeleteProgram(*p); *p=0; }
    m_valid=false;
}
