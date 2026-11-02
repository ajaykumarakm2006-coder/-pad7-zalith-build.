package org.pad7.prismanative.m7;

import org.joml.Vector3f;
import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class M7CameraMathTest {
    @Test void heldLightFollowsYawAndPitchInsteadOfFixedWorldAxes() {
        var south = M7CameraMath.heldLight(new Vector3f(0,1,0), new Vector3f(0,0,1));
        assertEquals(0.4f, south.z, 1e-6f);
        assertEquals(-0.25f, south.y, 1e-6f);
        var east = M7CameraMath.heldLight(new Vector3f(0,1,0), new Vector3f(1,0,0));
        assertEquals(0.4f, east.x, 1e-6f);
        assertEquals(0, east.z, 1e-6f);
        var up = M7CameraMath.heldLight(new Vector3f(0,0,-1), new Vector3f(0,1,0));
        assertEquals(0.4f, up.y, 1e-6f);
        assertEquals(0.25f, up.z, 1e-6f);
    }
}
