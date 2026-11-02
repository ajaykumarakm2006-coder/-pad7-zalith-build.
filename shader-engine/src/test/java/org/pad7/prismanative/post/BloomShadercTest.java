package org.pad7.prismanative.post;

import org.junit.jupiter.api.Test;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import static org.junit.jupiter.api.Assertions.*;
import static org.lwjgl.util.shaderc.Shaderc.*;

/**
 * Fullscreen bloom shaderc compile test using VulkanMod's actual auto-binding
 * and auto-location configuration. These are not terrain ABI shaders.
 */
class BloomShadercTest {
    @Test void compilesThreeRealBloomFragmentsToVulkanSpirv() throws Exception {
        long compiler = shaderc_compiler_initialize();
        assertNotEquals(0L, compiler);
        long options = shaderc_compile_options_initialize();
        assertNotEquals(0L, options);
        try {
            shaderc_compile_options_set_target_env(options,
                    shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_2);
            shaderc_compile_options_set_auto_bind_uniforms(options, true);
            shaderc_compile_options_set_auto_map_locations(options, true);
            Path output = Path.of("build/native-smoke/bloom");
            Files.createDirectories(output);
            for (String name : List.of("bloom_bright", "bloom_blur", "bloom_composite", "bloom_compact_blur", "bloom_selective_bright", "m7_sun_shafts", "m7_integrated_composite")) {
                String file = "assets/prismanative/shaders/post/" + name + ".fsh";
                String source;
                try (var stream = getClass().getClassLoader().getResourceAsStream(file)) {
                    assertNotNull(stream, file);
                    source = new String(stream.readAllBytes(), java.nio.charset.StandardCharsets.UTF_8);
                }
                long result = shaderc_compile_into_spv(compiler, source, shaderc_glsl_fragment_shader,
                        name + ".fsh", "main", options);
                assertNotEquals(0L, result);
                try {
                    assertEquals(shaderc_compilation_status_success, shaderc_result_get_compilation_status(result),
                            name + ": " + shaderc_result_get_error_message(result));
                    ByteBuffer bytes = shaderc_result_get_bytes(result);
                    assertNotNull(bytes);
                    byte[] owned = new byte[bytes.remaining()];
                    bytes.duplicate().get(owned);
                    assertTrue(owned.length > 20);
                    Files.write(output.resolve(name + ".frag.spv"), owned);
                } finally {
                    shaderc_result_release(result);
                }
            }
        } finally {
            shaderc_compile_options_release(options);
            shaderc_compiler_release(compiler);
        }
    }
}
