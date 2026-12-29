#version 330 core
// Camera-facing additive halo drawn around luminescent panels.
layout (location = 0) in vec2 aCorner;

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uCenter;
uniform vec3 uRight;
uniform vec3 uUp;
uniform float uSize;

out vec2 vUV;

void main()
{
    vUV = aCorner;
    vec3 world = uCenter + (uRight * aCorner.x + uUp * aCorner.y) * uSize;
    gl_Position = uProjection * uView * vec4(world, 1.0);
}
