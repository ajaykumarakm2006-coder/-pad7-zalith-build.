#version 450
#include "fog.glsl"
layout(binding = 1) uniform CloudAppearance {
    vec4 ColorModulator;
    float FogCloudsEnd;
};
layout(location = 0) in vec4 cloudColor;
layout(location = 1) in float cloudDistance;
layout(location = 2) in float cloudAltitude;
layout(location = 0) out vec4 fragColor;
void main() {
    float distanceFade = 1.0 - linear_fog_value(cloudDistance, 0.0, FogCloudsEnd);
    // Gentle pearl highlights and cooler low-altitude shadowing.
    // CloudRenderer's vertex color already encodes cloud face brightness.
    float luminance = dot(cloudColor.rgb, vec3(0.23, 0.66, 0.11));
    float pearl = smoothstep(0.18, 0.95, luminance);
    float upperFace = smoothstep(-2.0, 2.5, cloudAltitude);
    vec3 coolShade = vec3(0.79, 0.88, 1.02);
    vec3 warmHighlight = vec3(1.12, 1.045, 0.96);
    vec3 grade = mix(coolShade, warmHighlight, 0.45 * pearl + 0.55 * upperFace);
    vec3 skyScattering = vec3(0.025, 0.04, 0.07) * (1.0 - upperFace);
    fragColor = vec4(clamp(cloudColor.rgb * grade + skyScattering * distanceFade,
                          vec3(0.0), vec3(1.0)),
                     clamp(cloudColor.a * distanceFade, 0.0, 1.0));
}
