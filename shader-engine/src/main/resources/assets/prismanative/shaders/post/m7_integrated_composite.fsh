#version 330
// One integrated M7 post-composite: selective bloom, depth-aware underwater
// absorption/caustics, sun shafts, and 4 cached CPU-collected local lights.
// Existing game world color/depth and HUD/gameplay are not modified.
uniform sampler2D SceneSampler;
uniform sampler2D GlowSampler;
uniform sampler2D RaysSampler;
uniform sampler2D DepthSampler;
layout(std140) uniform M7Scene {
    vec4 SunAndRain; // screen sun XY, daylight strength, precipitation
    vec4 CameraState; // camera underwater, time seconds, sky darkness, effect strength
    vec4 Switches; // bloom, sun rays, underwater, local lights
    mat4 InverseViewProjection;
    vec4 Light0;
    vec4 Light1;
    vec4 Light2;
    vec4 Light3;
};
in vec2 texCoord;
out vec4 fragColor;

vec3 relativeWorld(float depth) {
    // Certified VulkanMod Matrix4fM uses JOML zZeroToOne=true.
    // The inverse therefore expects Vulkan depth directly, not OpenGL 2*z-1.
    // VulkanMod's remapped screenquad supplies top-origin texture UVs.
    vec4 clip = vec4(texCoord.x * 2.0 - 1.0, 1.0 - texCoord.y * 2.0, depth, 1.0);
    vec4 world = InverseViewProjection * clip;
    float w = abs(world.w) < 1.0e-7 ? (world.w < 0.0 ? -1.0e-7 : 1.0e-7) : world.w;
    return world.xyz / w;
}

float lightFalloff(vec3 position, vec4 lightSource) {
    if (lightSource.w <= 0.0) return 0.0;
    vec3 delta = position - lightSource.xyz;
    float dist2 = dot(delta, delta);
    float radius2 = lightSource.w * lightSource.w;
    float attenuation = max(0.0, 1.0 - dist2 / radius2);
    return attenuation * attenuation;
}
void main() {
    vec4 original = texture(SceneSampler, texCoord);
    vec3 shaded = original.rgb;
    float depth = texture(DepthSampler, texCoord).r;
    // Perspective geometry beyond ten blocks also has depth > 0.995.
    // Only the clear-depth value is sky; retain distant submerged geometry.
    bool worldSurface = depth < 0.999999;
    vec3 position = vec3(0.0);
    if (worldSurface && (Switches.z > 0.5 || Switches.w > 0.5)) {
        position = relativeWorld(depth);
    }

    // Respect Minecraft's baked night lightmap: never introduce a fake daytime
    // ambient term at night. Warm sun coloring only on brighter daylight.
    float sunlight = clamp(SunAndRain.z * (1.0 - CameraState.z), 0.0, 1.0);
    float warmth = sunlight * 0.047 * CameraState.w;
    shaded *= vec3(1.0 + warmth, 1.0 + warmth * 0.30, 1.0 - warmth * 0.21);

    // Actual camera-fluid switch. Depth absorption is per pixel, so a lake
    // horizon doesn't receive the same fog as a nearby submerged block.
    if (Switches.z > 0.5 && CameraState.x > 0.5) {
        float distance = worldSurface ? clamp(length(position), 0.0, 70.0) : 70.0;
        float visibility = exp(-distance * 0.036);
        // Bound scattering by the existing scene brightness. A fixed aqua
        // source would turn a pitch-black submerged cave into a glowing lake.
        float sceneLight = max(shaded.r, max(shaded.g, shaded.b));
        vec3 waterMedium = vec3(0.055, 0.235, 0.31) * sceneLight;
        shaded = mix(waterMedium, shaded * vec3(0.78, 0.93, 0.91), visibility);
        if (worldSurface && sunlight > 0.01) {
            vec3 normal = normalize(cross(dFdx(position), dFdy(position)) + vec3(1.0e-5));
            float upward = abs(normal.y);
            float caustic = sin(position.x * 0.92 + CameraState.y * 0.13
                              + sin(position.z * 0.56))
                          * sin(position.z * 1.08 - CameraState.y * 0.19);
            float intensity = (caustic * caustic) * 0.045 * sunlight * upward;
            shaded += vec3(0.34, 0.81, 0.87) * intensity * visibility;
        }
    }
    if (worldSurface && Switches.w > 0.5) {
        // Limited screen-space local illumination. Camera-relative CPU sources
        // are rebuilt in a small neighborhood. No shadow visibility test;
        // this is NOT a complete point-light shadow renderer.
        float illuminance = lightFalloff(position, Light0)
                          + lightFalloff(position, Light1)
                          + lightFalloff(position, Light2)
                          + lightFalloff(position, Light3);
        shaded += vec3(0.42, 0.29, 0.15)
                * min(1.0, illuminance) * CameraState.w * 0.44;
    }
    if (Switches.x > 0.5) {
        shaded += texture(GlowSampler, texCoord).rgb * 0.29 * CameraState.w;
    }
    if (Switches.y > 0.5 && CameraState.x < 0.5) {
        shaded += texture(RaysSampler, texCoord).rgb * 0.36 * CameraState.w;
    }
    fragColor = vec4(clamp(shaded, 0.0, 1.0), original.a);
}
