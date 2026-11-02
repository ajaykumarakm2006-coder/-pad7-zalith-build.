#version 450
#include "fog.glsl"
layout(binding = 1) uniform CloudAppearance { vec4 ColorModulator; float FogCloudsEnd; };
layout(location=0) in vec4 cloudColor;
layout(location=1) in float cloudDistance;
layout(location=2) in float cloudAltitude;
layout(location=3) in vec2 cloudCoord;
layout(location=0) out vec4 fragColor;
void main() {
    float distanceFade = 1.0 - linear_fog_value(cloudDistance, 0.0, FogCloudsEnd);
    // Low-cost layered swirls, rather than GPU raymarched volumes.
    float large = sin(cloudCoord.x * 0.017) * sin(cloudCoord.y * 0.013);
    float detail = sin((cloudCoord.x + cloudCoord.y) * 0.043);
    float textureMask = clamp(0.86 + 0.11 * large + 0.05 * detail, 0.55, 1.0);
    float upperFace = smoothstep(-0.3, 4.6, cloudAltitude);
    float bright = clamp(dot(cloudColor.rgb, vec3(0.24,0.66,0.10)),0.0,1.0);
    float rim = smoothstep(0.48,0.96,bright) * upperFace;
    vec3 shade = mix(vec3(0.74,0.82,0.96), vec3(1.10,1.04,0.93), 
                     upperFace * 0.78 + rim * 0.22);
    vec3 color = min(cloudColor.rgb * shade + vec3(0.04,0.024,0.008)*rim, vec3(1.0));
    fragColor = vec4(color, clamp(cloudColor.a * textureMask * distanceFade, 0.0, 1.0));
}
