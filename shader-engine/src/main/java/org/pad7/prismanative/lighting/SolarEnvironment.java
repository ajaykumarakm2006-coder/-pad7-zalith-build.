package org.pad7.prismanative.lighting;

/**
 * Immutable CPU-prepared lighting data shared by the future M7 sun, cloud,
 * water, shadow and scattering render passes. Does not access world state.
 * The caller must supply Minecraft's dimension-aware sun angle and daylight
 * intensity (including weather), rather than wall-clock time.
 */
public record SolarEnvironment(float sunX, float sunY, float sunZ,
                               float daylight, float rain, float thunder) {
    public SolarEnvironment {
        if (!Float.isFinite(sunX) || !Float.isFinite(sunY) || !Float.isFinite(sunZ)
                || !Float.isFinite(daylight) || !Float.isFinite(rain) || !Float.isFinite(thunder))
            throw new IllegalArgumentException("Non-finite solar input");
        if (daylight < 0 || daylight > 1 || rain < 0 || rain > 1 || thunder < 0 || thunder > 1)
            throw new IllegalArgumentException("Lighting inputs must be normalized");
        float length = (float)Math.sqrt(sunX*sunX + sunY*sunY + sunZ*sunZ);
        if (length < 0.001f) throw new IllegalArgumentException("Sun vector is zero");
        sunX /= length; sunY /= length; sunZ /= length;
    }

    public float directSun() {
        float horizon = Math.max(0, Math.min(1, sunY * 5f));
        return daylight * horizon * (1f - 0.68f * rain) * (1f - 0.40f * thunder);
    }
    public float ambientSky() {
        return Math.max(0, Math.min(1, daylight * (1f - 0.42f * rain - 0.28f * thunder)));
    }
    public float sunsetWarmth() {
        float horizonBand = Math.max(0, 1f - Math.abs(sunY - 0.13f) / 0.22f);
        return horizonBand * directSun();
    }
    public float underwaterSun() {
        return directSun() * 0.64f;
    }
    public static SolarEnvironment fromSunAngle(float angleRadians, float daylight,
                                                float rain, float thunder) {
        if (!Float.isFinite(angleRadians)) throw new IllegalArgumentException("Invalid sun angle");
        // Horizontal azimuth is deliberately fixed until the world-space sun
        // matrix is wired. Never pretend this alone enables moving shadows.
        return new SolarEnvironment(0.35f, (float)Math.cos(angleRadians),
                0.37f, daylight, rain, thunder);
    }
}
