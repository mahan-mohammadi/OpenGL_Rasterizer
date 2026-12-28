#version 430 core
in vec3 vWorld;in vec3 vNormal;in float vDepth;out vec4 FragColor;
void main(){vec3 N=normalize(vNormal),V=normalize(vec3(0,1,0));float fres=pow(1.0-max(dot(N,V),0.0),5.0);vec3 deep=vec3(.012,.095,.16),shallow=vec3(.035,.28,.34);vec3 c=mix(shallow,deep,clamp(vDepth/1800.0,0.,1.));c=mix(c,vec3(.55,.72,.78),fres*.65);float foam=smoothstep(.55,.8,abs(dFdx(vWorld.y))+abs(dFdy(vWorld.y)));c=mix(c,vec3(.75,.86,.88),foam*.35);FragColor=vec4(c,.82);}
