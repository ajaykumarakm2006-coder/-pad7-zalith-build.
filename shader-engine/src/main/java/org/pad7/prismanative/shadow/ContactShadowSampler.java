package org.pad7.prismanative.shadow;

import net.minecraft.core.BlockPos;
import net.minecraft.world.level.BlockAndTintGetter;
import java.util.function.Predicate;

/**
 * Short-range CPU ray occlusion for an experimental block shadow channel.
 * This is a fixed-direction contact-shadow approximation, NOT a GPU
 * sun shadow map: no distant/occluded chunk casters or moving sun shadows.
 *
 * Sampling happens only while a chunk is rebuilt for a selected M4 pack;
 * never during every pixel or every game tick. Max 6 block-state reads/block.
 */
public final class ContactShadowSampler {
    private static final float SUN_X = 0.48f;
    private static final float SUN_Y = 0.86f;
    private static final float SUN_Z = -0.33f;
    private static final int MAX_SAMPLES = 6;

    private ContactShadowSampler() {}

    public static int sample(BlockAndTintGetter region, BlockPos origin) {
        return sample(origin, point -> region.getBlockState(point).canOcclude());
    }

    /** Standalone predicate path permits deterministically testing occlusion. */
    public static int sample(BlockPos origin, Predicate<BlockPos> isSolid) {
        if (origin == null || isSolid == null) return 15;
        BlockPos.MutableBlockPos probe = new BlockPos.MutableBlockPos();
        for (int i = 1; i <= MAX_SAMPLES; i++) {
            // Start above the origin to avoid classifying the emitting block
            // as its own occluder. Quantize each DDA ray point to a voxel.
            float distance = 0.9f + i * 1.42f;
            int x = (int) Math.floor(origin.getX() + 0.5f + SUN_X * distance);
            int y = (int) Math.floor(origin.getY() + 0.92f + SUN_Y * distance);
            int z = (int) Math.floor(origin.getZ() + 0.5f + SUN_Z * distance);
            if (x == origin.getX() && y == origin.getY() && z == origin.getZ()) continue;
            probe.set(x, y, z);
            try {
                if (isSolid.test(probe)) {
                    // Near occluders are darker. The 4-bit result is packed
                    // into otherwise unused terrain vertex-light bits.
                    return Math.min(12, 2 + i);
                }
            } catch (RuntimeException unavailableRegion) {
                // A rebuild's cached world view may not contain distant cells.
                // Never crash chunk rendering or return shadow for unknown data.
                return 15;
            }
        }
        return 15;
    }
}
