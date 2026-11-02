// M7: Preserve Minecraft/VulkanMod's true baked block-light and time-varying
// lightmap. Never fabricate fixed-direction solar brightness at midnight.
// Actual sun/time/weather chromatic grading is in the M7 post scene controller.
vec3 prismaGeometricNormal(vec3 p) {
    vec3 n = cross(dFdx(p), dFdy(p));
    n *= inversesqrt(max(dot(n, n), 1.0e-16));
    return dot(n, -p) < 0.0 ? -n : n;
}
vec3 prismaDaylightNormal(vec3 bakedColor, vec3 relativePosition,
                         vec2 blockSkyLight, vec3 fogColor, vec3 normal) {
    // All original dynamic lightmap/nightvision/wetness values are retained.
    // Uniform false daylight and the extra cyan aerial fill are removed.
    return bakedColor;
}
