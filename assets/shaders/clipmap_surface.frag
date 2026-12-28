#version 430 core
in float vHeight;in vec3 vWorld;out vec4 FragColor;
void main(){float slope=clamp(abs(dFdx(vHeight))+abs(dFdy(vHeight)),0.,1.);vec3 grass=vec3(.12,.23,.095),rock=vec3(.31,.29,.25),high=vec3(.52,.49,.42);vec3 c=mix(grass,rock,smoothstep(.18,.55,slope));c=mix(c,high,smoothstep(5.0,9.0,vHeight));float detail=.94+.06*sin(vWorld.x*.7)*sin(vWorld.z*.63);FragColor=vec4(c*detail,1);}
