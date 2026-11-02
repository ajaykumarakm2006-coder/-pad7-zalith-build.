package org.pad7.prismanative.cloud;

import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class M7CloudProcessorTest {
    @Test void boundaryCloudCellsReceiveSoftAlphaWithoutChangingRgb() {
        int[] pixels = new int[16];
        for(int z=0;z<2;z++) for(int x=0;x<2;x++) pixels[z*4+x]=0xffa0b0c0;
        int before = pixels[0];
        int changed = M7CloudProcessor.soften(pixels,4);
        assertTrue(changed>0);
        assertEquals(before & 0xffffff,pixels[0] & 0xffffff);
        assertTrue((pixels[0] >>> 24) < 255);
    }
    @Test void denseCloudCentersRemainOpaque() {
        int[] pixels = new int[25];
        java.util.Arrays.fill(pixels,0xffa0b0c0);
        M7CloudProcessor.soften(pixels,5);
        assertEquals(255,pixels[12] >>> 24);
    }
    @Test void rejectsInvalidSizes() {
        assertThrows(IllegalArgumentException.class,
                () -> M7CloudProcessor.soften(new int[2],2));
    }
}
