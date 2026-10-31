package org.pad7.prismanative.engine;

import org.pad7.prismanative.compiler.ShaderCompiler;
import org.pad7.prismanative.compiler.ShadercCompiler;
import org.pad7.prismanative.compiler.SpirvContract;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Comparator;
import java.util.HexFormat;
import java.util.List;

/** Bounded source/SPIR-V cache. VkPipeline data is deliberately not persisted. */
public final class CompiledProgramCache {
    private static final long MAX_CACHE_BYTES = 64L * 1024 * 1024;
    private static final int MAX_MODULE_BYTES = 8 * 1024 * 1024;
    private final Path directory;

    public record Program(byte[] vertex, byte[] fragment, boolean cached) {}

    public CompiledProgramCache(Path gameDir) { directory = gameDir.resolve("config/prismanative/cache/spirv"); }

    public Program compile(String vertexSource, String fragmentSource, ShaderCompiler compiler) {
        return compileFamily("terrain", vertexSource, fragmentSource, compiler);
    }

    public Program compileClouds(String vertexSource, String fragmentSource, ShaderCompiler compiler) {
        return compileFamily("clouds", vertexSource, fragmentSource, compiler);
    }

    private Program compileFamily(String family, String vertexSource, String fragmentSource, ShaderCompiler compiler) {
        if (!family.equals("terrain") && !family.equals("clouds")) throw new IllegalArgumentException("Unknown shader family");
        String key = hash(ShadercCompiler.CACHE_VERSION + "\0native-" + family + "-abi1\0"
                + vertexSource + "\0" + fragmentSource);
        Path vertexFile = directory.resolve(key + ".vert.spv");
        Path fragmentFile = directory.resolve(key + ".frag.spv");
        try {
            if (safeDirectory() && regularModule(vertexFile) && regularModule(fragmentFile)) {
                byte[] vertex = Files.readAllBytes(vertexFile);
                byte[] fragment = Files.readAllBytes(fragmentFile);
                validateFamily(family, vertex, fragment);
                return new Program(vertex, fragment, true);
            }
        } catch (IOException | IllegalArgumentException ignored) {
            // An interrupted write or obsolete/corrupt cache is a cache miss.
        }
        byte[] vertex = compiler.compile(family + "/" + family + ".vsh", vertexSource, ShaderCompiler.Stage.VERTEX);
        byte[] fragment = compiler.compile(family + "/" + family + ".fsh", fragmentSource, ShaderCompiler.Stage.FRAGMENT);
        validateFamily(family, vertex, fragment);
        try {
            if (safeDirectory()) {
                Files.createDirectories(directory);
                write(vertexFile, vertex);
                write(fragmentFile, fragment);
                prune();
            }
        } catch (IOException ignored) {
            // A read-only or full cache must not prevent a valid native program.
        }
        return new Program(vertex, fragment, false);
    }

    private static void validateFamily(String family, byte[] vertex, byte[] fragment) {
        if (family.equals("clouds")) SpirvContract.validateClouds(vertex, fragment);
        else SpirvContract.validateTerrain(vertex, fragment);
    }

    private boolean safeDirectory() {
        for (Path current = directory; current != null && current.getNameCount() > 0; current = current.getParent()) {
            if (Files.isSymbolicLink(current)) return false;
        }
        return true;
    }

    private static boolean regularModule(Path path) throws IOException {
        return Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS) && Files.size(path) >= 20
                && Files.size(path) <= MAX_MODULE_BYTES;
    }

    private static void write(Path target, byte[] bytes) throws IOException {
        Path temporary = Files.createTempFile(target.getParent(), "module-", ".tmp");
        try {
            Files.write(temporary, bytes);
            Files.move(temporary, target, StandardCopyOption.REPLACE_EXISTING);
        } finally { Files.deleteIfExists(temporary); }
    }

    private void prune() throws IOException {
        List<Path> entries;
        try (var files = Files.list(directory)) {
            entries = files.filter(p -> p.getFileName().toString().matches("[0-9a-f]{64}\\.(vert|frag)\\.spv"))
                    .filter(p -> Files.isRegularFile(p, LinkOption.NOFOLLOW_LINKS))
                    .sorted(Comparator.comparingLong(CompiledProgramCache::modified)).toList();
        }
        long total = 0;
        for (Path entry : entries) total += Files.size(entry);
        for (Path entry : entries) {
            if (total <= MAX_CACHE_BYTES) break;
            long bytes = Files.size(entry);
            Files.deleteIfExists(entry);
            total -= bytes;
        }
    }

    private static long modified(Path p) {
        try { return Files.getLastModifiedTime(p).toMillis(); }
        catch (IOException ignored) { return 0; }
    }

    private static String hash(String source) {
        try { return HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(source.getBytes(StandardCharsets.UTF_8))); }
        catch (NoSuchAlgorithmException impossible) { throw new AssertionError(impossible); }
    }
}
