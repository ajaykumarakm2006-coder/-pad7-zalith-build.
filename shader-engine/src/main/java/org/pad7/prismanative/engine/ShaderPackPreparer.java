package org.pad7.prismanative.engine;

import org.pad7.prismanative.compiler.IncludeResolver;
import org.pad7.prismanative.compiler.ShadercCompiler;
import org.pad7.prismanative.pack.NativePack;
import org.pad7.prismanative.pack.NativePackLoader;

import java.io.IOException;
import java.nio.file.Path;
import java.util.Objects;
import java.util.function.Function;

/**
 * Entire CPU-side shader loading, GLSL include expansion, shaderc compilation,
 * SPIR-V contract validation and disk cache are done independently of the
 * Vulkan renderer thread. GPU pipelines are deliberately NOT created here.
 */
public final class ShaderPackPreparer {
    public record Prepared(NativePack pack, CompiledProgramCache.Program terrain,
                           CompiledProgramCache.Program clouds, boolean cached) {
        public Prepared {
            Objects.requireNonNull(pack);
            Objects.requireNonNull(terrain);
        }
    }

    private ShaderPackPreparer() {}

    public static Prepared prepare(Path gameDir, String filename,
                                   Function<String, String> backendInclude) throws IOException {
        var loaded = NativePackLoader.load(gameDir, filename);
        if (loaded.pack().isEmpty())
            throw new IOException(loaded.message());
        NativePack pack = loaded.pack().orElseThrow();
        ShadercCompiler compiler = new ShadercCompiler();
        CompiledProgramCache cache = new CompiledProgramCache(gameDir);

        String vertex = IncludeResolver.expand("shaders/basic/terrain/terrain.vsh",
                pack.vertexSource(), pack.includes(), backendInclude);
        String fragment = IncludeResolver.expand("shaders/basic/terrain/terrain.fsh",
                pack.fragmentSource(), pack.includes(), backendInclude);
        var terrain = cache.compile(vertex, fragment, compiler);
        CompiledProgramCache.Program clouds = null;
        boolean cached = terrain.cached();
        if (pack.hasClouds()) {
            String cloudVertex = IncludeResolver.expand("shaders/basic/clouds/clouds.vsh",
                    pack.cloudVertexSource(), pack.includes(), backendInclude);
            String cloudFragment = IncludeResolver.expand("shaders/basic/clouds/clouds.fsh",
                    pack.cloudFragmentSource(), pack.includes(), backendInclude);
            clouds = cache.compileClouds(cloudVertex, cloudFragment, compiler);
            cached &= clouds.cached();
        }
        return new Prepared(pack, terrain, clouds, cached);
    }
}
