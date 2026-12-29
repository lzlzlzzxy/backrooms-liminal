#version 330 core
in float vBrightness;
out vec4 FragColor;

uniform vec3 uDustColor;

void main()
{
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(p, p);
    if (r2 > 1.0) discard;
    float a = pow(1.0 - r2, 2.2);
    FragColor = vec4(uDustColor * a * vBrightness * 0.42, 1.0);
}
