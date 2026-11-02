// M7: keep nearby CPU contact occlusion subtle, not a false cast-shadow map.
// Real sun-shadow caster/depth passes are not implemented.
vec3 prismaApplyContactShadow(vec3 original, float skyLight, float visibility) {
    float sky = smoothstep(0.25, 0.9, clamp(skyLight, 0.0, 1.0));
    float occluded = 1.0 - clamp(visibility, 0.0, 1.0);
    float darken = min(0.13, occluded * sky * 0.13);
    return original * (1.0 - darken);
}
