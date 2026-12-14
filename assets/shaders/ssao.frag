#version 330 core
in vec2 vTexCoord;
out float FragColor;
uniform sampler2D uDepth, uNormal;
uniform mat4 uProjection, uInvProjection;
uniform vec3 uKernel[16];
uniform float uRadius, uStrength;
uniform int uSamples;
vec3 position(vec2 uv) {
    vec4 p = uInvProjection * vec4(uv*2.0-1.0, texture(uDepth,uv).r*2.0-1.0, 1.0);
    return p.xyz/p.w;
}
void main() {
    vec4 nd = texture(uNormal,vTexCoord);
    if (nd.w <= 0.0) { FragColor=1.0; return; }
    vec3 n=normalize(nd.xyz), p=position(vTexCoord);
    float angle=6.2831853*fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(0.06711056,0.00583715))));
    vec3 ref=abs(n.z)<0.99 ? vec3(0,0,1) : vec3(0,1,0);
    vec3 t=normalize(cross(ref,n)), b=cross(n,t);
    mat3 basis=mat3(t*cos(angle)+b*sin(angle), -t*sin(angle)+b*cos(angle), n);
    float occ=0.0;
    for(int i=0;i<16;++i) {
        if(i>=uSamples) break;
        vec3 q=p+basis*uKernel[i]*uRadius;
        vec4 clip=uProjection*vec4(q,1);
        if(clip.w<=0.0) continue;
        vec2 uv=clip.xy/clip.w*0.5+0.5;
        if(any(lessThan(uv,vec2(0))) || any(greaterThan(uv,vec2(1)))) continue;
        float d=texture(uNormal,uv).w;
        if(d<=0.0) continue;
        float weight=smoothstep(0.0,1.0,uRadius/max(abs(p.z+d),0.0001));
        occ+= (d < -q.z-0.025 ? 1.0 : 0.0)*weight;
    }
    FragColor=clamp(1.0-uStrength*occ/float(max(uSamples,1)),0.0,1.0);
}
