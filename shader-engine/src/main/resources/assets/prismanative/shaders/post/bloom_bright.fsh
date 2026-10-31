#version 330
// Screen-space luminance threshold. Preserves source scene alpha only in the
// final composite; this pass writes a low-resolution HDR-like glow mask in SDR.
uniform sampler2D InSampler;
in vec2 texCoord;
out vec4 fragColor;
void main() {
    vec3 rgb = max(texture(InSampler, texCoord).rgb, vec3(0.0));
    float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
    float gate = smoothstep(0.67, 0.96, luma);
    // Reduce false haloing around ordinary mid-tone block faces.
    fragColor = vec4(rgb * gate, 1.0);
}
