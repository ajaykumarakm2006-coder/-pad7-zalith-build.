// M7 sky-disc atmosphere. The base Mojang biome/weather/night sky color is
// always authoritative; this does not invent a glowing night sky.
vec3 prismaAtmosphere(vec3 originalSky, vec3 fog, vec3 biomeSky, vec3 direction) {
    float elevation = clamp(direction.y, 0.0, 1.0);
    float horizon = (1.0 - elevation);
    horizon *= horizon * horizon;
    float luminance = dot(biomeSky, vec3(0.22, 0.70, 0.08));
    float daytime = smoothstep(0.065, 0.35, luminance);
    float sunset = clamp((biomeSky.r - biomeSky.b * 0.85) * 1.5, 0.0, 0.8);
    vec3 top = biomeSky * vec3(0.84, 0.96, 1.11);
    vec3 low = mix(biomeSky * vec3(1.10, 1.02, 0.93),
                   fog * vec3(1.04, 0.99, 0.90), 0.37);
    low = mix(low, low * vec3(1.20, 0.93, 0.73), sunset);
    vec3 atmospheric = mix(top, low, horizon);
    return clamp(mix(originalSky, atmospheric, 0.66 * daytime), vec3(0.0), vec3(1.0));
}
