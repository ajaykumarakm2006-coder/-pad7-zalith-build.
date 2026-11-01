// M6 fast two-wave water, shared face normal, approximate sky reflection.
// No scene-color/depth sampling; this does not reflect buildings.
vec4 prismaShadeMaterial(vec4 color, vec3 relativePosition, vec3 fogRGB,
                         uint materialId, float elapsedSeconds, vec3 faceNormal) {
    if (materialId == 1u) {
        float top = smoothstep(0.22, 0.84, faceNormal.y);
        vec2 p = relativePosition.xz;
        float wave0 = dot(p, vec2(1.23, 0.62)) + elapsedSeconds * 1.55;
        float wave1 = dot(p, vec2(-0.51, 1.41)) - elapsedSeconds * 1.06;
        vec2 slope = 0.102 * cos(wave0) * vec2(0.88, 0.47)
                   + 0.060 * cos(wave1) * vec2(-0.42, 0.92);
        vec3 normal = normalize(vec3(-slope.x, 1.0, -slope.y));
        vec3 eye = normalize(-relativePosition + vec3(0.0, 0.002, 0.0));
        float grazing = clamp(1.0 - dot(normal, eye), 0.0, 1.0);
        float g2 = grazing * grazing;
        float fresnel = g2 * g2 * grazing;
        const vec3 sun = vec3(0.36, 0.85, 0.38);
        float spec = max(dot(reflect(-sun, normal), eye), 0.0);
        spec *= spec; spec *= spec; spec *= spec;
        spec *= spec; spec *= spec;
        vec3 sky = clamp(fogRGB * vec3(0.66, 0.96, 1.19)
                         + vec3(0.07, 0.17, 0.31), 0.0, 1.0);
        float weight = clamp(0.17 + 0.67 * fresnel, 0.0, 0.84);
        vec3 reflected = mix(color.rgb * vec3(0.90, 1.01, 1.10), sky, weight);
        reflected += vec3(0.40, 0.49, 0.54) * (spec * 0.32);
        color.rgb = clamp(mix(color.rgb, reflected, top), 0.0, 1.0);
    } else if (materialId == 2u) {
        color.rgb = clamp(color.rgb * vec3(1.12, 1.045, 0.88), 0.0, 1.0);
    } else if (materialId == 3u) {
        color.rgb = min(color.rgb * 1.14, vec3(1.0));
    }
    return color;
}
