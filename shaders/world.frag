#version 330 core
// Lit surface shader for the backrooms.
// - all diffuse / gloss textures are generated procedurally at startup
// - every light is a point light tied to a visible luminaire, with distance attenuation
// - exponential fog fades geometry into the amber haze
// - a dithered fade is used only by the distant watcher silhouette

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in float vDamp;

out vec4 FragColor;

uniform sampler2D uTexture;
uniform int uUseTexture;
uniform vec4 uTint;
uniform float uSpecular;
uniform float uShininess;
uniform float uEmissive;
uniform float uFade;

uniform vec3 uViewPos;
uniform vec3 uAmbientColor;
uniform vec3 uFogColor;
uniform float uFogDensity;

const int MAX_LIGHTS = 24;
uniform int uLightCount;
uniform vec3 uLightPos[MAX_LIGHTS];
uniform vec3 uLightColor[MAX_LIGHTS];
uniform float uLightIntensity[MAX_LIGHTS];
uniform float uLightRange[MAX_LIGHTS];

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main()
{
    // Cross-dissolve used by the watcher when approached. No alpha sorting needed.
    if (uFade < 0.999)
    {
        float n = hash12(gl_FragCoord.xy + vec2(17.0, 31.0));
        if (n > uFade) discard;
    }

    vec4 texel = vec4(1.0);
    if (uUseTexture == 1) texel = texture(uTexture, vUV);

    vec3 albedo = texel.rgb * uTint.rgb;

    if (uEmissive > 0.001)
    {
        FragColor = vec4(albedo * uEmissive, 1.0);
        return;
    }

    float gloss = (uUseTexture == 1) ? texel.a * vDamp : 0.0;
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uViewPos - vWorldPos);
    vec3 lighting = uAmbientColor * albedo;

    for (int i = 0; i < uLightCount; ++i)
    {
        vec3 toLight = uLightPos[i] - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);

        // Smooth cutoff at the fixture's effective radius; inverse-square-like
        // falloff in between. All values are real scene distances in metres.
        float ratio = clamp(1.0 - pow(dist / uLightRange[i], 4.0), 0.0, 1.0);
        float attenuation = (ratio * ratio) / (dist * dist + 0.55);

        // slightly wrapped Lambert term keeps grazing surfaces readable
        float ndl = clamp(dot(N, L) * 0.93 + 0.07, 0.0, 1.0);
        vec3 radiance = uLightColor[i] * uLightIntensity[i] * attenuation;

        // The fluorescent fixtures are recessed, downward-facing troffers.
        // They mostly light the floor and walls; upward-facing ceiling
        // surfaces receive little direct light. This keeps the acoustic tile
        // grid readable instead of blowing out around each tube.
        float hemi = 0.20 + 0.80 * smoothstep(-0.92, -0.35, N.y);
        lighting += radiance * albedo * ndl * hemi;

        vec3 H = normalize(V + L);
        float spec = pow(max(dot(N, H), 0.0), uShininess);
        float specAmount = uSpecular + (0.82 - uSpecular) * clamp(gloss, 0.0, 1.0);
        lighting += radiance * spec * specAmount * (0.35 + gloss) * hemi;
    }

    float viewDist = length(uViewPos - vWorldPos);
    float fogAmount = 1.0 - exp(-uFogDensity * viewDist);
    vec3 color = mix(lighting, uFogColor, clamp(fogAmount, 0.0, 1.0));

    FragColor = vec4(color, 1.0);
}
