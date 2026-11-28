#version 330 core

out vec4 FragColor;
in vec3 vWorldPos;

uniform vec3 uSunDirection;
uniform vec3 uSunColor;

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

    // Horizon atmospheric warmth near the sun azimuth
    float sunDot = max(dot(dir, sunDir), 0.0);
    float horizonGlow = pow(1.0 - abs(dir.y), 6.0) * (0.25 + 0.75 * sunDot);
    envColor += uSunColor * horizonGlow * 0.22 * horizonFactor;

    // Soft sun aureole and HDR sun disk
    float aureole = pow(sunDot, 16.0) * 0.65;
    float sunDisk = smoothstep(0.996, 0.9995, sunDot) * 5.0;
    envColor += uSunColor * (aureole + sunDisk);

    // Subtle cool studio fill opposite the key light
    vec3 fillDir = normalize(vec3(-sunDir.x, 0.35, -sunDir.z));
    float fillAmt = pow(max(dot(dir, fillDir), 0.0), 4.0);
    envColor += vec3(0.14, 0.22, 0.38) * fillAmt * 0.45;

    FragColor = vec4(envColor, 1.0);
}
