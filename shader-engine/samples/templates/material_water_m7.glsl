// M7: only uncovered, upward-facing water gets Fresnel/sky highlights.
// Under ice/glass/solid overhead material id=4 is explicitly unreflective.
// No gameplay changes; alpha, tile UV, fog and lightmap are unmodified.
vec4 prismaShadeMaterial(vec4 color, vec3 p, vec3 fogRGB,
                         uint id, float elapsedSeconds, vec3 faceNormal) {
    if (id == 1u) {
        // A camera looking from below must not see an artificial sky mirror.
        float top = smoothstep(0.70, 0.94, faceNormal.y);
        if (top > 0.001) {
            float t = elapsedSeconds;
            vec2 surface = p.xz;
            float wave0 = dot(surface, vec2(1.18, 0.53)) + t * 1.43;
            float wave1 = dot(surface, vec2(-0.41, 1.33)) - t * 1.04;
            vec2 slope = 0.087 * cos(wave0) * vec2(0.86, 0.50)
                       + 0.052 * cos(wave1) * vec2(-0.32, 0.95);
            vec3 n = normalize(vec3(-slope.x, 1.0, -slope.y));
            vec3 view = normalize(-p + vec3(0.0, 0.002, 0.0));
            float fresnel = clamp(1.0 - dot(n, view), 0.0, 1.0);
            float f2 = fresnel * fresnel;
            fresnel = f2 * f2 * fresnel;
            vec3 sky = clamp(fogRGB * vec3(0.79, 0.99, 1.06)
                           + vec3(0.014, 0.042, 0.083), 0.0, 1.0);
            float reflection = 0.11 + 0.43 * fresnel;
            vec3 reflected = mix(color.rgb, sky, reflection);
            // Bounded shallow, visible sun glint. Never a full white layer.
            const vec3 sun = vec3(0.31, 0.90, 0.30);
            float spec = max(dot(reflect(-sun, n), view), 0.0);
            spec *= spec; spec *= spec; spec *= spec; spec *= spec; spec *= spec;
            reflected += vec3(0.21, 0.24, 0.27) * spec;
            color.rgb = mix(color.rgb, clamp(reflected, 0.0, 1.0), top);
        }
    } else if (id == 4u) {
        // Water covered by ice/glass/solid: no sky reflection at all.
        color.rgb *= vec3(0.96, 0.99, 1.0);
    } else if (id == 2u) {
        color.rgb = min(color.rgb * vec3(1.13, 1.05, 0.91), vec3(1.0));
    } else if (id == 3u) {
        color.rgb = min(color.rgb * 1.13, vec3(1.0));
    }
    return color;
}
