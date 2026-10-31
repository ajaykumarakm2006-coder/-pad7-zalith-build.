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
 * Purely CPU-side shader file loading/expansion and shaderc SPIR-V compilation.
 * Terrain and clouds have independent programs, so workers may compile both
 * concurrently. This class never initializes any Vulkan GPU handles.
 */
public final class ShaderPackPreparer {
    public record Sources(NativePack pack, String terrainVertex, String terrainFragment,
                          String cloudVertex, String cloudFragment) {
        public Sources { Objects.requireNonNull(pack); }
    }
    public record Prepared(NativePack pack, CompiledProgramCache.Program terrain,
                           CompiledProgramCache.Program clouds, boolean cached) {
        public Prepared { Objects.requireNonNull(pack); Objects.requireNonNull(terrain); }
    }

    private ShaderPackPreparer() {}

    public static Sources loadSources(Path gameDir, String filename,
                                      Function<String, String> backendInclude) throws IOException {
        var loaded = NativePackLoader.load(gameDir, filename);
        if (loaded.pack().isEmpty()) throw new IOException(loaded.message());
        NativePack pack = loaded.pack().orElseThrow();
        String vertex = IncludeResolver.expand("shaders/basic/terrain/terrain.vsh",
                pack.vertexSource(), pack.includes(), backendInclude);
        String fragment = IncludeResolver.expand("shaders/basic/terrain/terrain.fsh",
                pack.fragmentSource(), pack.includes(), backendInclude);
        String cloudVertex = null, cloudFragment = null;
        if (pack.hasClouds()) {
            cloudVertex = IncludeResolver.expand("shaders/basic/clouds/clouds.vsh",
                    pack.cloudVertexSource(), pack.includes(), backendInclude);
            cloudFragment = IncludeResolver.expand("shaders/basic/clouds/clouds.fsh",
                    pack.cloudFragmentSource(), pack.includes(), backendInclude);
        }
        return new Sources(pack, vertex, fragment, cloudVertex, cloudFragment);
    }

    public static CompiledProgramCache.Program compileTerrain(Path gameDir, Sources sources) {
        return new CompiledProgramCache(gameDir).compile(sources.terrainVertex(),
                sources.terrainFragment(), new ShadercCompiler());
    }

    public static CompiledProgramCache.Program compileClouds(Path gameDir, Sources sources) {
        if (sources.cloudVertex() == null) return null;
        return new CompiledProgramCache(gameDir).compileClouds(sources.cloudVertex(),
                sources.cloudFragment(), new ShadercCompiler());
    }

    public static Prepared combine(Sources sources, CompiledProgramCache.Program terrain,
                                   CompiledProgramCache.Program clouds) {
        boolean cached = terrain.cached() && (clouds == null || clouds.cached());
        return new Prepared(sources.pack(), terrain, clouds, cached);
    }

    /** Synchronous fallback for tests or nonrender-thread utilities. */
    public static Prepared prepare(Path gameDir, String filename,
                                   Function<String, String> backendInclude) throws IOException {
        Sources sources = loadSources(gameDir, filename, backendInclude);
        return combine(sources, compileTerrain(gameDir, sources), compileClouds(gameDir, sources));
    }
}
