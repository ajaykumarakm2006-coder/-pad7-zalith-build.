package org.pad7.prismanative.compiler;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import org.pad7.prismanative.pack.NativePack;
import org.pad7.prismanative.pack.NativePackLoader;
import org.pad7.prismanative.engine.CompiledProgramCache;
import java.util.concurrent.atomic.AtomicInteger;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.HashMap;
import java.util.Map;
import java.util.zip.ZipFile;

import static org.junit.jupiter.api.Assertions.*;

/** Real libshaderc tests. No Vulkan device or rendering result is implied. */
class ShadercSmokeTest {
    @TempDir Path directory;

    @Test
    void cacheReusesValidPairAndRecompilesCorruptOrChangedSource() throws IOException {
        Map<String, String> backend = backendIncludes();
        String vertex = IncludeResolver.expand("shaders/basic/terrain/terrain.vsh",
                Files.readString(Path.of("samples/templates/terrain.vsh")), Map.of(), backend::get);
        String fragment = IncludeResolver.expand("shaders/basic/terrain/terrain.fsh",
                Files.readString(Path.of("samples/templates/terrain.fsh")), Map.of(), backend::get);
        AtomicInteger calls = new AtomicInteger();
        ShaderCompiler compiler = (name, source, stage) -> {
            calls.incrementAndGet();
            return new ShadercCompiler().compile(name, source, stage);
        };
        var cache = new CompiledProgramCache(directory);
        var cold = cache.compile(vertex, fragment, compiler);
        var warm = cache.compile(vertex, fragment, compiler);
        assertFalse(cold.cached());
        assertTrue(warm.cached());
        assertEquals(2, calls.get());
        assertArrayEquals(cold.vertex(), warm.vertex());
        assertArrayEquals(cold.fragment(), warm.fragment());
        try (var modules = Files.list(directory.resolve("config/prismanative/cache/spirv"))) {
            Path module = modules.filter(p -> p.toString().endsWith(".frag.spv")).findFirst().orElseThrow();
            Files.write(module, new byte[32]);
        }
        var rebuilt = cache.compile(vertex, fragment, compiler);
        assertFalse(rebuilt.cached());
        assertEquals(4, calls.get());
        assertArrayEquals(cold.fragment(), rebuilt.fragment());
        assertFalse(cache.compile(vertex + "\n// changed source\n", fragment, compiler).cached());
        assertEquals(6, calls.get());
        assertEquals(0, ShadercCompiler.liveNativeHandles());
    }

    @Test
    void compilesMinimalStagesAndReleasesSuccessAndFailureResults() {
        ShaderCompiler compiler = new ShadercCompiler();
        for (int i = 0; i < 12; i++) {
            byte[] vertex = compiler.compile("minimal.vert", "#version 450\nvoid main(){gl_Position=vec4(0,0,0,1);}", ShaderCompiler.Stage.VERTEX);
            byte[] fragment = compiler.compile("minimal.frag", "#version 450\nlayout(location=0) out vec4 color; void main(){color=vec4(1);}", ShaderCompiler.Stage.FRAGMENT);
            assertEquals(0x07230203, java.nio.ByteBuffer.wrap(vertex).order(java.nio.ByteOrder.LITTLE_ENDIAN).getInt());
            assertFalse(SpirvContract.reflect(fragment, ShaderCompiler.Stage.FRAGMENT).outputs().isEmpty());
            ShaderCompilationException error = assertThrows(ShaderCompilationException.class, () ->
                    compiler.compile("broken.frag", "#version 450\nthis is invalid GLSL", ShaderCompiler.Stage.FRAGMENT));
            assertTrue(error.getMessage().contains("broken.frag"));
            assertEquals(0, ShadercCompiler.liveNativeHandles());
        }
    }

    @Test
    void compilesEveryGeneratedNativePackAndValidatesBothStageContracts() throws IOException {
        Map<String, String> backend = backendIncludes();
        Path packs = directory.resolve("shaderpacks");
        Files.createDirectories(packs);
        int count = 0;
        try (var samples = Files.list(Path.of("dist"))) {
            for (Path archive : samples.filter(path -> path.getFileName().toString().endsWith(".zip")).sorted().toList()) {
                Files.copy(archive, packs.resolve(archive.getFileName()), StandardCopyOption.REPLACE_EXISTING);
                NativePack pack = NativePackLoader.load(directory, archive.getFileName().toString()).pack().orElseThrow();
                Compiled compiled = compile(pack, backend);
                SpirvContract.validateTerrain(compiled.vertex, compiled.fragment);
                Path output = Path.of("build", "native-smoke", archive.getFileName().toString().replace(".zip", ""));
                Files.createDirectories(output);
                Files.write(output.resolve("terrain.vert.spv"), compiled.vertex);
                Files.write(output.resolve("terrain.frag.spv"), compiled.fragment);
                Files.writeString(output.resolve("terrain.vert.expanded.glsl"), compiled.vertexSource);
                Files.writeString(output.resolve("terrain.frag.expanded.glsl"), compiled.fragmentSource);
                if (pack.hasClouds()) {
                    String cloudVertex = IncludeResolver.expand(
                            "shaders/basic/clouds/clouds.vsh", pack.cloudVertexSource(), pack.includes(), backend::get);
                    String cloudFragment = IncludeResolver.expand(
                            "shaders/basic/clouds/clouds.fsh", pack.cloudFragmentSource(), pack.includes(), backend::get);
                    var cloudPair = new CompiledProgramCache(directory).compileClouds(
                            cloudVertex, cloudFragment, new ShadercCompiler());
                    SpirvContract.validateClouds(cloudPair.vertex(), cloudPair.fragment());
                    Files.write(output.resolve("clouds.vert.spv"), cloudPair.vertex());
                    Files.write(output.resolve("clouds.frag.spv"), cloudPair.fragment());
                    Files.writeString(output.resolve("clouds.vert.expanded.glsl"), cloudVertex);
                    Files.writeString(output.resolve("clouds.frag.expanded.glsl"), cloudFragment);
                }
                count++;
            }
        }
        assertTrue(count >= 5, "Generate all legacy/identity/daylight/cloudscape packs before the smoke task");
        assertEquals(0, ShadercCompiler.liveNativeHandles());
    }

    @Test
    void rejectsCompilableButIncompatibleBindingsLayoutsAndVaryings() throws IOException {
        Map<String, String> backend = backendIncludes();
        String vertex = IncludeResolver.expand("shaders/basic/terrain/terrain.vsh",
                Files.readString(Path.of("samples/templates/terrain.vsh")), Map.of(), backend::get);
        String fragment = IncludeResolver.expand("shaders/basic/terrain/terrain.fsh",
                Files.readString(Path.of("samples/templates/terrain.fsh")), Map.of(), backend::get);
        ShaderCompiler compiler = new ShadercCompiler();
        byte[] goodVertex = compiler.compile("terrain.vert", vertex, ShaderCompiler.Stage.VERTEX);
        byte[] goodFragment = compiler.compile("terrain.frag", fragment, ShaderCompiler.Stage.FRAGMENT);
        SpirvContract.validateTerrain(goodVertex, goodFragment);

        String badBinding = fragment.replace("binding = 3", "binding = 5");
        byte[] binding = compiler.compile("binding.frag", badBinding, ShaderCompiler.Stage.FRAGMENT);
        assertThrows(ShaderCompilationException.class, () -> SpirvContract.validateTerrain(goodVertex, binding));

        String badLayout = fragment.replace("ivec2 TextureSize;", "vec2 TextureSize;");
        byte[] layout = compiler.compile("layout.frag", badLayout, ShaderCompiler.Stage.FRAGMENT);
        assertThrows(ShaderCompilationException.class, () -> SpirvContract.validateTerrain(goodVertex, layout));

        String badVarying = fragment.replace("layout (location = 4) in flat float fadeFactor;", "layout (location = 4) in float fadeFactor;");
        byte[] varying = compiler.compile("varying.frag", badVarying, ShaderCompiler.Stage.FRAGMENT);
        assertThrows(ShaderCompilationException.class, () -> SpirvContract.validateTerrain(goodVertex, varying));
        assertEquals(0, ShadercCompiler.liveNativeHandles());
    }

    @Test
    void rejectsCloudShaderWithIncompatibleVulkanBinding() throws IOException {
        var backend = backendIncludes();
        String vertex = IncludeResolver.expand("shaders/basic/clouds/clouds.vsh",
                Files.readString(Path.of("samples/templates/clouds.vsh")), Map.of(), backend::get);
        String fragment = IncludeResolver.expand("shaders/basic/clouds/clouds.fsh",
                Files.readString(Path.of("samples/templates/clouds.fsh")), Map.of(), backend::get);
        var compiler = new ShadercCompiler();
        byte[] goodVertex = compiler.compile("clouds.vsh", vertex, ShaderCompiler.Stage.VERTEX);
        byte[] goodFragment = compiler.compile("clouds.fsh", fragment, ShaderCompiler.Stage.FRAGMENT);
        SpirvContract.validateClouds(goodVertex, goodFragment);
        assertTrue(new CompiledProgramCache(directory).compileClouds(vertex, fragment, compiler).cached()
                || Files.isDirectory(directory.resolve("config/prismanative/cache/spirv")));
        byte[] badFragment = compiler.compile("bad-clouds.fsh",
                fragment.replace("binding = 1", "binding = 2"), ShaderCompiler.Stage.FRAGMENT);
        assertThrows(ShaderCompilationException.class, () ->
                SpirvContract.validateClouds(goodVertex, badFragment));
        assertEquals(0, ShadercCompiler.liveNativeHandles());
    }

    private static Compiled compile(NativePack pack, Map<String, String> backend) {
        String vertexSource = IncludeResolver.expand("shaders/basic/terrain/terrain.vsh", pack.vertexSource(), pack.includes(), backend::get);
        String fragmentSource = IncludeResolver.expand("shaders/basic/terrain/terrain.fsh", pack.fragmentSource(), pack.includes(), backend::get);
        ShaderCompiler compiler = new ShadercCompiler();
        return new Compiled(compiler.compile(pack.name() + "/terrain.vsh", vertexSource, ShaderCompiler.Stage.VERTEX),
                compiler.compile(pack.name() + "/terrain.fsh", fragmentSource, ShaderCompiler.Stage.FRAGMENT), vertexSource, fragmentSource);
    }

    private static Map<String, String> backendIncludes() throws IOException {
        String jar = System.getProperty("prismanative.vulkanmodJar", System.getenv("PN_VULKANMOD_JAR"));
        if (jar == null || jar.isBlank()) throw new AssertionError("Set prismanative.vulkanmodJar to the verified VulkanMod JAR for native smoke tests");
        Map<String, String> result = new HashMap<>();
        try (ZipFile archive = new ZipFile(jar)) {
            for (String name : new String[]{"light.glsl", "fog.glsl"}) {
                var entry = archive.getEntry("assets/vulkanmod/shaders/include/" + name);
                if (entry == null) throw new AssertionError("Pinned backend is missing " + name);
                try (var input = archive.getInputStream(entry)) {
                    result.put(name, new String(input.readAllBytes(), StandardCharsets.UTF_8));
                }
            }
        }
        return result;
    }

    private record Compiled(byte[] vertex, byte[] fragment, String vertexSource, String fragmentSource) {}
}
