#version 330 core

out vec4 FragColor;
in vec2 vTexCoord;

// Unified cinematic post-FX pass:
// uMode == 0: Crepuscular God Rays (radial sun-shaft scattering)
// uMode == 1: Anamorphic horizontal lens flare streak
// uMode == 2: Motion Bloom (camera velocity-aligned directional HDR smear)
uniform int uMode;
uniform sampler2D uBrightTexture;
uniform sampler2D uSceneTexture;
uniform sampler2D uDepthTexture;
uniform vec2 uSunScreenUV;
uniform float uSunVisible;
uniform float uDecay;
uniform vec2 uMotionDir;
uniform float uThreshold;

void main()
{
    if (uMode == 0)
    {
        if (uSunVisible <= 0.001)
        {
            FragColor = vec4(0.0);
            return;
        }
        const int NUM_SAMPLES = 36;
        vec2 delta = (vTexCoord - uSunScreenUV) * (0.85 / float(NUM_SAMPLES));
        vec2 uv = vTexCoord;
        float illuminationDecay = 1.0;
        vec3 accum = vec3(0.0);
        for (int i = 0; i < NUM_SAMPLES; ++i)
        {
            uv -= delta;
            if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) continue;
            float depth = textureLod(uDepthTexture, uv, 0.0).r;
            // Only sky/distant pixels radiate sun shafts.
            float skyMask = smoothstep(0.992, 0.9995, depth);
            vec3 sampleCol = texture(uSceneTexture, uv).rgb * skyMask;
            sampleCol = min(sampleCol, vec3(5.0));
            accum += sampleCol * illuminationDecay * 0.055;
            illuminationDecay *= uDecay;
        }
        FragColor = vec4(accum * uSunVisible, 1.0);
        return;
    }

    if (uMode == 1)
    {
        // Wide horizontal anamorphic lens flare streak tinted cool cyan-blue.
        vec2 texel = 1.0 / vec2(textureSize(uBrightTexture, 0));
        vec3 streak = vec3(0.0);
        float totalW = 0.0;
        const int RADIUS = 18;
        for (int i = -RADIUS; i <= RADIUS; ++i)
        {
            float fi = float(i);
            float w = exp(-(fi * fi) / 72.0);
            vec2 off = vec2(fi * texel.x * 3.5, 0.0);
            vec3 s = texture(uBrightTexture, clamp(vTexCoord + off, 0.001, 0.999)).rgb;
            streak += s * w;
            totalW += w;
        }
        streak = (streak / max(totalW, 1e-4)) * vec3(0.55, 0.78, 1.35);
        FragColor = vec4(streak, 1.0);
        return;
    }

    // uMode == 2: Motion Bloom directional HDR streak driven by camera velocity.
    float speed = length(uMotionDir);
    if (speed < 1e-4)
    {
        FragColor = vec4(0.0);
        return;
    }
    vec2 dir = uMotionDir / speed;
    float smearLen = min(speed * 0.08, 0.06);
    vec3 accum = vec3(0.0);
    const int TAPS = 10;
    for (int i = 0; i < TAPS; ++i)
    {
        float t = (float(i) / float(TAPS - 1)) - 0.5;
        vec2 uv = clamp(vTexCoord + dir * (t * smearLen), 0.001, 0.999);
        vec3 s = texture(uBrightTexture, uv).rgb;
        float w = 1.0 - abs(t) * 1.4;
        accum += s * max(w, 0.0);
    }
    FragColor = vec4(accum * 0.22, 1.0);
}
