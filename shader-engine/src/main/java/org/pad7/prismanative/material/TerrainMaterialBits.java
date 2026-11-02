package org.pad7.prismanative.material;

/**
 * The official compressed VulkanMod terrain vertex stores a 16-bit packed
 * light value in Position.w. Only bits 4..7 and 12..15 are sampled by
 * VulkanMod light.glsl, leaving bits 0..3 unused.
 *
 * Material ID lives in those four low bits. No vertex-stride change, no
 * modification to vanilla light channels, world data or gameplay.
 * The marker is inserted while chunk geometry is built; stock shader
 * programs ignore it. Reserved IDs must be zero on other vertices.
 */
public final class TerrainMaterialBits {
    public static final int NONE = 0;
    public static final int WATER = 1;
    public static final int LAVA = 2;
    public static final int EMISSIVE = 3;
    public static final int WATER_COVERED = 4; // M7: beneath ice or occluding solid; no sky reflection
    public static final int MASK = 0xF;
    public static final int SHADOW_MASK = 0xF << 16; // compressed bits 8..11

    private TerrainMaterialBits() {}

    /** Input is the original 32-bit packed Minecraft light, prior to compression. */
    public static int encode(int light, int material) {
        if (material < NONE || material > WATER_COVERED) {
            throw new IllegalArgumentException("Unsupported material ID: " + material);
        }
        return (light & ~MASK) | material;
    }

    /** Four bits of fixed-direction contact-shadow visibility, 15=bright. */
    public static int encodeShadow(int light, int visibility) {
        if (visibility < 0 || visibility > 15) throw new IllegalArgumentException("visibility must be 0..15");
        return (light & ~SHADOW_MASK) | (visibility << 16);
    }
    public static int shadowFromCompressed(int compressedLight) {
        return (compressedLight >>> 8) & 0xF;
    }

    /** Reproduce official CompressedVertexBuilder's storage transform. */
    public static int compressLight(int light) {
        return (((light >>> 8) & 0xFF00) | (light & 0xFF)) & 0xFFFF;
    }

    public static int materialFromCompressed(int compressedLight) {
        return compressedLight & MASK;
    }

    /** Keep lightmap indices identical to the official sample_lightmap2() GLSL. */
    public static int lightMapX(int compressedLight) {
        return (compressedLight >>> 12) & 0xF;
    }

    public static int lightMapY(int compressedLight) {
        return (compressedLight >>> 4) & 0xF;
    }
}
