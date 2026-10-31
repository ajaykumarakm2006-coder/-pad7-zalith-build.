#version 330
// Render original world at its original resolution. Bloom is accumulated from
// a separate low-res buffer and never blurs base textures or the HUD.
uniform sampler2D SceneSampler;
uniform sampler2D GlowSampler;
in vec2 texCoord;
out vec4 fragColor;
void main() {
    vec4 base = texture(SceneSampler, texCoord);
    vec3 light = texture(GlowSampler, texCoord).rgb;
    vec3 result = min(base.rgb + light * 0.28, vec3(1.0));
    fragColor = vec4(result, base.a);
}
