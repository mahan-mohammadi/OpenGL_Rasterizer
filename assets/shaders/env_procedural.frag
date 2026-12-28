#version 330 core

out vec4 FragColor;
in vec3 vWorldPos;

uniform vec3 uSunDirection;
uniform vec3 uSunColor;

float hash21(vec2 p) { return fract(sin(dot(p, vec2(127.1,311.7))) * 43758.5453); }
float noise2(vec2 p) {
    vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
    return mix(mix(hash21(i),hash21(i+vec2(1,0)),f.x),
               mix(hash21(i+vec2(0,1)),hash21(i+vec2(1,1)),f.x),f.y);
}
float cloudFbm(vec2 p) {
    float v=0.0,a=0.55;
    for(int i=0;i<5;++i){v+=noise2(p)*a;p=p*2.03+vec2(17.1,9.2);a*=0.5;}
    return v;
}

void main()
{
    vec3 dir = normalize(vWorldPos);
    vec3 sunDir = normalize(-uSunDirection);

    float horizonFactor = smoothstep(-0.15, 0.55, dir.y);
    vec3 zenithColor = vec3(0.10, 0.22, 0.48);
    vec3 horizonColor = vec3(0.42, 0.48, 0.58);
    vec3 groundColor = vec3(0.06, 0.055, 0.05);

    vec3 envColor = (dir.y >= 0.0)
        ? mix(horizonColor, zenithColor, pow(clamp(dir.y, 0.0, 1.0), 0.6))
        : mix(horizonColor, groundColor, smoothstep(0.0, -0.45, dir.y));

    // Approximate single-scattering atmosphere (Rayleigh + strongly forward Mie).
    float sunDot = max(dot(dir, sunDir), 0.0);
    float zenithPath = 1.0 / max(dir.y + 0.12, 0.08);
    float rayleighPhase = 0.75 * (1.0 + sunDot * sunDot);
    float mieG = 0.78;
    float miePhase = (1.0-mieG*mieG) / pow(max(1.0+mieG*mieG-2.0*mieG*sunDot,0.025),1.5);
    vec3 betaR = vec3(5.8e-3, 13.5e-3, 33.1e-3);
    vec3 transmittance = exp(-betaR * min(zenithPath,18.0));
    vec3 scattered = (vec3(1.0)-transmittance) * (betaR * rayleighPhase * 18.0);
    envColor = mix(envColor, scattered + transmittance * envColor, 0.55);
    envColor += uSunColor * miePhase * 0.0025 * horizonFactor;

    // Procedural high/low cloud decks. They are intentionally low-frequency
    // so the generated environment remains stable across cubemap faces.
    if (dir.y > 0.015) {
        vec2 cloudUv = dir.xz / max(dir.y,0.08);
        float clouds = cloudFbm(cloudUv*1.8 + vec2(0.13,-0.07));
        float coverage = smoothstep(0.56,0.78,clouds) * smoothstep(0.015,0.12,dir.y);
        float cloudLight = 0.62 + 0.38*max(dot(dir,sunDir),0.0);
        envColor = mix(envColor, vec3(0.68,0.73,0.79)*cloudLight, coverage*0.72);
    }

    // Sun aureole, disk, and radially modulated crepuscular shafts.
    float aureole = pow(sunDot, 16.0) * 0.65;
    float sunDisk = smoothstep(0.996, 0.9995, sunDot) * 5.0;
    float shaftNoise = cloudFbm(dir.xz*22.0 + vec2(3.7,1.9));
    float shafts = pow(sunDot, 7.0) * smoothstep(0.35,0.82,shaftNoise) * 0.32;
    envColor += uSunColor * (aureole + sunDisk + shafts);

    // Subtle cool studio fill opposite the key light
    vec3 fillDir = normalize(vec3(-sunDir.x, 0.35, -sunDir.z));
    float fillAmt = pow(max(dot(dir, fillDir), 0.0), 4.0);
    envColor += vec3(0.14, 0.22, 0.38) * fillAmt * 0.45;

    FragColor = vec4(envColor, 1.0);
}
