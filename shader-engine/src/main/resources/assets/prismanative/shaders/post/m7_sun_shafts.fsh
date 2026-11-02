#version 330
// M7 real depth-buffer sky-occlusion shaft mask at reduced resolution.
// Uses the CPU-projected sun center; no hard-coded screen-space sun.
// Works in normal depth convention (sky depth=1). If this VulkanMod build
// uses reverse depth, turn off sun rays until tested and adapted.
uniform sampler2D DepthSampler;
layout(std140) uniform M7Scene {
    vec4 SunAndRain;
    vec4 CameraState;
    vec4 Switches;
    mat4 InverseViewProjection;
    vec4 Light0;
    vec4 Light1;
    vec4 Light2;
    vec4 Light3;
};
in vec2 texCoord;
out vec4 fragColor;

float skyVisibility(vec2 uv) {
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 0.0;
    float d = texture(DepthSampler, uv).r;
    return step(0.999999, d);
}
void main() {
    if (SunAndRain.z < 0.01 || Switches.y < 0.5 || CameraState.x > 0.5) {
        fragColor = vec4(0.0);
        return;
    }
    vec2 center = SunAndRain.xy;
    // A covered sun must not emit through walls just because another part
    // of the screen has clear sky. Never clamp off-screen samples to edges.
    float sourceVisibility = skyVisibility(center);
    if (sourceVisibility < 0.5) { fragColor = vec4(0.0); return; }
    vec2 delta = center - texCoord;
    float dist = length(delta);
    if (dist > 1.25) { fragColor = vec4(0.0); return; }
    vec2 stepUv = delta * 0.105;
    float sky = 0.0;
    for (int i = 0; i < 8; i++) {
        sky += skyVisibility(texCoord + stepUv * float(i + 1));
    }
    sky *= 0.125;
    float cone = exp(-dist * 3.35);
    float beams = sky * cone * SunAndRain.z * sourceVisibility;
    fragColor = vec4(vec3(1.0, 0.81, 0.53) * beams, 1.0);
}
