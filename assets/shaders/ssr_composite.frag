#version 330 core
layout(location=0) out vec4 Color;
layout(location=1) out vec4 Bright;
uniform sampler2D uHDR,uDepth,uNormal,uFallback,uFactor,uReflection;
uniform mat4 uProjection;
uniform float uBloomThreshold;
float linearDepth(float d){return uProjection[3][2]/(d*2.0-1.0+uProjection[2][2]);}
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy), size=textureSize(uDepth,0);
    Color=texelFetch(uHDR,p,0);
    vec4 nr=texelFetch(uNormal,p,0);
    float d=texelFetch(uDepth,p,0).r;
    if(d<1.0 && nr.a>0.0 && nr.a<0.65){
        vec3 n=normalize(nr.xyz); float z=linearDepth(d);
        ivec2 hs=textureSize(uReflection,0), center=p/2;
        vec4 total=vec4(0);float weights=0.0;
        // Bilateral reconstruction includes misses (zero confidence), preventing
        // thin silhouettes from leaking bright hits into unrelated geometry.
        for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
            ivec2 q=center+ivec2(x,y); if(any(lessThan(q,ivec2(0)))||any(greaterThanEqual(q,hs)))continue;
            ivec2 anchor=min(q*2+1,size-1);
            vec4 r=texelFetch(uNormal,anchor,0);
            float dz=abs(linearDepth(texelFetch(uDepth,anchor,0).r)-z);
            if(r.a<=0.0||r.a>=0.65||dot(r.xyz,r.xyz)<0.25)continue;
            vec2 offset=vec2(anchor-p); float w=exp(-dot(offset,offset)/7.0);
            w*=exp(-dz/max(0.025,0.018*z))*pow(max(dot(n,normalize(r.xyz)),0.0),24.0);
            w*=exp(-abs(nr.a-r.a)*16.0);
            total+=texelFetch(uReflection,q,0)*w;weights+=w;
        }
        if(weights>0.0001){
            vec4 hit=total/weights;
            vec3 factor=texelFetch(uFactor,p,0).rgb;
            vec3 oldSpecular=texelFetch(uFallback,p,0).rgb;
            Color.rgb=max(vec3(0),Color.rgb+hit.rgb*factor-oldSpecular*clamp(hit.a,0.0,1.0));
        }
    }
    // The existing skybox deliberately does not contribute to bloom.
    vec3 energy=d<1.0 ? Color.rgb*Color.a : vec3(0);
    Bright=vec4(dot(energy,vec3(0.2126,0.7152,0.0722))>uBloomThreshold?energy:vec3(0),1);
}
