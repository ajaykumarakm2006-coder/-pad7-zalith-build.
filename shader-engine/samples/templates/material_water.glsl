// PrismaNative M3: original lightweight Android-first material shading.
// Physically motivated visual surfaces, without changing fluid simulation.
// Material IDs were written during chunk build using reserved vertex-light bits.
// Water/glass are distinguishable. No screen-space framebuffer reads or fake
// promises about ray-traced reflections, cast shadows or depth refraction.
vec4 prismaShadeMaterial(vec4 color, vec3 relativePosition, vec3 fogRGB,
                         uint materialId, float elapsedSeconds) {
    if (materialId == 1u) {
        // Water: two propagating surface waves produce normal-map-like
        // variation analytically. No atlas UV perturbation -> crisp textures,
        // no bleeding into neighboring atlas tiles and no extra sampling.
        vec3 baseNormal = prismaGeometricNormal(relativePosition);
        float topFace = smoothstep(0.55, 0.94, baseNormal.y);
        float a = dot(relativePosition.xz, vec2(0.87, 0.49)) * 1.55
                + elapsedSeconds * 1.70;
        float b = dot(relativePosition.xz, vec2(-0.42, 0.91)) * 2.35
                - elapsedSeconds * 1.16;
        vec2 waves = vec2(0.087, 0.049) * cos(vec2(a, b));
        vec2 slope = waves.x * vec2(0.87, 0.49)
                   + waves.y * vec2(-0.42, 0.91);
        vec3 surface = normalize(vec3(-slope.x, 1.0, -slope.y));
        vec3 viewDirection = normalize(-relativePosition + vec3(0.0, 0.001, 0.0));
        vec3 sunDirection = normalize(vec3(0.42, 0.84, -0.34));
        float fresnel = pow(1.0 - max(dot(surface, viewDirection), 0.0), 4.0);
        float highlight = pow(max(dot(reflect(-sunDirection, surface),
                                      viewDirection), 0.0), 44.0);
        vec3 reflectedSky = mix(vec3(0.28, 0.51, 0.72),
                                clamp(fogRGB + vec3(0.10, 0.16, 0.22), 0.0, 1.0),
                                0.45);
        vec3 waterRGB = mix(color.rgb, reflectedSky, fresnel * 0.34);
        waterRGB += vec3(0.37, 0.45, 0.53) * highlight * 0.22;
        color.rgb = mix(color.rgb, waterRGB, topFace);
    } else if (materialId == 2u) {
        // Lava: warm incandescent material grading. Existing animation
        // sprites, alpha and emitted block light remain Minecraft-owned.
        float pulsing = 0.95 + 0.05 * sin(elapsedSeconds * 1.75
                           + relativePosition.x * 0.65);
        vec3 warm = max(color.rgb, color.rgb * vec3(1.15, 1.04, 0.80));
        color.rgb = clamp(mix(color.rgb, warm, 0.55) * pulsing, 0.0, 1.0);
    } else if (materialId == 3u) {
        // Emissive block faces (from BlockState.getLightEmission). This is
        // surface emissivity, not dynamic illumination of other surfaces.
        color.rgb = min(vec3(1.0), color.rgb * 1.13);
    }
    return color;
}
