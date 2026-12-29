#version 330 core
// Soft fluorescent bloom. Blended additively onto the lit frame buffer.
in vec2 vUV;
out vec4 FragColor;

uniform vec3 uColor;
uniform float uIntensity;

void main()
{
    float r2 = dot(vUV, vUV);
    if (r2 > 1.0) discard;
    float wide = pow(max(0.0, 1.0 - r2), 3.0) * 0.62;
    float core = exp(-r2 * 14.0) * 0.38;
    float a = wide + core;
    FragColor = vec4(uColor * uIntensity * a, 1.0);
}
