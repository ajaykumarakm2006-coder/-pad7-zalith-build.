// M6: share one face normal between daylight and water. No new descriptors.
vec3 prismaGeometricNormal(vec3 p) {
    vec3 n = cross(dFdx(p), dFdy(p));
    n *= inversesqrt(max(dot(n, n), 1.0e-16));
    return dot(n, -p) < 0.0 ? -n : n;
}
vec3 prismaDaylightNormal(vec3 bakedColor, vec3 relativeWorldPosition,
                         vec2 blockSkyLight, vec3 fogColor, vec3 normal) {
    const vec3 sunDirection = vec3(0.350334, 0.860820, 0.370353);
    float sunFacing = max(dot(normal, sunDirection), 0.0);
    float skyExposure = smoothstep(0.20, 0.95, blockSkyLight.y);
    float localLight = clamp(blockSkyLight.x - blockSkyLight.y * 0.65, 0.0, 1.0);
    vec3 skyFill = vec3(0.90, 0.94, 1.00);
    vec3 sunResponse = skyFill + vec3(0.16, 0.115, 0.045) * sunFacing;
    vec3 lit = bakedColor * mix(vec3(1.0), sunResponse, skyExposure * 0.72);
    lit *= mix(vec3(1.0), vec3(1.07, 1.005, 0.94), localLight * 0.55);
    float aerial = min(length(relativeWorldPosition) * 0.00012, 0.025) * skyExposure;
    return mix(lit, fogColor, aerial);
}
