#version 430 core
in float vLife;out vec4 FragColor;
void main(){vec2 q=gl_PointCoord*2.-1.;float r=dot(q,q);if(r>1.||vLife<=0.)discard;float a=(1.-r)*clamp(vLife,0.,1.);FragColor=vec4(vec3(1.0,.55,.18)*a,a);}
