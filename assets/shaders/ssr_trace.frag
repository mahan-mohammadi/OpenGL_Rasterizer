#version 330 core
out vec4 Reflection; // confidence-premultiplied linear HDR
uniform sampler2D uDepth,uNormal,uHDR,uHiZ;
uniform mat4 uProjection,uInvProjection;
uniform int uMaxLevel,uSteps;
vec3 reconstruct(vec2 uv,float z){vec4 p=uInvProjection*vec4(uv*2.0-1.0,z*2.0-1.0,1.0);return p.xyz/p.w;}
vec3 project(vec3 p){vec4 q=uProjection*vec4(p,1.0);return q.xyz/q.w*0.5+0.5;}
float linearDepth(float d){return uProjection[3][2]/(d*2.0-1.0+uProjection[2][2]);}
void main(){
    Reflection=vec4(0);
    ivec2 size=textureSize(uDepth,0), pix=min(ivec2(gl_FragCoord.xy)*2+1,size-1);
    vec2 uv=(vec2(pix)+0.5)/vec2(size);
    vec4 nr=texelFetch(uNormal,pix,0);
    float z=texelFetch(uDepth,pix,0).r;
    if(z>=1.0 || nr.a<=0.0 || nr.a>=0.65) return;
    vec3 n=normalize(nr.xyz), pos=reconstruct(uv,z), ray=reflect(normalize(pos),n);
    // Single-layer nearest-depth tracing is conservative for rays going away from camera.
    if(ray.z>=-0.015) return;
    vec3 a=project(pos+n*0.035+ray*0.06), b=project(pos+ray*20.0);
    if(a.z>=1.0 || any(lessThan(a.xy,vec2(0))) || any(greaterThanEqual(a.xy,vec2(1)))) return;
    vec3 delta=b-a;
    if(delta.z<=0.0) return;
    vec2 start=a.xy*vec2(size), dir=delta.xy*vec2(size);
    if(length(dir)<0.75) return;
    float end=1.0;
    for(int i=0;i<2;++i){
        if(dir[i]>0.00001) end=min(end,(float(size[i])-0.001-start[i])/dir[i]);
        else if(dir[i]<-0.00001) end=min(end,(0.001-start[i])/dir[i]);
    }
    end=min(end,(0.999999-a.z)/delta.z);
    if(end<=0.0) return;
    float eps=0.005/max(max(abs(dir.x),abs(dir.y)),1.0);
    float t=min(end,1.5/max(max(abs(dir.x),abs(dir.y)),1.0));
    int level=min(3,uMaxLevel);
    for(int iter=0;iter<256;++iter){
        if(iter>=uSteps*4 || t>=end) break;
        vec2 p=start+dir*t;
        float cellSize=exp2(float(level));
        ivec2 cell=ivec2(floor(p/cellSize));
        vec2 boundary=(vec2(cell)+step(vec2(0),dir))*cellSize;
        float tx=abs(dir.x)<0.00001?1e20:(boundary.x-start.x)/dir.x;
        float ty=abs(dir.y)<0.00001?1e20:(boundary.y-start.y)/dir.y;
        float next=min(end,max(t+eps,min(tx,ty)));
        float sceneZ=texelFetch(uHiZ,cell,level).r;
        if(sceneZ>=1.0 || a.z+delta.z*next<sceneZ){
            t=next+eps; level=min(level+1,uMaxLevel); continue;
        }
        if(level>0){--level;continue;}
        float hitT=(sceneZ-a.z)/delta.z;
        // If already behind the surface at cell entry, accept only a shallow overlap.
        float sampleT=max(t,hitT);
        float rayZ=a.z+delta.z*sampleT;
        float depthError=linearDepth(rayZ)-linearDepth(sceneZ);
        if(sampleT<=next && sceneZ<1.0 && depthError>=-0.005 && depthError<0.12+0.012*linearDepth(sceneZ)){
            vec2 hitUV=(start+dir*sampleT)/vec2(size);
            ivec2 hitPix=clamp(ivec2(hitUV*vec2(size)),ivec2(0),size-1);
            vec3 hitN=texelFetch(uNormal,hitPix,0).xyz;
            if(dot(hitN,hitN)>0.25 && dot(normalize(hitN),-ray)>0.05 && distance(vec2(hitPix),vec2(pix))>2.0){
                float edge=min(min(hitUV.x,hitUV.y),min(1.0-hitUV.x,1.0-hitUV.y));
                float confidence=smoothstep(0.0,0.12,edge)*(1.0-smoothstep(0.25,0.65,nr.a));
                confidence*=smoothstep(0.05,0.35,dot(normalize(hitN),-ray));
                confidence*=1.0-smoothstep(0.025,0.12+0.012*linearDepth(sceneZ),max(0.0,depthError));
                // Reject abrupt depth cliffs near the hit; avoid streaking across silhouettes.
                float slope=0.0;
                for(int k=0;k<4;++k){
                    ivec2 off= k==0?ivec2(1,0):k==1?ivec2(-1,0):k==2?ivec2(0,1):ivec2(0,-1);
                    float d=texelFetch(uDepth,clamp(hitPix+off,ivec2(0),size-1),0).r;
                    slope=max(slope,abs(linearDepth(d)-linearDepth(sceneZ)));
                }
                confidence*=1.0-smoothstep(0.08,0.35,slope/max(1.0,linearDepth(sceneZ)*0.3));
                Reflection=vec4(textureLod(uHDR,hitUV,nr.a*4.0).rgb*confidence,confidence);
                return;
            }
        }
        t=next+eps; level=min(1,uMaxLevel);
    }
}
