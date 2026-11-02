package org.pad7.prismanative.m7;

/**
 * Pure, testable Minecraft-day solar position. No wall-clock shortcuts.
 * 0 ticks = sunrise, 6000 = noon, 12000 = sunset, 18000 = midnight.
 */
public final class M7SunMath {
    public record Sun(float east, float up, float north, float strength) {}

    private M7SunMath() {}

    /** Matches SkyRenderer's rotationY(-90deg)*rotationX(sunAngle) of +Y. */
    public static Sun fromSkyAngle(float radians, int skyDarken, float rain) {
        float east = -(float) Math.sin(radians);
        float up = (float) Math.cos(radians);
        float skyFactor = Math.max(0, 1.0f - Math.max(0, skyDarken) / 15.0f);
        float strength = Math.max(0, up) * skyFactor
                * (1.0f - 0.68f * Math.min(1.0f, Math.max(0.0f, rain)));
        return new Sun(east, up, 0, Math.min(1, strength));
    }

    public static Sun at(long dayTime, int skyDarken, float rain) {
        double theta = Math.floorMod(dayTime, 24000L) * (2.0 * Math.PI / 24000.0);
        float east = (float) Math.cos(theta);
        float up = (float) Math.sin(theta);
        float north = 0.16f;
        float norm = (float)Math.sqrt(east * east + up * up + north * north);
        float skyFactor = Math.max(0, 1.0f - Math.max(0, skyDarken) / 15.0f);
        float strength = Math.max(0.0f, up) * skyFactor
                * (1.0f - 0.68f * Math.min(1.0f, Math.max(0.0f, rain)));
        return new Sun(east / norm, up / norm, north / norm,
                Math.min(1.0f, strength));
    }

    /**
     * Sun position in texture UV coordinates, or an intensity of zero if behind
     * the camera. left/up are camera basis vectors and forward is its look ray.
     */
    public static float[] project(Sun sun, float[] left, float[] up, float[] forward,
                                  float verticalFovRadians, float aspect) {
        float dotForward = sun.east * forward[0] + sun.up * forward[1] + sun.north * forward[2];
        if (dotForward <= 0.05f || aspect <= 0 || sun.strength <= 0)
            return new float[]{-10f, -10f, 0f};
        float dotLeft = sun.east * left[0] + sun.up * left[1] + sun.north * left[2];
        float dotUp = sun.east * up[0] + sun.up * up[1] + sun.north * up[2];
        float tanHalf = (float)Math.tan(verticalFovRadians * 0.5f);
        float u = 0.5f - dotLeft / (dotForward * tanHalf * aspect * 2.0f);
        // The certified VulkanMod screenquad uses texture v=0 at the top.
        float v = 0.5f - dotUp / (dotForward * tanHalf * 2.0f);
        return new float[]{u, v, (u > -0.25f && u < 1.25f && v > -0.25f && v < 1.25f)
                ? sun.strength : 0.0f};
    }
}
