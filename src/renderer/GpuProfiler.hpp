#pragma once
#include "GLResource.hpp"
#include <array>
#include <cstdint>

// Timestamp intervals include GPU commands between boundaries, not CPU wall time.
class GpuProfiler {
public:
    enum Pass { Shadows, SSAO, Probes, Planar, Opaque, SSR, Transparency, Advanced, Post, Count };
    static constexpr std::array<const char*,Count> names{"shadows","ssao","probes","planar","opaque","ssr","transparency","advanced","post"};
    struct Result { std::array<double,Count> ms{}; std::uint64_t frame=0; bool valid=false; };
    GpuProfiler() = default;
    void begin(bool enabled) {
        active=-1;
        if (!enabled) { latest={}; discardBefore=sequence+1; return; }
        if (!checked) { GLint bits=0; glGetQueryiv(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&bits); supported=bits>0; checked=true; }
        if (!supported) return;
        for (auto& s : slots) if(s.pending) {
            GLint available=0; glGetQueryObjectiv(s.q[Count].get(),GL_QUERY_RESULT_AVAILABLE,&available);
            if(!available) continue;
            if(s.frame>=discardBefore && s.frame>latest.frame) {
                std::array<GLuint64,Count+1> ts{};
                for(int i=0;i<=Count;++i) glGetQueryObjectui64v(s.q[i].get(),GL_QUERY_RESULT,&ts[i]);
                latest.valid=true; latest.frame=s.frame;
                for(int i=0;i<Count;++i) latest.ms[i]=ts[i+1]>=ts[i] ? double(ts[i+1]-ts[i])/1e6 : 0.;
            }
            s.pending=false;
        }
        ++sequence;
        for(int i=0;i<int(slots.size());++i) if(!slots[i].pending) {
            active=i; auto& s=slots[i]; s.frame=sequence;
            for(auto& q:s.q) if(!q) glGenQueries(1,q.ptr());
            glQueryCounter(s.q[0].get(),GL_TIMESTAMP); break;
        }
    }
    void endPass(Pass p) {
        if(active<0) return;
        auto& s=slots[active]; glQueryCounter(s.q[int(p)+1].get(),GL_TIMESTAMP);
        if(p==Post) { s.pending=true; active=-1; }
    }
    const Result& result() const { return latest; }
private:
    struct Slot { std::array<ScopedQuery,Count+1> q; std::uint64_t frame=0; bool pending=false; };
    std::array<Slot,4> slots;
    Result latest;
    int active=-1; bool checked=false,supported=false; std::uint64_t sequence=0,discardBefore=0;
};
