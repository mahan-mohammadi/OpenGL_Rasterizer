#version 330 core
// History stores premultiplied HDR radiance/confidence, and receiver world
// normal (octahedral), positive eye depth and perceptual roughness.
layout(location=0) out vec4 Resolved;
layout(location=1) out vec4 Geometry;
uniform sampler2D uCurrent,uDepth,uNormal,uHistory,uHistoryGeometry;
uniform mat4 uInvProjection,uInvView,uPrevView,uPrevProjection;
uniform int uHistoryValid;
vec2 octEncode(vec3 n){
    n/=abs(n.x)+abs(n.y)+abs(n.z);
    return n.z>=0.0?n.xy:(1.0-abs(n.yx))*mix(vec2(-1),vec2(1),step(vec2(0),n.xy));
}
vec3 octDecode(vec2 p){
    vec3 n=vec3(p,1.0-abs(p.x)-abs(p.y));
    n.xy+=mix(vec2(-1),vec2(1),step(n.xy,vec2(0)))*max(-n.z,0.0);
    return normalize(n);
}
vec3 reconstruct(ivec2 p,ivec2 size,float d){
    vec4 q=uInvProjection*vec4((vec2(p)+0.5)/vec2(size)*2.0-1.0,d*2.0-1.0,1.0);
    return q.xyz/q.w;
}
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy), size=textureSize(uDepth,0), hs=textureSize(uCurrent,0);
    ivec2 anchor=min(p*2+1,size-1);
    vec4 nr=texelFetch(uNormal,anchor,0);
    float d=texelFetch(uDepth,anchor,0).r;
    Resolved=vec4(0); Geometry=vec4(0,0,0,-1);
    if(d>=1.0||nr.a<=0.0||nr.a>=0.65||dot(nr.xyz,nr.xyz)<0.25)return;
    vec3 v=reconstruct(anchor,size,d), n=normalize(nr.xyz);
    vec3 worldN=normalize(mat3(uInvView)*n);
    Geometry=vec4(octEncode(worldN),-v.z,nr.a);
    vec4 now=texelFetch(uCurrent,p,0); Resolved=now;
    // Never drag history across a current miss. Conservative by design.
    if(uHistoryValid==0||now.a<0.015)return;
    vec4 prevV=uPrevView*uInvView*vec4(v,1);
    vec4 prevClip=uPrevProjection*prevV;
    if(prevClip.w<=0.0)return;
    vec3 prevNDC=prevClip.xyz/prevClip.w;
    vec2 uv=prevNDC.xy*0.5+0.5;
    if(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1)))||abs(prevNDC.z)>1.0)return;
    // The trace uses the odd full-resolution pixel of each 2x2 quad.
    // Reproject to that lattice, not normalized half-resolution UVs.
    vec2 prevPixel=uv*vec2(size)-0.5;
    vec2 lattice=(prevPixel-1.0)*0.5;
    // The final sample of an odd-sized dimension is clamped by the tracer.
    if(size.x>1 && size.x%2==1 && prevPixel.x>float(size.x-2)) lattice.x=float(hs.x-2)+prevPixel.x-float(size.x-2);
    if(size.y>1 && size.y%2==1 && prevPixel.y>float(size.y-2)) lattice.y=float(hs.y-2)+prevPixel.y-float(size.y-2);
    // Choose a nearest validated history tap; do not interpolate across edges.
    ivec2 hp=clamp(ivec2(floor(lattice+0.5)),ivec2(0),hs-1);
    vec4 g=texelFetch(uHistoryGeometry,hp,0);
    float expected=-prevV.z;
    if(g.w<=0.0||abs(g.w-nr.a)>0.08||abs(g.z-expected)>max(0.035,0.02*expected)||dot(octDecode(g.xy),worldN)<0.94)return;
    vec4 old=texelFetch(uHistory,hp,0);
    if(old.a<0.015)return;
    // Clip history in unpremultiplied HDR, using only nearby compatible hits.
    // Confidence is clamped separately so a stale bright hit cannot fill misses.
    vec3 center=now.rgb/max(now.a,0.0001), lo=center, hi=center;
    float minA=now.a,maxA=now.a;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        ivec2 q=p+ivec2(x,y);
        if(any(lessThan(q,ivec2(0)))||any(greaterThanEqual(q,hs)))continue;
        ivec2 a=min(q*2+1,size-1);
        vec4 r=texelFetch(uNormal,a,0);float zd=texelFetch(uDepth,a,0).r;
        if(zd>=1.0||r.a<=0.0||abs(r.a-nr.a)>0.08||dot(r.xyz,r.xyz)<0.25||dot(normalize(r.xyz),n)<0.94)continue;
        if(abs(reconstruct(a,size,zd).z-v.z)>max(0.035,-v.z*0.03))continue;
        vec4 s=texelFetch(uCurrent,q,0); minA=min(minA,s.a);maxA=max(maxA,s.a);
        if(s.a<0.015)continue;
        vec3 c=s.rgb/s.a;lo=min(lo,c);hi=max(hi,c);
    }
    vec3 clamped=clamp(old.rgb/old.a,lo,hi);
    float a=clamp(old.a,minA,maxA);
    float motion=length(prevPixel-vec2(anchor));
    // Surface reprojection is not exact reflected-hit reprojection: reduce
    // reliance on history for mirrors and fast camera movement.
    float weight=mix(0.35,0.78,smoothstep(0.02,0.45,nr.a))*exp(-motion*0.08);
    Resolved=mix(now,vec4(clamped*a,a),weight);
}
