#version 430 core
layout(std430,binding=0) readonly buffer ClipVertices { vec4 vertices[]; };
uniform mat4 uViewProjection;uniform int uSide;uniform int uLevel;
out float vHeight;out vec3 vWorld;
const ivec2 corner[6]=ivec2[6](ivec2(0,0),ivec2(0,1),ivec2(1,0),ivec2(1,0),ivec2(0,1),ivec2(1,1));
void main(){int cell=gl_VertexID/6;int tri=gl_VertexID%6;int x=cell%(uSide-1),y=cell/(uSide-1);ivec2 c=corner[tri];
 if(uLevel>0&&abs(x-64)<(24+8*uLevel)&&abs(y-64)<(24+8*uLevel)){gl_Position=vec4(2,2,2,1);vHeight=0;vWorld=vec3(0);return;}
 int index=uLevel*uSide*uSide+(y+c.y)*uSide+x+c.x;vec4 p=vertices[index];vHeight=p.y;vWorld=p.xyz;gl_Position=uViewProjection*vec4(p.xyz,1);}
