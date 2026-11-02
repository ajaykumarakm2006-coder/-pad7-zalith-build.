#version 450
// Native VulkanMod cloud mesh with gently varying cloud-top geometry.
// Shared vertex offsets preserve edge continuity; no new draw or sampler.
layout(binding = 0) uniform CloudMatrices { mat4 MVP; vec3 ModelOffset; };
layout(binding = 1) uniform CloudAppearance { vec4 ColorModulator; float FogCloudsEnd; };
layout(location=0) in vec3 Position;
layout(location=1) in vec4 Color;
layout(location=0) out vec4 cloudColor;
layout(location=1) out float cloudDistance;
layout(location=2) out float cloudAltitude;
layout(location=3) out vec2 cloudCoord;
void main() {
    vec3 p = Position;
    if (p.y >= 3.9) {
        // Only the top four-unit cloud plane is varied; no gameplay terrain.
        p.y += 0.95 * sin(p.x * 0.013) + 0.64 * sin(p.z * 0.017);
    }
    gl_Position = MVP * vec4(p, 1.0);
    cloudDistance = length(p + ModelOffset);
    cloudAltitude = p.y;
    cloudCoord = p.xz + ModelOffset.xz;
    cloudColor = Color * ColorModulator;
}
