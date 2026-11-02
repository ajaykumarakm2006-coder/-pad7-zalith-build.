package org.pad7.prismanative.m7;

import org.joml.Matrix4f;
import org.joml.Vector4f;
import org.junit.jupiter.api.Test;
import java.nio.charset.StandardCharsets;
import static org.junit.jupiter.api.Assertions.*;

class M7DepthConventionTest {
    @Test void certifiedVulkanProjectionRoundTripsNearAndDistantGeometry() {
        // Explicit true matches the certified renderer's Matrix4fM mixin.
        Matrix4f projection = new Matrix4f().setPerspective(1.2f, 1.5f, 0.05f, 2048f, true);
        Matrix4f inverse = new Matrix4f(projection).invert();
        for (float distance : new float[]{0.1f, 1, 10, 40, 100, 500}) {
            Vector4f expected = new Vector4f(distance*0.1f, distance*0.05f, -distance, 1);
            Vector4f clip = projection.transform(new Vector4f(expected));
            clip.div(clip.w);
            assertTrue(clip.z >= 0 && clip.z < 0.999999f, "Geometry must not be classified as sky");
            // VulkanMod's remapped screenquad is top-origin, unlike stock GL UV.
            float u = clip.x * 0.5f + 0.5f;
            float v = 0.5f - clip.y * 0.5f;
            Vector4f actual = inverse.transform(new Vector4f(2*u-1, 1-2*v, clip.z, 1));
            actual.div(actual.w);
            assertEquals(expected.x, actual.x, distance*0.002f);
            assertEquals(expected.y, actual.y, distance*0.002f);
            assertEquals(expected.z, actual.z, distance*0.002f);
            if (distance >= 40) assertTrue(clip.z > 0.995f, "Old cutoff lost distant terrain");
        }
    }

    @Test void postShaderUsesCertifiedDepthAndDoesNotGlowInUnlitWater() throws Exception {
        try (var in = getClass().getClassLoader().getResourceAsStream(
                "assets/prismanative/shaders/post/m7_integrated_composite.fsh")) {
            assertNotNull(in);
            String source = new String(in.readAllBytes(), StandardCharsets.UTF_8);
            assertTrue(source.contains("1.0 - texCoord.y * 2.0, depth, 1.0"));
            assertFalse(source.contains("depth * 2.0 - 1.0"));
            assertTrue(source.contains("depth < 0.999999"));
            assertTrue(source.contains("vec3(0.055, 0.235, 0.31) * sceneLight"));
        }
    }
}
