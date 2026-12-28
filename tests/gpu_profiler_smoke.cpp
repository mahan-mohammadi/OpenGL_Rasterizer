// Standalone Linux smoke test: no GLFW, GLM or Assimp required.
// Build GLAD as C, link this file with it and libdl. See README.
#include "renderer/GpuProfiler.hpp"
#include <dlfcn.h>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using EDisplay=void*; using EContext=void*; using ESurface=void*; using EConfig=void*;
using EInt=int; using EBool=unsigned int;
void* egl=nullptr;
void* gl=nullptr;
using Proc=void(*)();
Proc (*getProc)(const char*)=nullptr;
template<class T> T symbol(const char* name) {
    auto f=reinterpret_cast<T>(dlsym(egl,name));
    if(!f) throw std::runtime_error(name);
    return f;
}
GLADapiproc load(const char* name) {
    auto p=getProc(name);
    if(!p && gl) p=reinterpret_cast<Proc>(dlsym(gl,name));
    return p;
}
void require(bool condition,const char* msg) { if(!condition) throw std::runtime_error(msg); }
}
int main() {
    try {
        setenv("EGL_PLATFORM","surfaceless",0);
        egl=dlopen("libEGL.so.1",RTLD_NOW|RTLD_LOCAL); gl=dlopen("libGL.so.1",RTLD_NOW|RTLD_LOCAL);
        require(egl!=nullptr,"libEGL.so.1 unavailable");
        getProc=symbol<Proc(*)(const char*)>("eglGetProcAddress");
        auto display=symbol<EDisplay(*)(void*)>("eglGetDisplay")(nullptr);
        require(symbol<EBool(*)(EDisplay,EInt*,EInt*)>("eglInitialize")(display,nullptr,nullptr),"eglInitialize");
        require(symbol<EBool(*)(unsigned)>("eglBindAPI")(0x30A2),"eglBindAPI");
        EConfig config=nullptr; EInt count=0;
        const EInt attrs[]={0x3033,1,0x3040,8,0x3024,8,0x3023,8,0x3022,8,0x3038};
        require(symbol<EBool(*)(EDisplay,const EInt*,EConfig*,EInt,EInt*)>("eglChooseConfig")(display,attrs,&config,1,&count)&&count,"eglChooseConfig");
        const EInt ca[]={0x3098,3,0x30FB,3,0x30FD,1,0x3038};
        auto context=symbol<EContext(*)(EDisplay,EConfig,EContext,const EInt*)>("eglCreateContext")(display,config,nullptr,ca);
        const EInt sa[]={0x3057,32,0x3056,32,0x3038};
        auto surface=symbol<ESurface(*)(EDisplay,EConfig,const EInt*)>("eglCreatePbufferSurface")(display,config,sa);
        auto makeCurrent=symbol<EBool(*)(EDisplay,ESurface,ESurface,EContext)>("eglMakeCurrent");
        require(context&&surface&&makeCurrent(display,surface,surface,context),"eglMakeCurrent");
        require(gladLoadGL(load)!=0,"gladLoadGL");
        GLint bits=0; glGetQueryiv(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&bits);
        require(bits>0,"GL_TIMESTAMP unsupported");
        {
            GpuProfiler p;
            // Nest timestamp markers inside the renderer's existing elapsed query.
            GLuint elapsed=0; glGenQueries(1,&elapsed);
            for(int frame=0;frame<8;++frame) {
                glBeginQuery(GL_TIME_ELAPSED,elapsed);
                p.begin(true);
                for(int pass=0;pass<GpuProfiler::Count;++pass) {
                    glClearColor(float(pass)/float(GpuProfiler::Count),0,0,1); glClear(GL_COLOR_BUFFER_BIT);
                    p.endPass(static_cast<GpuProfiler::Pass>(pass));
                }
                glEndQuery(GL_TIME_ELAPSED); glFinish();
                require(glGetError()==GL_NO_ERROR,"timer query GL error");
            }
            require(p.result().valid && p.result().frame>0,"no completed profile");
            double sum=0; for(double t:p.result().ms) { require(t>=0,"negative pass time"); sum+=t; }
            require(sum>0,"empty timings");
            p.begin(false); require(!p.result().valid,"disabled profile remained valid");
            glDeleteQueries(1,&elapsed);
            std::cout << "GPU profiler: timestamp ring, elapsed-query coexistence, availability and disable: PASS\n";
        }
        makeCurrent(display,nullptr,nullptr,nullptr);
        symbol<EBool(*)(EDisplay,ESurface)>("eglDestroySurface")(display,surface);
        symbol<EBool(*)(EDisplay,EContext)>("eglDestroyContext")(display,context);
        symbol<EBool(*)(EDisplay)>("eglTerminate")(display);
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
