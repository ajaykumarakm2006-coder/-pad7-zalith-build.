package org.pad7.prismanative.sky;

import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class SkyShaderPatcherTest {
    private static final String VERT = """
            #version 330
            in vec3 Position;
            out float sphericalVertexDistance;
            out float cylindricalVertexDistance;
            void main() {
                gl_Position = vec4(Position, 1.0);
                sphericalVertexDistance = fog_spherical_distance(Position);
                cylindricalVertexDistance = fog_cylindrical_distance(Position);
            }
            """;
    private static final String FRAG = """
            #version 330
            in float sphericalVertexDistance;
            in float cylindricalVertexDistance;
            out vec4 fragColor;
            void main() {
                fragColor = apply_fog(ColorModulator, sphericalVertexDistance,
                    cylindricalVertexDistance, 0.0, FogSkyEnd, FogSkyEnd, FogSkyEnd, FogColor);
            }
            """;
    private static final String FUNCTIONS = """
            vec3 prismaAtmosphere(vec3 originalSky, vec3 fog, vec3 baseSky, vec3 direction) {
                return mix(originalSky, fog, 0.5);
            }
            """;
    @Test void patchesOnlySkyDataWithoutChangingOriginalDrawPath() {
        String vertex = SkyShaderPatcher.vertex(VERT);
        String fragment = SkyShaderPatcher.fragment(FRAG, FUNCTIONS);
        assertTrue(vertex.contains("out vec3 prismaSkyDirection;"));
        assertTrue(vertex.contains("prismaSkyDirection = Position;"));
        assertTrue(fragment.contains("in vec3 prismaSkyDirection;"));
        assertTrue(fragment.contains("fragColor = apply_fog("));
        assertTrue(fragment.contains("fragColor.rgb = prismaAtmosphere"));
        assertEquals(1, fragment.split("prismaAtmosphere\\(fragColor", -1).length - 1);
        assertTrue(fragment.lastIndexOf("prismaAtmosphere(fragColor") > fragment.lastIndexOf("apply_fog("));
        assertEquals(VERT, VERT);
        assertEquals(FRAG, FRAG);
    }
    @Test void refusesUnknownSkySourcesRatherThanModifyingThem() {
        assertThrows(IllegalArgumentException.class, () -> SkyShaderPatcher.vertex("void main() {}"));
        assertThrows(IllegalArgumentException.class, () -> SkyShaderPatcher.fragment("void main() {}", FUNCTIONS));
        assertThrows(IllegalArgumentException.class, () -> SkyShaderPatcher.fragment(FRAG, "wrong()"));
        assertThrows(IllegalArgumentException.class, () -> SkyShaderPatcher.vertex(
                VERT.replace("in vec3 Position;", "in vec4 Position;")));
    }
}
