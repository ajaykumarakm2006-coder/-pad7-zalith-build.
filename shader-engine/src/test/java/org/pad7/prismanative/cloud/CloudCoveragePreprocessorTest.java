package org.pad7.prismanative.cloud;

import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class CloudCoveragePreprocessorTest {
    @Test void doesNotCreateWallsBetweenOpaqueCellsOfDifferentColors() {
        int[] pixels = {0xffaaccdd, 0xffeeeeee, 0, 0};
        byte[] faces = CloudCoveragePreprocessor.occupancyFaces(pixels, 2);
        assertEquals(3 | 16 | 32, faces[0] & 0xff, "Two wrapped horizontal neighbors are still occupied");
        assertEquals(3 | 16 | 32, faces[1] & 0xff);
        assertEquals(0, faces[2]);
        assertEquals(0, faces[3]);
    }

    @Test void deterministicCpuShadingPreservesOriginalAlphaForSurvivors() {
        int[] pixels = new int[16 * 16];
        for (int z = 2; z < 14; z++)
            for (int x = 2; x < 14; x++)
                pixels[z * 16 + x] = 0xffe8edf9;
        int[] copy = pixels.clone();
        var a = CloudCoveragePreprocessor.enhance(pixels, 16);
        var b = CloudCoveragePreprocessor.enhance(copy, 16);
        assertArrayEquals(pixels, copy);
        assertEquals(a, b);
        assertTrue(a.modified() > 0);
        assertEquals(0, pixels[0]);
        assertEquals(255, pixels[8 * 16 + 8] >>> 24);
    }

    @Test void onlySolidBoundaryQuadsGetSideFaces() {
        int[] pixels = new int[16];
        for (int z = 0; z < 4; z++)
            for (int x = 0; x < 4; x++)
                pixels[z * 4 + x] = 0xff000001;
        byte[] sides = CloudCoveragePreprocessor.occupancyFaces(pixels, 4);
        for (byte face : sides) assertEquals(3, face & 0xff);
    }

    @Test void invalidAtlasesAreRejectedWithoutAllocating() {
        assertThrows(IllegalArgumentException.class, () -> CloudCoveragePreprocessor.enhance(new int[2], 2));
        assertThrows(IllegalArgumentException.class, () -> CloudCoveragePreprocessor.occupancyFaces(null, 4));
    }
}
