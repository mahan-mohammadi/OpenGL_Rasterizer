#include "HdrImage.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#ifdef RENDERER_HAS_OPENEXR
#include <OpenEXR/ImfInputFile.h>
#include <OpenEXR/ImfHeader.h>
#include <OpenEXR/ImfChannelList.h>
#include <OpenEXR/ImfFrameBuffer.h>
#endif
HdrImage loadExrEnvironment(const std::string& path) {
#ifndef RENDERER_HAS_OPENEXR
    throw std::runtime_error("OpenEXR support not built; install OpenEXR 3 development files and reconfigure: "+path);
#else
    namespace Exr=OPENEXR_IMF_NAMESPACE;
    Exr::InputFile file(path.c_str());
    const auto dw=file.header().dataWindow();
    const auto w=std::int64_t(dw.max.x)-dw.min.x+1, h=std::int64_t(dw.max.y)-dw.min.y+1;
    if(w<=0 || h<=0 || w>16384 || h>16384 || w*h>64LL*1024*1024)
        throw std::runtime_error("Unsupported EXR dimensions: "+path);
    HdrImage out; out.width=int(w); out.height=int(h); out.rgb.resize(std::size_t(w*h*3));
    Exr::FrameBuffer fb;
    const char* names[]={"R","G","B"};
    for(int i=0;i<3;++i) {
        const auto* channel=file.header().channels().findChannel(names[i]);
        if(!channel || channel->xSampling!=1 || channel->ySampling!=1)
            throw std::runtime_error("EXR requires full-resolution RGB channels: "+path);
        fb.insert(names[i],Exr::Slice::Make(Exr::FLOAT,out.rgb.data()+i,dw,sizeof(float)*3,sizeof(float)*3*std::size_t(w)));
    }
    file.setFrameBuffer(fb); file.readPixels(dw.min.y,dw.max.y);
    const auto stride=std::size_t(w)*3;
    for(int y=0;y<out.height/2;++y) {
        auto first=out.rgb.begin()+std::size_t(y)*stride;
        auto last=out.rgb.begin()+std::size_t(out.height-1-y)*stride;
        std::swap_ranges(first,first+stride,last);
    }
    for(float& x:out.rgb) x=std::isfinite(x)?std::clamp(x,0.f,65504.f):0.f;
    return out;
#endif
}
