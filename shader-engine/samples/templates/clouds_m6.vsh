#version 450
// CPU-graded cloud grid; no extra draws or descriptors.
layout(binding = 0) uniform CloudMatrices { mat4 MVP; vec3 ModelOffset; };
layout(binding = 1) uniform CloudAppearance { vec4 ColorModulator; float FogCloudsEnd; };
layout(location = 0) in vec3 Position;
layout(location = 1) in vec4 Color;
layout(location = 0) out vec4 cloudColor;
layout(location = 1) out float cloudDistance;
layout(location = 2) out float cloudAltitude;
void main() {
    gl_Position = MVP * vec4(Position, 1.0);
    cloudDistance = length(Position + ModelOffset);
    cloudAltitude = Position.y;
    cloudColor = Color * ColorModulator;
}
