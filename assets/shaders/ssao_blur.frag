#version 330 core
in vec2 vTexCoord;
out float FragColor;
uniform sampler2D uAO,uNormal;
void main() {
    vec4 center=texture(uNormal,vTexCoord);
    if(center.w<=0.0) { FragColor=1.0; return; }
    vec2 stepUV=1.0/vec2(textureSize(uAO,0));
    float sum=0.0, weightSum=0.0;
    for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
        vec2 uv=vTexCoord+vec2(x,y)*stepUV;
        vec4 nd=texture(uNormal,uv);
        if(nd.w<=0.0) continue;
        float w=exp(-float(x*x+y*y)/4.0-abs(nd.w-center.w)*12.0)*pow(max(dot(normalize(nd.xyz),normalize(center.xyz)),0.0),8.0);
        sum+=texture(uAO,uv).r*w; weightSum+=w;
    }
    FragColor=sum/max(weightSum,0.00001);
}
