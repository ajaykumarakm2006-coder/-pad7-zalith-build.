// PrismaNative M5: stronger, still cheap Android-specific water highlights.
// Only the tagged water material uses this code. Texture atlas UVs, fluid
// simulation, color alpha and neighboring glass remain untouched.
vec4 prismaShadeMaterial(vec4 color, vec3 relativePosition, vec3 fogRGB,
                         uint materialId, float elapsedSeconds) {
    if (materialId == 1u) {
        vec3 geometry = prismaGeometricNormal(relativePosition);
        float waterTop = smoothstep(0.24, 0.82, geometry.y);
        float t = elapsedSeconds * 0.8;
        vec2 p = relativePosition.xz;
        float waveA = dot(p, vec2(0.79, 0.61)) * 2.9 + t * 2.3;
        float waveB = dot(p, vec2(-0.56, 0.83)) * 3.7 - t * 1.7;
        float waveC = dot(p, vec2(0.92, -0.39)) * 1.4 + t * 0.9;
        vec2 slope = 0.10 * cos(waveA) * vec2(0.79, 0.61)
                   + 0.07 * cos(waveB) * vec2(-0.56, 0.83)
                   + 0.04 * cos(waveC) * vec2(0.92, -0.39);
        vec3 normal = normalize(vec3(-slope.x, 1.0, -slope.y));
        vec3 eye = normalize(-relativePosition + vec3(0.0, 0.003, 0.0));
        vec3 sun = normalize(vec3(0.36, 0.85, 0.38));
        float grazing = pow(1.0 - clamp(dot(normal, eye), 0.0, 1.0), 3.5);
        float spec = pow(max(dot(reflect(-sun, normal), eye), 0.0), 64.0);
        float sparkle = spec * (0.58 + 0.42 * sin(waveA + waveB));
        vec3 sky = mix(vec3(0.18, 0.43, 0.72),
                       clamp(fogRGB * vec3(0.83, 0.95, 1.13) + vec3(0.08), 0.0, 1.0), 0.57);
        vec3 tinted = mix(color.rgb * vec3(0.95, 1.00, 1.06), sky,
                          clamp(0.14 + grazing * 0.58, 0.0, 0.82));
        tinted += vec3(0.44, 0.54, 0.66) * max(sparkle, 0.0) * 0.29;
        color.rgb = clamp(mix(color.rgb, tinted, waterTop), 0.0, 1.0);
    } else if (materialId == 2u) {
        float pulse = 0.96 + 0.04 * sin(elapsedSeconds * 1.6 + relativePosition.x);
        color.rgb = clamp(color.rgb * vec3(1.14, 1.045, 0.90) * pulse, 0.0, 1.0);
    } else if (materialId == 3u) {
        color.rgb = clamp(color.rgb * 1.18, 0.0, 1.0);
    }
    return color;
}
