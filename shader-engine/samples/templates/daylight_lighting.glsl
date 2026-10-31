// Original PrismaNative scene-lighting experiment, 2026.
// Copyright (c) PrismaNative contributors. SPDX-License-Identifier: Apache-2.0
// Independently authored; terrain wrapper provenance is separate.

// Derivatives provide a faceted geometric normal, not tangent-space semantics.
// Orient towards the eye so viewport winding conventions do not invert it.
vec3 prismaGeometricNormal(vec3 relativeWorldPosition) {
    vec3 normal = cross(dFdx(relativeWorldPosition), dFdy(relativeWorldPosition));
    normal *= inversesqrt(max(dot(normal, normal), 1.0e-16));
    return dot(normal, -relativeWorldPosition) < 0.0 ? -normal : normal;
}

vec3 prismaDaylight(vec3 bakedColor, vec3 relativeWorldPosition,
                   vec2 blockSkyLight, vec3 fogColor) {
    vec3 normal = prismaGeometricNormal(relativeWorldPosition);
    // Fixed artistic direction. CurrentTime is NOT a world-time substitute.
    const vec3 sunDirection = vec3(0.350334, 0.860820, 0.370353);
    float sunFacing = max(dot(normal, sunDirection), 0.0);
    float skyExposure = smoothstep(0.20, 0.95, blockSkyLight.y);
    float localLight = clamp(blockSkyLight.x - blockSkyLight.y * 0.65, 0.0, 1.0);

    // Existing lightmap keeps dark environments dark. No fabricated irradiance.
    vec3 skyFill = vec3(0.90, 0.94, 1.00);
    vec3 sunResponse = skyFill + vec3(0.16, 0.115, 0.045) * sunFacing;
    vec3 lit = bakedColor * mix(vec3(1.0), sunResponse, skyExposure * 0.72);
    lit *= mix(vec3(1.0), vec3(1.07, 1.005, 0.94), localLight * 0.55);

    // Small, bounded aerial tint; the renderer's original distance fog follows.
    // No added pass, scene texture or depth reconstruction is required.
    float aerial = min(length(relativeWorldPosition) * 0.00012, 0.025) * skyExposure;
    return mix(lit, fogColor, aerial);
}
