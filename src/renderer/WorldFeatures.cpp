#include "WorldFeatures.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>

namespace WorldFeatures {
namespace {
float hashNoise(int x, int z, std::uint32_t seed) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x8da6b343u ^
                      static_cast<std::uint32_t>(z) * 0xd8163841u ^ seed;
    n ^= n >> 13; n *= 0x85ebca6bu; n ^= n >> 16;
    return static_cast<float>(n & 0x00ffffffu) / 8388607.5f - 1.0f;
}
float smoothNoise(float x, float z, std::uint32_t seed) {
    const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
    const float fx = x - ix, fz = z - iz;
    const float sx = fx*fx*(3.0f-2.0f*fx), sz = fz*fz*(3.0f-2.0f*fz);
    const float a = glm::mix(hashNoise(ix,iz,seed),hashNoise(ix+1,iz,seed),sx);
    const float b = glm::mix(hashNoise(ix,iz+1,seed),hashNoise(ix+1,iz+1,seed),sx);
    return glm::mix(a,b,sz);
}
float sampleBilinear(const HeightField& f, float x, float z) {
    x=std::clamp(x,0.0f,static_cast<float>(f.width-1));
    z=std::clamp(z,0.0f,static_cast<float>(f.height-1));
    int x0=static_cast<int>(x), z0=static_cast<int>(z);
    int x1=std::min(x0+1,f.width-1), z1=std::min(z0+1,f.height-1);
    return glm::mix(glm::mix(f.at(x0,z0),f.at(x1,z0),x-x0),
                    glm::mix(f.at(x0,z1),f.at(x1,z1),x-x0),z-z0);
}
}

HeightField generateRidgedTerrain(int w,int h,float spacing,std::uint32_t seed,int octaves,float amplitude) {
    HeightField f; f.width=std::max(2,w); f.height=std::max(2,h); f.spacing=std::max(0.001f,spacing);
    f.samples.resize(static_cast<std::size_t>(f.width)*f.height);
    octaves=std::clamp(octaves,1,12);
    for(int z=0;z<f.height;++z) for(int x=0;x<f.width;++x) {
        float sum=0, norm=0, frequency=0.0125f, weight=1.0f;
        for(int o=0;o<octaves;++o) {
            const float n=1.0f-std::abs(smoothNoise(x*frequency,z*frequency,seed+static_cast<std::uint32_t>(o)*7919u));
            const float ridge=n*n*weight; sum+=ridge*weight; norm+=weight;
            weight=std::clamp(ridge*2.0f,0.0f,1.0f); frequency*=2.03f;
        }
        const float broad=smoothNoise(x*0.003f,z*0.003f,seed^0x9e3779b9u);
        f.at(x,z)=amplitude*(sum/std::max(norm,1e-5f)-0.35f)+broad*amplitude*0.18f;
    }
    return f;
}

void applyHydraulicErosion(HeightField& f,std::uint32_t seed,int count,int lifetime,float inertia,
                           float capacity,float erosion,float deposition) {
    if(f.width<3||f.height<3||f.samples.size()!=static_cast<std::size_t>(f.width)*f.height) return;
    std::mt19937 rng(seed); std::uniform_real_distribution<float> dx(1.0f,static_cast<float>(f.width-2));
    std::uniform_real_distribution<float> dz(1.0f,static_cast<float>(f.height-2));
    std::uniform_real_distribution<float> unit(0.0f,1.0f);
    std::vector<float> delta(f.samples.size(),0.0f);
    for(int d=0;d<std::max(0,count);++d) {
        float x=dx(rng),z=dz(rng),dirX=0,dirZ=0,water=1.0f,sediment=0.0f,speed=1.0f;
        for(int life=0;life<std::max(1,lifetime);++life) {
            const float h0=sampleBilinear(f,x,z), gx=(sampleBilinear(f,x+1,z)-sampleBilinear(f,x-1,z))*0.5f;
            const float gz=(sampleBilinear(f,x,z+1)-sampleBilinear(f,x,z-1))*0.5f;
            dirX=dirX*inertia-gx*(1.0f-inertia); dirZ=dirZ*inertia-gz*(1.0f-inertia);
            const float len=std::sqrt(dirX*dirX+dirZ*dirZ); if(len<1e-5f) { const float a=unit(rng)*6.2831853f; dirX=std::cos(a);dirZ=std::sin(a); } else {dirX/=len;dirZ/=len;}
            const float nx=x+dirX,nz=z+dirZ; if(nx<1||nz<1||nx>=f.width-2||nz>=f.height-2) break;
            const float h1=sampleBilinear(f,nx,nz),dh=h1-h0;
            const float cap=std::max(-dh*speed*water*capacity,0.01f);
            if(sediment>cap||dh>0) { const float deposit=std::min(sediment,dh>0?sediment: (sediment-cap)*deposition); sediment-=deposit; delta[static_cast<std::size_t>(z)*f.width+x]+=deposit; }
            else { const float amount=std::min((cap-sediment)*erosion,std::max(0.0f,-dh)); sediment+=amount; delta[static_cast<std::size_t>(z)*f.width+x]-=amount; }
            speed=std::sqrt(std::max(0.0f,speed*speed-dh*4.0f)); water*=0.985f; x=nx;z=nz;
            if(water<0.02f) break;
        }
    }
    for(std::size_t i=0;i<f.samples.size();++i) f.samples[i]+=delta[i];
}

std::vector<ClipmapLevel> buildGeometryClipmaps(int resolution,int levels,float baseCellSize) {
    resolution=std::clamp(resolution,8,256); levels=std::clamp(levels,1,10);
    std::vector<ClipmapLevel> out; out.reserve(levels);
    for(int l=0;l<levels;++l) {
        ClipmapLevel p; p.level=l; p.cellSize=baseCellSize*static_cast<float>(1<<l);
        const int half=resolution/2;
        const std::uint32_t invalid=std::numeric_limits<std::uint32_t>::max();
        std::vector<std::uint32_t> lookup(static_cast<std::size_t>(resolution+1)*(resolution+1),invalid);
        for(int z=0;z<=resolution;++z) for(int x=0;x<=resolution;++x) {
            // The inner square is covered by the next finer clipmap level.
            if(l>0 && x>resolution/4 && x<3*resolution/4 && z>resolution/4 && z<3*resolution/4) continue;
            lookup[static_cast<std::size_t>(z)*(resolution+1)+x]=static_cast<std::uint32_t>(p.xz.size());
            p.xz.emplace_back((x-half)*p.cellSize,(z-half)*p.cellSize);
        }
        for(int z=0;z<resolution;++z) for(int x=0;x<resolution;++x) {
            const auto a=lookup[static_cast<std::size_t>(z)*(resolution+1)+x];
            const auto b=lookup[static_cast<std::size_t>(z)*(resolution+1)+x+1];
            const auto c=lookup[static_cast<std::size_t>(z+1)*(resolution+1)+x];
            const auto d=lookup[static_cast<std::size_t>(z+1)*(resolution+1)+x+1];
            if(a!=invalid&&b!=invalid&&c!=invalid&&d!=invalid) p.indices.insert(p.indices.end(),{a,c,b,b,c,d});
        }
        out.push_back(std::move(p));
    }
    return out;
}

std::vector<FoliageInstance> scatterFoliage(const HeightField& f,std::uint32_t seed,int count,float minH,float maxH,float minSpacing) {
    std::vector<FoliageInstance> out; if(f.width<2||f.height<2) return out;
    std::mt19937 rng(seed); std::uniform_real_distribution<float> x(0.0f,static_cast<float>(f.width-1)),z(0.0f,static_cast<float>(f.height-1)),u(0.0f,1.0f);
    const float minD2=minSpacing*minSpacing; out.reserve(std::max(0,count));
    const int attempts=std::max(count,0)*20;
    for(int i=0;i<attempts&&static_cast<int>(out.size())<count;++i) {float px=x(rng),pz=z(rng),y=sampleBilinear(f,px,pz); if(y<minH||y>maxH) continue;
        bool near=false; for(const auto& a:out){float dx=(a.position.x-px)*f.spacing,dz=(a.position.z-pz)*f.spacing;if(dx*dx+dz*dz<minD2){near=true;break;}} if(!near) out.push_back({{px*f.spacing,y,pz*f.spacing},0.75f+u(rng)*0.8f,u(rng)*6.2831853f}); }
    return out;
}

std::vector<CityBuilding> generateProceduralCity(std::uint32_t seed,int bx,int bz,float block,float street) {
    std::vector<CityBuilding> out; bx=std::clamp(bx,1,100);bz=std::clamp(bz,1,100);std::mt19937 rng(seed);
    std::uniform_real_distribution<float> h(5.0f,36.0f),w(2.0f,std::max(2.1f,block*0.35f)),yaw(-0.04f,0.04f);
    const float pitch=block+street;
    for(int z=0;z<bz;++z)for(int x=0;x<bx;++x){const int nx=1+(rng()%3),nz=1+(rng()%3);
        for(int iz=0;iz<nz;++iz)for(int ix=0;ix<nx;++ix){glm::vec3 size(w(rng),h(rng),w(rng));
            glm::vec3 pos((x-bx*0.5f)*pitch+(ix+0.5f)*block/nx, size.y*0.5f,(z-bz*0.5f)*pitch+(iz+0.5f)*block/nz);
            out.push_back({pos,size,yaw(rng)});}}
    return out;
}

glm::vec3 displaceOcean(const glm::vec2& xz,float time,const std::vector<GerstnerWave>& waves) {
    glm::vec3 p(xz.x,0,xz.y);
    for(const auto& w:waves){glm::vec2 d=glm::length(w.direction)>1e-5f?glm::normalize(w.direction):glm::vec2(1,0);float k=6.2831853f/std::max(w.wavelength,0.01f);float c=std::sqrt(9.81f/k);float phase=k*glm::dot(d,xz)-c*w.speed*time;float q=w.steepness/std::max(k*w.amplitude*static_cast<float>(waves.size()),0.001f);p.x+=q*w.amplitude*d.x*std::cos(phase);p.z+=q*w.amplitude*d.y*std::cos(phase);p.y+=w.amplitude*std::sin(phase);} return p;
}
glm::vec3 oceanNormal(const glm::vec2& xz,float time,const std::vector<GerstnerWave>& waves,float e){glm::vec3 a=displaceOcean(xz+glm::vec2(e,0),time,waves)-displaceOcean(xz-glm::vec2(e,0),time,waves);glm::vec3 b=displaceOcean(xz+glm::vec2(0,e),time,waves)-displaceOcean(xz-glm::vec2(0,e),time,waves);return glm::normalize(glm::cross(b,a));}

ParticleSystem::ParticleSystem(std::size_t cap):m_capacity(std::max<std::size_t>(1,cap)){m_particles.reserve(m_capacity);}
void ParticleSystem::emit(const Particle& p){if(m_particles.size()<m_capacity)m_particles.push_back(p);}
void ParticleSystem::update(float dt,const glm::vec3& accel){dt=std::clamp(dt,0.0f,0.05f);for(auto& p:m_particles){p.velocity+=accel*dt;p.position+=p.velocity*dt;p.age+=dt;}m_particles.erase(std::remove_if(m_particles.begin(),m_particles.end(),[](const Particle& p){return p.age>=p.lifetime;}),m_particles.end());}

} // namespace WorldFeatures
