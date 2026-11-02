package org.pad7.prismanative.m7;

import org.joml.Vector3f;
import org.joml.Vector3fc;

/** Camera-local offsets expressed in the same camera-relative world space as depth. */
public final class M7CameraMath {
    private M7CameraMath() {}

    public static Vector3f heldLight(Vector3fc up, Vector3fc forward) {
        return new Vector3f(forward).mul(0.4f).fma(-0.25f, up);
    }
}
