package org.pad7.prismanative.cloud;

/**
 * CPU-only work performed when VulkanMod loads Minecraft's cloud atlas.
 * Modifies cloud-cell coverage and RGB once per atlas reload, rather than
 * evaluating procedural noise in millions of sky fragments.
 *
 * 1 cell = 12x12 world units. Does NOT allocate GPU textures or use game state.
 * Pixels use NativeImage's ABGR layout; brightness changes retain original hue.
 */
public final class CloudCoveragePreprocessor {
    public record Stats(int cells, int modified, int eroded, int occupied) {}
    private CloudCoveragePreprocessor() {}

    public static boolean occupied(int pixel) {
        return ((pixel >>> 24) & 0xff) > 1;
    }

    private static int hash(int x, int z) {
        int h = x * 0x1f123bb5 ^ z * 0x5f356495 ^ 0x67ab923d;
        h ^= h >>> 16;
        h *= 0x7feb352d;
        h ^= h >>> 15;
        h *= 0x846ca68b;
        return h ^ (h >>> 16);
    }

    private static int neighbors(int[] source, int width, int x, int z) {
        int count = 0;
        if (occupied(source[z * width + Math.floorMod(x - 1, width)])) count++;
        if (occupied(source[z * width + Math.floorMod(x + 1, width)])) count++;
        if (occupied(source[Math.floorMod(z - 1, width) * width + x])) count++;
        if (occupied(source[Math.floorMod(z + 1, width) * width + x])) count++;
        return count;
    }

    /** Mutates only the private array handed to a new CloudGrid constructor. */
    public static Stats enhance(int[] pixels, int width) {
        if (pixels == null || width <= 1 || width > 2048 || pixels.length != width * width)
            throw new IllegalArgumentException("Invalid cloud coverage dimensions");
        int[] original = pixels.clone();
        int changed = 0, eroded = 0, occupied = 0;
        for (int z = 0; z < width; z++) {
            for (int x = 0; x < width; x++) {
                int i = z * width + x;
                int pixel = original[i];
                if (!occupied(pixel)) continue;
                int adjacent = neighbors(original, width, x, z);
                int h = hash(x, z);
                // Round a few protruding, unsupported corners. Never remove
                // the interior of a cloud mass or break broad sky coverage.
                if (adjacent <= 1 && ((h >>> 24) & 255) < 29) {
                    pixels[i] = 0;
                    eroded++;
                    changed++;
                    continue;
                }
                int alpha = pixel >>> 24;
                float cellLight = 0.88f + adjacent * 0.021f
                        + ((h >>> 8) & 255) * (0.045f / 255f);
                // Shade RGB at cell construction, not each fragment.
                int red = Math.min(255, Math.round((pixel & 255) * cellLight));
                int green = Math.min(255, Math.round(((pixel >>> 8) & 255) * cellLight));
                int blue = Math.min(255, Math.round(((pixel >>> 16) & 255) * cellLight));
                int graded = (alpha << 24) | (blue << 16) | (green << 8) | red;
                if (graded != pixel) changed++;
                pixels[i] = graded;
                occupied++;
            }
        }
        return new Stats(pixels.length, changed, eroded, occupied);
    }

    /**
     * CloudRenderer used to compare whole pixel values. That makes neighboring
     * equally opaque but differently colored clouds generate redundant walls.
     * Only actual occupancy boundaries need cloud side faces.
     */
    public static byte[] occupancyFaces(int[] pixels, int width) {
        if (pixels == null || width <= 1 || width > 2048 || pixels.length != width * width)
            throw new IllegalArgumentException("Invalid cloud coverage dimensions");
        byte[] faces = new byte[pixels.length];
        for (int z = 0; z < width; z++) {
            for (int x = 0; x < width; x++) {
                int i = z * width + x;
                if (!occupied(pixels[i])) continue;
                int bits = 3; // down and up faces
                if (!occupied(pixels[z * width + Math.floorMod(x - 1, width)])) bits |= 4;
                if (!occupied(pixels[z * width + Math.floorMod(x + 1, width)])) bits |= 8;
                if (!occupied(pixels[Math.floorMod(z - 1, width) * width + x])) bits |= 16;
                if (!occupied(pixels[Math.floorMod(z + 1, width) * width + x])) bits |= 32;
                faces[i] = (byte) bits;
            }
        }
        return faces;
    }
}
