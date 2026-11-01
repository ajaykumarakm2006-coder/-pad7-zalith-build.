#version 450
#include "fog.glsl"
layout(binding = 1) uniform CloudAppearance { vec4 ColorModulator; float FogCloudsEnd; };
layout(location = 0) in vec4 cloudColor;
layout(location = 1) in float cloudDistance;
layout(location = 2) in float cloudAltitude;
layout(location = 0) out vec4 fragColor;
void main() {
    float fade = 1.0 - linear_fog_value(cloudDistance, 0.0, FogCloudsEnd);
    // Richer top and cooler underside, cell variation is already CPU baked.
    float top = smoothstep(0.0, 4.0, cloudAltitude);
    float light = clamp(dot(cloudColor.rgb, vec3(0.24, 0.68, 0.08)), 0.0, 1.0);
    float edge = smoothstep(0.48, 0.91, light);
    vec3 grade = mix(vec3(0.77, 0.85, 1.02), vec3(1.10, 1.055, 0.95),
                     top * 0.72 + edge * 0.28);
    vec3 rim = vec3(0.047, 0.031, 0.009) * edge * top;
    fragColor = vec4(min(cloudColor.rgb * grade + rim, vec3(1.0)),
                     clamp(cloudColor.a * fade, 0.0, 1.0));
}
