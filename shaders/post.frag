#version 330 core
// Analog "found footage" finishing pass: warm sickly grade, soft vignette,
// faint chromatic fringe near the corners and a low-amplitude 24 fps grain.
// There are deliberately no flashes, inversion or heavy glitch effects.

in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform float uTime;
uniform float uExposure;
uniform float uVignette;
uniform float uGrain;

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main()
{
    vec2 d = vUV - 0.5;
    float r2 = dot(d, d);

    // extremely small lateral chromatic aberration, growing at the corners
    vec2 ca = d * r2 * 0.0014;
    vec3 col;
    col.r = texture(uScene, vUV + ca).r;
    col.g = texture(uScene, vUV).g;
    col.b = texture(uScene, vUV - ca).b;

    col *= uExposure;

    // gentle highlight compression instead of a hard clip
    col = col / (1.0 + max(col - 0.82, 0.0) * 0.85);

    // slightly desaturated, yellow-green institutional grade
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(vec3(lum), col, 1.04);
    col *= vec3(1.015, 1.0, 0.965);
    col = (col - 0.5) * 1.04 + 0.5;

    // dark soft vignette (less than 40 percent at the extreme corners)
    float vdist = length(d * vec2(1.0, 1.12));
    float vig = 1.0 - smoothstep(0.30, 0.78, vdist);
    col *= mix(1.0 - uVignette, 1.025, vig);

    // subtle luminance grain updated 24 times per second
    float frame = floor(uTime * 24.0);
    float grain = hash12(gl_FragCoord.xy + vec2(frame * 17.3, frame * 9.1)) - 0.5;
    col += grain * uGrain * (0.55 + 0.45 * (1.0 - clamp(lum, 0.0, 1.0)));

    // barely visible horizontal scanline texture
    col *= 1.0 - 0.017 * (0.5 + 0.5 * sin(gl_FragCoord.y * 2.3));

    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
