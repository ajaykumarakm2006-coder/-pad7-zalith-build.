package org.pad7.prismanative;

import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Map;
import java.util.Properties;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Opt-in ZIP shader source provider. Exactly two VulkanMod terrain stages
 * are supported by v0.3. Missing/bad packs always fall back to built-in
 * VulkanMod sources; user-supplied syntactically invalid GLSL can still fail
 * native shader compilation, so use test profiles and known-good samples.
 */
public final class NativePackSource {
    private static final System.Logger LOG = System.getLogger("PrismaNative");
    private static final Set<String> STAGES = Set.of(
            "terrain/terrain.vsh", "terrain/terrain.fsh"
    );
    private static final int MAX_STAGE_BYTES = 256 * 1024;
    private static volatile Snapshot snapshot;

    private record Snapshot(String name, Map<String, String> stages) {
        static Snapshot disabled() { return new Snapshot("disabled", Map.of()); }
    }

    private NativePackSource() {}

    public static void initialize(Path gameDir) {
        loadOnce(gameDir);
    }

    private static Snapshot loadOnce(Path gameDir) {
        Snapshot current = snapshot;
        if (current != null) return current;
        synchronized (NativePackSource.class) {
            if (snapshot != null) return snapshot;
            snapshot = readConfiguration(gameDir);
            return snapshot;
        }
    }

    private static Snapshot readConfiguration(Path gameDir) {
        Path config = gameDir.resolve("config/prismanative.properties");
        Properties settings = new Properties();
        try {
            if (!Files.isRegularFile(config)) {
                LOG.log(System.Logger.Level.INFO,
                        "PrismaNative OFF: config/prismanative.properties missing");
                return Snapshot.disabled();
            }
            try (InputStream in = Files.newInputStream(config)) {
                settings.load(in);
            }
            if (!Boolean.parseBoolean(settings.getProperty("enabled", "false"))) {
                LOG.log(System.Logger.Level.INFO, "PrismaNative OFF by configuration");
                return Snapshot.disabled();
            }
            String filename = settings.getProperty("pack", "").trim();
            if (filename.isEmpty() || filename.length() > 120
                    || filename.contains("/") || filename.contains("\\")
                    || filename.startsWith(".") || !filename.endsWith(".zip")) {
                LOG.log(System.Logger.Level.WARNING, "PrismaNative pack name invalid, falling back");
                return Snapshot.disabled();
            }
            Path directory = gameDir.resolve("shaderpacks").toRealPath();
            Path file = directory.resolve(filename);
            if (!Files.isRegularFile(file) || Files.isSymbolicLink(file)
                    || !file.toRealPath().getParent().equals(directory)) {
                LOG.log(System.Logger.Level.WARNING, "PrismaNative pack unavailable, falling back");
                return Snapshot.disabled();
            }
            try (ZipFile zip = new ZipFile(file.toFile())) {
                Properties manifest = new Properties();
                ZipEntry info = zip.getEntry("prisma-pack.properties");
                if (info == null || info.getSize() > 8192) {
                    throw new IOException("Missing or oversized manifest");
                }
                try (InputStream in = zip.getInputStream(info)) {
                    byte[] bytes = boundedRead(in, 8192);
                    manifest.load(new java.io.ByteArrayInputStream(bytes));
                }
                if (!"1".equals(manifest.getProperty("format"))
                        || !"vulkanmod-terrain".equals(manifest.getProperty("target"))) {
                    throw new IOException("Unsupported native pack format/target");
                }
                java.util.HashMap<String, String> shaders = new java.util.HashMap<>();
                for (String name : STAGES) {
                    ZipEntry entry = zip.getEntry("shaders/basic/" + name);
                    if (entry == null || entry.isDirectory() || entry.getSize() > MAX_STAGE_BYTES) {
                        throw new IOException("Missing/oversized stage " + name);
                    }
                    byte[] bytes;
                    try (InputStream in = zip.getInputStream(entry)) {
                        bytes = boundedRead(in, MAX_STAGE_BYTES);
                    }
                    String source = new String(bytes, StandardCharsets.UTF_8);
                    if (!source.stripLeading().startsWith("#version")) {
                        throw new IOException("GLSL stage lacks #version: " + name);
                    }
                    shaders.put(name, source);
                }
                LOG.log(System.Logger.Level.INFO,
                        "PrismaNative loaded " + filename + " with two native terrain stages");
                return new Snapshot(filename, Map.copyOf(shaders));
            }
        } catch (IOException | SecurityException e) {
            LOG.log(System.Logger.Level.WARNING,
                    "PrismaNative native pack load failed; using original VulkanMod shaders: "
                            + e.getMessage());
            return Snapshot.disabled();
        }
    }

    private static byte[] boundedRead(InputStream input, int limit) throws IOException {
        byte[] bytes = input.readNBytes(limit + 1);
        if (bytes.length > limit) throw new IOException("ZIP entry expanded beyond safe limit");
        return bytes;
    }

    public static String getOverride(Path gameDir, String path, String shaderName) {
        if (path == null || shaderName == null || !STAGES.contains(shaderName)) return null;
        // Other Minecraft, VulkanMod and mod-owned shader sources are untouched.
        if (!path.endsWith("/assets/vulkanmod/shaders/basic/")
                && !path.contains("/assets/vulkanmod/shaders/basic/")) return null;
        return loadOnce(gameDir).stages().get(shaderName);
    }

    public static String injectDefines(String source, List<String> defines) {
        if (defines == null || defines.isEmpty()) return source;
        int firstLine = source.indexOf('\n');
        if (firstLine < 0) return source;
        StringBuilder macros = new StringBuilder();
        for (String define : defines) {
            if (!define.matches("[A-Za-z_][A-Za-z0-9_]*(?:=[A-Za-z0-9_]+)?")) {
                continue;
            }
            macros.append("#define ").append(define.replace('=', ' ')).append('\n');
        }
        return source.substring(0, firstLine + 1) + macros +
                source.substring(firstLine + 1);
    }
}
