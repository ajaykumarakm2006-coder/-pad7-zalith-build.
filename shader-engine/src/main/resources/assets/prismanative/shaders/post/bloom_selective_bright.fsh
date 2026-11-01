#version 330
// LDR bright pixels; warm bias reduces bloom from blue sky.
uniform sampler2D InSampler;
in vec2 texCoord;
out vec4 fragColor;
void main() {
    vec3 rgb = texture(InSampler, texCoord).rgb;
    float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
    float gate = smoothstep(0.73, 0.94, luma);
    float warm = smoothstep(-0.05, 0.25, rgb.r - rgb.b);
    gate *= mix(0.56, 1.0, warm);
    fragColor = vec4(rgb * gate, 1.0);
}
