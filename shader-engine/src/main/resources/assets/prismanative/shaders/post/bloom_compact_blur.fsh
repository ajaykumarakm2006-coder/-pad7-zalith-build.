#version 330
// M6 single 3x3 bloom blur: nine reads, one offscreen pass.
uniform sampler2D InSampler;
layout(std140) uniform SamplerInfo { vec2 OutSize; vec2 InSize; };
in vec2 texCoord;
out vec4 fragColor;
void main() {
    vec2 d = 1.7 / max(InSize, vec2(1.0));
    vec3 c = texture(InSampler, texCoord).rgb * 0.25;
    c += (texture(InSampler, texCoord + vec2(d.x, 0)).rgb
       +  texture(InSampler, texCoord - vec2(d.x, 0)).rgb
       +  texture(InSampler, texCoord + vec2(0, d.y)).rgb
       +  texture(InSampler, texCoord - vec2(0, d.y)).rgb) * 0.125;
    c += (texture(InSampler, texCoord + d).rgb
       +  texture(InSampler, texCoord - d).rgb
       +  texture(InSampler, texCoord + vec2(-d.x, d.y)).rgb
       +  texture(InSampler, texCoord + vec2(d.x, -d.y)).rgb) * 0.0625;
    fragColor = vec4(c, 1.0);
}
