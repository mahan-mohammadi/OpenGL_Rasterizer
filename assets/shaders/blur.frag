#version 330 core

out vec4 FragColor;
in vec2 vTexCoord;

uniform sampler2D uImage;
uniform int uHorizontal;
uniform int uFilter; // 0 Gaussian, 1 downsample, 2 tent upsample

const float weight[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

void main()
{
    vec2 texOffset = 1.0 / vec2(textureSize(uImage, 0));
    if (uFilter == 1) {
        vec2 d = texOffset * 0.5;
        vec3 c = texture(uImage, vTexCoord + vec2(-d.x,-d.y)).rgb
               + texture(uImage, vTexCoord + vec2( d.x,-d.y)).rgb
               + texture(uImage, vTexCoord + vec2(-d.x, d.y)).rgb
               + texture(uImage, vTexCoord + vec2( d.x, d.y)).rgb;
        FragColor = vec4(c * 0.25, 1.0);
        return;
    }
    if (uFilter == 2) {
        vec3 c = vec3(0.0);
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                float w = float((2-abs(x))*(2-abs(y)));
                c += texture(uImage, vTexCoord + vec2(x,y)*texOffset).rgb*w;
            }
        FragColor = vec4(c / 16.0, 0.0);
        return;
    }
    vec3 result = texture(uImage, vTexCoord).rgb * weight[0];

    if (uHorizontal != 0)
    {
        for (int i = 1; i < 5; ++i)
        {
            result += texture(uImage, vTexCoord + vec2(texOffset.x * float(i), 0.0)).rgb * weight[i];
            result += texture(uImage, vTexCoord - vec2(texOffset.x * float(i), 0.0)).rgb * weight[i];
        }
    }
    else
    {
        for (int i = 1; i < 5; ++i)
        {
            result += texture(uImage, vTexCoord + vec2(0.0, texOffset.y * float(i))).rgb * weight[i];
            result += texture(uImage, vTexCoord - vec2(0.0, texOffset.y * float(i))).rgb * weight[i];
        }
    }

    FragColor = vec4(result, 1.0);
}
