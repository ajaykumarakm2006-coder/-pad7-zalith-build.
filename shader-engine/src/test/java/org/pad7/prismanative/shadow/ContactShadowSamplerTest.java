package org.pad7.prismanative.shadow;

import net.minecraft.core.BlockPos;
import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class ContactShadowSamplerTest {
    @Test void unoccludedAndOutOfRangeRaysRemainBright() {
        BlockPos origin = new BlockPos(0, 64, 0);
        assertEquals(15, ContactShadowSampler.sample(origin, point -> false));
        assertEquals(15, ContactShadowSampler.sample(origin, point ->
                point.getY() > 100));
    }
    @Test void solidBlockAlongRayCreatesShortRangeShadow() {
        BlockPos origin = new BlockPos(0, 64, 0);
        int visibility = ContactShadowSampler.sample(origin, point ->
                point.getX() == 1 && point.getY() >= 66 && point.getY() <= 67);
        assertTrue(visibility < 15);
        assertTrue(visibility > 0);
    }
    @Test void malformedRegionIsSafe() {
        assertEquals(15, ContactShadowSampler.sample(new BlockPos(0, 64, 0), p -> {
            throw new IllegalStateException("outside cached area");
        }));
    }
}
