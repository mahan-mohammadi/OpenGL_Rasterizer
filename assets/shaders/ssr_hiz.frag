#version 330 core
out float Depth;
uniform sampler2D uSource;
uniform int uLevel; // -1: copy original depth, padding with sky
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy), size=textureSize(uSource,max(uLevel,0));
    if(uLevel<0){ Depth=any(greaterThanEqual(p,size))?1.0:texelFetch(uSource,p,0).r; return; }
    ivec2 a=p*2;
    Depth=1.0;
    for(int y=0;y<2;++y) for(int x=0;x<2;++x)
        Depth=min(Depth,texelFetch(uSource,min(a+ivec2(x,y),size-1),uLevel).r);
}
