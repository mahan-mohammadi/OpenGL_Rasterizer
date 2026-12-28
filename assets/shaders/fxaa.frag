#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;
uniform sampler2D uDisplay;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 p = 1.0 / vec2(textureSize(uDisplay, 0));
    vec2 uv = vTexCoord;
    vec3 m = texture(uDisplay, uv).rgb;
    float lm = luma(m);
    float nw = luma(texture(uDisplay, uv + p * vec2(-1, 1)).rgb);
    float ne = luma(texture(uDisplay, uv + p * vec2(1, 1)).rgb);
    float sw = luma(texture(uDisplay, uv + p * vec2(-1, -1)).rgb);
    float se = luma(texture(uDisplay, uv + p * vec2(1, -1)).rgb);
    float lo = min(lm, min(min(nw, ne), min(sw, se)));
    float hi = max(lm, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.0312, hi * 0.125)) {
        FragColor = vec4(m, 1.0); return;
    }
    vec2 dir = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) * 0.03125, 0.0078125);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), vec2(-8), vec2(8)) * p;
    vec3 a = 0.5 * (texture(uDisplay, uv - dir / 6.0).rgb + texture(uDisplay, uv + dir / 6.0).rgb);
    vec3 b = 0.5 * a + 0.25 * (texture(uDisplay, uv - dir * 0.5).rgb + texture(uDisplay, uv + dir * 0.5).rgb);
    float lb = luma(b);
    FragColor = vec4((lb < lo || lb > hi) ? a : b, 1.0);
}
