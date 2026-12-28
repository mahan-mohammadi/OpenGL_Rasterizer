#version 430 core
layout(std430,binding=0) readonly buffer ParticleData{vec4 particle[];};
uniform mat4 uViewProjection;uniform int uCount;
out float vLife;
void main(){uint i=uint(gl_VertexID);vec4 p=particle[i*2];vLife=p.w;gl_Position=uViewProjection*vec4(p.xyz,1.);gl_PointSize=clamp(5.0/max(gl_Position.w,.2),1.,5.);}
