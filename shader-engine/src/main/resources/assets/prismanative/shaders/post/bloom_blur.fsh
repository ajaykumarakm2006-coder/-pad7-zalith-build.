#version 330
// 9-tap separable Gaussian blur, processing a fixed 800x534 mobile buffer.
uniform sampler2D InSampler;
layout(std140) uniform SamplerInfo {
    vec2 OutSize;
    vec2 InSize;
};
layout(std140) uniform BlurDirection {
    vec2 Axis;
};
in vec2 texCoord;
out vec4 fragColor;
void main() {
    vec2 texel = Axis / max(InSize, vec2(1.0));
    vec3 result = texture(InSampler, texCoord).rgb * 0.227027;
    result += (texture(InSampler, texCoord + texel * 1.0).rgb
             + texture(InSampler, texCoord - texel * 1.0).rgb) * 0.1945946;
    result += (texture(InSampler, texCoord + texel * 2.0).rgb
             + texture(InSampler, texCoord - texel * 2.0).rgb) * 0.1216216;
    result += (texture(InSampler, texCoord + texel * 3.0).rgb
             + texture(InSampler, texCoord - texel * 3.0).rgb) * 0.0540541;
    result += (texture(InSampler, texCoord + texel * 4.0).rgb
             + texture(InSampler, texCoord - texel * 4.0).rgb) * 0.0162162;
    fragColor = vec4(result, 1.0);
}
