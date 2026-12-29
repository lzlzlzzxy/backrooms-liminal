#version 330 core
// Slow airborne dust motes that drift in the light cones of the tubes.
layout (location = 0) in vec3 aPos;
layout (location = 1) in float aBrightness;

uniform mat4 uView;
uniform mat4 uProjection;

out float vBrightness;

void main()
{
    vec4 viewPos = uView * vec4(aPos, 1.0);
    gl_Position = uProjection * viewPos;
    float d = max(-viewPos.z, 0.15);
    gl_PointSize = clamp(10.0 / d, 1.0, 3.4);
    vBrightness = aBrightness;
}
