package org.pad7.prismanative.compiler;

import org.junit.jupiter.api.Test;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

import static org.junit.jupiter.api.Assertions.*;

class SpirvContractTest {
    @Test
    void rejectsMalformedHeadersAndInstructionsWithoutNativeLibraries() {
        for (byte[] bytes : new byte[][]{new byte[0], new byte[19], new byte[20], words(0x07230203, 0x00010500, 0, 2, 0, 0)}) {
            assertThrows(ShaderCompilationException.class, () -> SpirvContract.reflect(bytes, ShaderCompiler.Stage.VERTEX));
        }
        assertThrows(ShaderCompilationException.class, () -> SpirvContract.reflect(
                words(0x07230203, 0x00010500, 0, 2, 0, (10 << 16) | 15), ShaderCompiler.Stage.VERTEX));
    }

    @Test
    void directBufferOwnsCopiedBytesAndHasNativeOrder() {
        byte[] bytes = {3, 2, 35, 7};
        ByteBuffer direct = SpirvContract.directBuffer(bytes);
        bytes[0] = 9;
        assertTrue(direct.isDirect());
        assertEquals(ByteOrder.nativeOrder(), direct.order());
        assertEquals(4, direct.remaining());
        assertEquals(3, direct.get(0));
    }

    private static byte[] words(int... values) {
        ByteBuffer buffer = ByteBuffer.allocate(values.length * 4).order(ByteOrder.LITTLE_ENDIAN);
        for (int value : values) buffer.putInt(value);
        return buffer.array();
    }
}
