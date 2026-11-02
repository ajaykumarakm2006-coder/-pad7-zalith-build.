package org.pad7.prismanative.cloud;

/**
 * M7 cloud alpha softening runs ONCE during CloudGrid construction.
 * Leaves occupied atlas positions in place for VulkanMod's existing mesh.
 * Macro variation is CPU-baked, so the GPU fragment stage remains inexpensive.
 */
public final class M7CloudProcessor {
    private M7CloudProcessor() {}

    public static int soften(int[] pixels, int width) {
        if (pixels == null || width < 2 || width > 2048 || pixels.length != width * width)
            throw new IllegalArgumentException("Cloud atlas dimensions invalid");
        int[] original = pixels.clone();
        int changed = 0;
        for (int z=0; z<width; ++z) {
            for (int x=0; x<width; ++x) {
                int i=z*width+x, pixel=original[i];
                int alpha = pixel >>> 24;
                if (alpha <= 1) continue;
                int occupied=0;
                for (int dz=-1; dz<=1; ++dz) {
                    for (int dx=-1; dx<=1; ++dx) {
                        if (dx==0 && dz==0) continue;
                        int neighbor = original[Math.floorMod(z+dz,width)*width
                                + Math.floorMod(x+dx,width)];
                        if ((neighbor >>> 24) > 1) occupied++;
                    }
                }
                // Soft edges and wispy cells: center 100%, edges fade toward 46%.
                float fringe = 0.46f + 0.54f * occupied / 8.0f;
                int updatedAlpha = Math.max(2, Math.min(255,
                        Math.round(alpha * fringe)));
                if (updatedAlpha != alpha) changed++;
                pixels[i] = (updatedAlpha << 24) | (pixel & 0x00ffffff);
            }
        }
        return changed;
    }
}
