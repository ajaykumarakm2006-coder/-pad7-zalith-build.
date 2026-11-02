package org.pad7.prismanative.m7;

import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class M7SunMathTest {
    @Test void sunAboveCameraProjectsToUpperTextureHalf() {
        var sun = new M7SunMath.Sun(0, 0.3f, -0.95f, 1);
        var uv = M7SunMath.project(sun, new float[]{1,0,0},
                new float[]{0,1,0}, new float[]{0,0,-1}, 1.2f, 1.5f);
        assertEquals(0.5f, uv[0], 1e-6f);
        assertTrue(uv[1] < 0.5f);
        assertTrue(uv[2] > 0);
    }
    @Test void rendererSkyAnglesMatchSunDiscWithoutArtificialNorthwardTilt() {
        var noon = M7SunMath.fromSkyAngle(0, 0, 0);
        assertEquals(1, noon.up(), 1e-6f);
        assertEquals(1, noon.strength(), 1e-6f);
        assertEquals(0, noon.north());
        var dawn = M7SunMath.fromSkyAngle(-(float)Math.PI/2, 0, 0);
        assertEquals(1, dawn.east(), 1e-6f);
        var dusk = M7SunMath.fromSkyAngle((float)Math.PI/2, 0, 0);
        assertEquals(-1, dusk.east(), 1e-6f);
        assertEquals(0, M7SunMath.fromSkyAngle((float)Math.PI, 0, 0).strength());
        assertEquals(0, M7SunMath.fromSkyAngle(0, 15, 0).strength());
    }
    @Test void noonAndMidnightRespectWorldClockAndSkyDarkening() {
        var noon = M7SunMath.at(6000, 0, 0);
        var night = M7SunMath.at(18000, 0, 0);
        assertTrue(noon.up() > 0.95f);
        assertTrue(noon.strength() > 0.9f);
        assertTrue(night.up() < -0.95f);
        assertEquals(0.0f, night.strength());
        assertEquals(0.0f, M7SunMath.at(6000, 15, 0).strength());
    }

    @Test void rainAttenuatesSunBeams() {
        assertTrue(M7SunMath.at(6000, 0, 1).strength()
                < M7SunMath.at(6000, 0, 0).strength());
    }

    @Test void sunBehindCameraMustNotEmitShafts() {
        var sun = M7SunMath.at(6000, 0, 0);
        float[] out = M7SunMath.project(sun,
                new float[]{1, 0, 0}, new float[]{0, 0, 1},
                new float[]{0, -1, 0}, 1.2f, 1.5f);
        assertEquals(0.0f, out[2]);
    }
}
