#version 430 core
uniform sampler2D uDisplacement;uniform mat4 uViewProjection;uniform vec3 uCamera;uniform float uExtent;
out vec3 vWorld;out vec3 vNormal;out float vDepth;
const ivec2 corner[6]=ivec2[6](ivec2(0,0),ivec2(0,1),ivec2(1,0),ivec2(1,0),ivec2(0,1),ivec2(1,1));
void main(){int cell=gl_VertexID/6;ivec2 c=corner[gl_VertexID%6];int x=cell%128,y=cell/128;vec2 uv=(vec2(x,y)+vec2(c))/128.0;vec2 world=(uv-.5)*uExtent+uCamera.xz;
 ivec2 sz=textureSize(uDisplacement,0);vec2 sampleUv=world/512.0;ivec2 t=ivec2(fract(sampleUv)*vec2(sz));float h=texelFetch(uDisplacement,t,0).r*28.0;
 float hx=texelFetch(uDisplacement,(t+ivec2(1,0))%sz,0).r*28.0, hz=texelFetch(uDisplacement,(t+ivec2(0,1))%sz,0).r*28.0;
 vWorld=vec3(world.x,-2.0+h,world.y);vNormal=normalize(vec3(h-hx,1.8,h-hz));vDepth=length(vWorld-uCamera);gl_Position=uViewProjection*vec4(vWorld,1);}
