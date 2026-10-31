// PrismaNative M4 mobile atmospheric sky on Minecraft's *real* sky-disc
// renderer, not a fullscreen overlay. This function is inserted by
// SkyShaderPatcher into core/sky before VulkanMod's SPIR-V compilation.
// Copyright (c) PrismaNative contributors. SPDX-License-Identifier: Apache-2.0
vec3 prismaAtmosphere(vec3 originalSky, vec3 fog, vec3 biomeSky, vec3 direction) {
    // The sky-disc center points overhead. Its rim approaches the horizon.
    float elevation = clamp(direction.y, 0.0, 1.0);
    float horizon = pow(1.0 - elevation, 3.2);
    float blue = max(biomeSky.b, 0.05);
    float red = max(biomeSky.r, 0.05);
    // Biome/weather-compatible, never imposes a bright sky at night.
    float brightness = clamp(dot(biomeSky, vec3(0.23, 0.67, 0.10)) * 1.12, 0.0, 1.0);
    float twilight = clamp((red - blue * 0.8) * 1.7, 0.0, 0.8);
    float baseStrength = smoothstep(0.02, 0.25, brightness);
    vec3 zenith = biomeSky * vec3(0.83, 0.96, 1.18);
    vec3 horizonSky = mix(biomeSky * vec3(1.07, 1.04, 0.97),
                          fog * vec3(1.05, 1.03, 1.0), 0.36);
    horizonSky = mix(horizonSky, horizonSky * vec3(1.22, 0.97, 0.76),
                     twilight);
    vec3 atmosphericColor = mix(zenith, horizonSky, horizon);
    vec3 graded = mix(originalSky, atmosphericColor, 0.65 * baseStrength);
    return clamp(graded, vec3(0.0), vec3(1.0));
}
