#version 450
// PrismaNative Cloudscape: native VulkanMod POSITION_COLOR cloud draw path.
// Independent of terrain. No additional textures or GPU render targets.
layout(binding = 0) uniform CloudMatrices {
    mat4 MVP;
    vec3 ModelOffset;
};
layout(binding = 1) uniform CloudAppearance {
    vec4 ColorModulator;
    float FogCloudsEnd;
};
layout(location = 0) in vec3 Position;
layout(location = 1) in vec4 Color;
layout(location = 0) out vec4 cloudColor;
layout(location = 1) out float cloudDistance;
layout(location = 2) out float cloudAltitude;
void main() {
    gl_Position = MVP * vec4(Position, 1.0);
    vec3 cameraRelative = Position + ModelOffset;
    cloudDistance = length(cameraRelative);
    cloudAltitude = Position.y;
    cloudColor = Color * ColorModulator;
}
