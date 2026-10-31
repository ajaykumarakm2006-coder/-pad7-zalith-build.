package org.pad7.prismanative.compiler;

import java.nio.ByteBuffer;
import java.util.Objects;
import java.util.concurrent.atomic.AtomicInteger;

import static org.lwjgl.util.shaderc.Shaderc.*;

/**
 * Uses the launcher's existing LWJGL/shaderc library. Every call owns its native
 * compiler, options and result; no callback may retain a popped MemoryStack.
 */
public final class ShadercCompiler implements ShaderCompiler {
    public static final String CACHE_VERSION = "shaderc-lwjgl-3.3.3-vulkan1.2-spv1.5-pn1";
    private static final int MAX_SOURCE_BYTES = 2 * 1024 * 1024;
    private static final int MAX_SPIRV_BYTES = 8 * 1024 * 1024;
    private static final AtomicInteger LIVE_HANDLES = new AtomicInteger();

    @Override
    public byte[] compile(String filename, String source, Stage stage) {
        Objects.requireNonNull(filename, "filename");
        Objects.requireNonNull(source, "source");
        Objects.requireNonNull(stage, "stage");
        if (source.length() > MAX_SOURCE_BYTES || source.getBytes(java.nio.charset.StandardCharsets.UTF_8).length > MAX_SOURCE_BYTES) {
            throw new ShaderCompilationException(filename + ": expanded shader exceeds 2 MiB");
        }

        long compiler = 0;
        long options = 0;
        long result = 0;
        try {
            compiler = shaderc_compiler_initialize();
            if (compiler == 0) throw new ShaderCompilationException("shaderc compiler initialization failed");
            LIVE_HANDLES.incrementAndGet();
            options = shaderc_compile_options_initialize();
            if (options == 0) throw new ShaderCompilationException("shaderc options initialization failed");
            LIVE_HANDLES.incrementAndGet();
            shaderc_compile_options_set_source_language(options, shaderc_source_language_glsl);
            shaderc_compile_options_set_target_env(options, shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_2);
            shaderc_compile_options_set_target_spirv(options, shaderc_spirv_version_1_5);
            shaderc_compile_options_set_optimization_level(options, shaderc_optimization_level_zero);
            // Native packs declare their own bindings/locations. Never auto-repair
            // a missing contract into a different program behind the pack's back.
            shaderc_compile_options_set_auto_bind_uniforms(options, false);
            shaderc_compile_options_set_auto_map_locations(options, false);
            int kind = stage == Stage.VERTEX ? shaderc_glsl_vertex_shader : shaderc_glsl_fragment_shader;
            result = shaderc_compile_into_spv(compiler, source, kind, filename, "main", options);
            if (result == 0) throw new ShaderCompilationException(filename + ": shaderc returned no result");
            LIVE_HANDLES.incrementAndGet();
            if (shaderc_result_get_compilation_status(result) != shaderc_compilation_status_success) {
                throw new ShaderCompilationException(filename + ":\n" + shaderc_result_get_error_message(result));
            }
            ByteBuffer nativeBytes = shaderc_result_get_bytes(result);
            if (nativeBytes == null || nativeBytes.remaining() < 20 || nativeBytes.remaining() > MAX_SPIRV_BYTES) {
                throw new ShaderCompilationException(filename + ": invalid shaderc output length");
            }
            byte[] owned = new byte[nativeBytes.remaining()];
            nativeBytes.duplicate().get(owned);
            return owned;
        } finally {
            if (result != 0) {
                shaderc_result_release(result);
                LIVE_HANDLES.decrementAndGet();
            }
            if (options != 0) {
                shaderc_compile_options_release(options);
                LIVE_HANDLES.decrementAndGet();
            }
            if (compiler != 0) {
                shaderc_compiler_release(compiler);
                LIVE_HANDLES.decrementAndGet();
            }
        }
    }

    /** Test/diagnostic counter, excluding allocations internal to the driver. */
    public static int liveNativeHandles() {
        return LIVE_HANDLES.get();
    }
}
