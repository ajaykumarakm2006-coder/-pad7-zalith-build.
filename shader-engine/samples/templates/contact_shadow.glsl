// PrismaNative M4 experimental CPU-backed short-range sun contact shadows.
// The CPU sampler traces the nearby voxel neighbourhood at chunk rebuild;
// there is no GPU depth map, moving sun or ray-traced global illumination.
vec3 prismaApplyContactShadow(vec3 original, float skyLight, float visibility) {
    float sky = clamp(skyLight, 0.0, 1.0);
    float visible = clamp(visibility, 0.0, 1.0);
    float shadow = mix(0.53, 1.0, visible);
    float weight = smoothstep(0.18, 0.85, sky);
    return original * mix(1.0, shadow, weight);
}
