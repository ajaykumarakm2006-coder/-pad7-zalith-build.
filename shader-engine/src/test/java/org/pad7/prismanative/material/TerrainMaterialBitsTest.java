package org.pad7.prismanative.material;

import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

class TerrainMaterialBitsTest {
    @Test void preservesAllPossibleVanillaLightmapIndices() {
        for (int sky = 0; sky < 16; sky++) {
            for (int block = 0; block < 16; block++) {
                // Vanilla packed light uses bits 4..7 and 20..23.
                int packed = (sky << 20) | (block << 4);
                int original = TerrainMaterialBits.compressLight(packed);
                for (int material = 0; material <= 3; material++) {
                    int tagged = TerrainMaterialBits.compressLight(
                            TerrainMaterialBits.encode(packed, material));
                    assertEquals(TerrainMaterialBits.lightMapX(original),
                                 TerrainMaterialBits.lightMapX(tagged));
                    assertEquals(TerrainMaterialBits.lightMapY(original),
                                 TerrainMaterialBits.lightMapY(tagged));
                    assertEquals(material,
                                 TerrainMaterialBits.materialFromCompressed(tagged));
                }
            }
        }
    }

    @Test void doesNotChangeOpaqueBlockWhenUntagged() {
        int light = 0x00F000F0;
        assertEquals(light, TerrainMaterialBits.encode(light, TerrainMaterialBits.NONE));
        assertThrows(IllegalArgumentException.class, () -> TerrainMaterialBits.encode(light, 15));
        assertThrows(IllegalArgumentException.class, () -> TerrainMaterialBits.encode(light, -1));
    }

    @Test void shadowChannelLeavesMinecraftLightAndMaterialUnchanged() {
        for (int visibility = 0; visibility <= 15; visibility++) {
            for (int sky = 0; sky < 16; sky++) {
                for (int block = 0; block < 16; block++) {
                    int light = (sky << 20) | (block << 4);
                    int tagged = TerrainMaterialBits.encodeShadow(
                        TerrainMaterialBits.encode(light, TerrainMaterialBits.WATER), visibility);
                    int result = TerrainMaterialBits.compressLight(tagged);
                    assertEquals(visibility, TerrainMaterialBits.shadowFromCompressed(result));
                    assertEquals(TerrainMaterialBits.WATER,
                        TerrainMaterialBits.materialFromCompressed(result));
                    assertEquals(sky, TerrainMaterialBits.lightMapX(result));
                    assertEquals(block, TerrainMaterialBits.lightMapY(result));
                }
            }
        }
        assertThrows(IllegalArgumentException.class,
            () -> TerrainMaterialBits.encodeShadow(0, -1));
        assertThrows(IllegalArgumentException.class,
            () -> TerrainMaterialBits.encodeShadow(0, 16));
    }

    @Test void canClearStaleMaterialBits() {
        int marked = TerrainMaterialBits.encode(0x00F000F0, TerrainMaterialBits.WATER);
        assertEquals(TerrainMaterialBits.NONE,
                TerrainMaterialBits.materialFromCompressed(
                        TerrainMaterialBits.compressLight(TerrainMaterialBits.encode(marked, 0))));
    }
}
