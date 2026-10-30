package org.pad7.prismanative;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.StandardCharsets;
import java.nio.charset.CodingErrorAction;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Properties;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Legacy native-format, opt-in terrain-pack loader. Never touches other shader
 * stages, user worlds, launcher settings or the Vulkan backend.
 *
 * M0 only verifies input bounds and the expected stage container; it does not
 * guarantee SPIR-V compilation or transactional GPU pipeline activation.
 */
public final class NativePackSource {
    private static final System.Logger LOG = System.getLogger("PrismaNative");
    private static final Set<String> STAGES = Set.of(
            "terrain/terrain.vsh", "terrain/terrain.fsh"
    );
    private static final int MAX_CONFIG_BYTES = 8192;
    private static final int MAX_MANIFEST_BYTES = 8192;
    private static final int MAX_STAGE_BYTES = 256 * 1024;
    private static final int MAX_ARCHIVE_ENTRIES = 128;
    private static final String EXACT_SHADER_DIRECTORY = "/assets/vulkanmod/shaders/basic/";
    private static volatile Snapshot snapshot;

    private record Snapshot(String name, Map<String, String> stages, String status) {
        static Snapshot disabled(String status) {
            return new Snapshot("disabled", Map.of(), status);
        }
    }

    private NativePackSource() {}

    public static void initialize(Path gameDir) { loadOnce(gameDir); }

    public static String status() {
        Snapshot current = snapshot;
        return current == null ? "not initialized" : current.status();
    }

    private static Snapshot loadOnce(Path gameDir) {
        Snapshot result = snapshot;
        if (result != null) return result;
        synchronized (NativePackSource.class) {
            if (snapshot == null) snapshot = readConfiguration(gameDir);
            return snapshot;
        }
    }

    private static Snapshot readConfiguration(Path gameDir) {
        Path config = gameDir.resolve("config/prismanative.properties");
        Properties settings = new Properties();
        try {
            if (!Files.isRegularFile(config)) {
                return Snapshot.disabled("OFF: configuration missing");
            }
            if (Files.size(config) > MAX_CONFIG_BYTES) {
                throw new IOException("Configuration exceeds 8192 bytes");
            }
            try (InputStream in = Files.newInputStream(config)) {
                settings.load(new ByteArrayInputStream(boundedRead(in, MAX_CONFIG_BYTES)));
            }
            if (!Boolean.parseBoolean(settings.getProperty("enabled", "false"))) {
                return Snapshot.disabled("OFF: disabled in configuration");
            }
            String filename = settings.getProperty("pack", "").trim();
            if (filename.isEmpty() || filename.length() > 120
                    || filename.contains("/") || filename.contains("\\")
                    || filename.startsWith(".") || !filename.endsWith(".zip")) {
                throw new IOException("Pack name must be a single ZIP filename");
            }
            Path directory = gameDir.resolve("shaderpacks").toRealPath();
            Path file = directory.resolve(filename);
            if (!Files.isRegularFile(file) || Files.isSymbolicLink(file)
                    || !file.toRealPath().getParent().equals(directory)) {
                throw new IOException("Selected pack missing or unsafe");
            }
            try (ZipFile zip = new ZipFile(file.toFile())) {
                int entryCount = 0;
                HashSet<String> names = new HashSet<>();
                for (var entries = zip.entries(); entries.hasMoreElements();) {
                    ZipEntry entry = entries.nextElement();
                    if (++entryCount > MAX_ARCHIVE_ENTRIES) {
                        throw new IOException("Pack has too many entries");
                    }
                    String name = entry.getName();
                    if (!names.add(name) || name.startsWith("/")
                            || name.contains("../") || name.contains("\\")
                            || name.contains("//")) {
                        throw new IOException("Duplicate or unsafe ZIP entry: " + name);
                    }
                }
                ZipEntry info = zip.getEntry("prisma-pack.properties");
                if (info == null || info.isDirectory()
                        || info.getSize() > MAX_MANIFEST_BYTES) {
                    throw new IOException("Missing or oversized pack manifest");
                }
                Properties manifest = new Properties();
                try (InputStream in = zip.getInputStream(info)) {
                    manifest.load(new ByteArrayInputStream(
                            boundedRead(in, MAX_MANIFEST_BYTES)));
                }
                if (!"1".equals(manifest.getProperty("format"))
                        || !"vulkanmod-terrain".equals(manifest.getProperty("target"))) {
                    throw new IOException("Unsupported pack format / Vulkan backend");
                }
                Map<String, String> shaders = new HashMap<>();
                for (String name : STAGES) {
                    ZipEntry entry = zip.getEntry("shaders/basic/" + name);
                    if (entry == null || entry.isDirectory()
                            || entry.getSize() > MAX_STAGE_BYTES) {
                        throw new IOException("Missing or oversized shader " + name);
                    }
                    byte[] bytes;
                    try (InputStream in = zip.getInputStream(entry)) {
                        bytes = boundedRead(in, MAX_STAGE_BYTES);
                    }
                    String source = strictUtf8(bytes);
                    if (source.startsWith("\uFEFF")) source = source.substring(1);
                    // #version must be the first actual directive. Do not allow
                    // leading whitespace: upstream macro injection is line-based.
                    if (!source.matches("(?s)^#version[ \\t]+[0-9]{3}[^\\r\\n]*\\r?\\n.*")) {
                        throw new IOException("Invalid first-line GLSL #version: " + name);
                    }
                    shaders.put(name, source);
                }
                Snapshot loaded = new Snapshot(filename, Map.copyOf(shaders),
                        "READY: " + filename + " (2 VulkanMod terrain stages)");
                LOG.log(System.Logger.Level.INFO, loaded.status());
                return loaded;
            }
        } catch (IOException | RuntimeException e) {
            String message = "OFF: " + e.getClass().getSimpleName() + ": " + e.getMessage();
            LOG.log(System.Logger.Level.WARNING, message + "; using stock VulkanMod shaders");
            return Snapshot.disabled(message);
        }
    }

    private static String strictUtf8(byte[] bytes) throws CharacterCodingException {
        return StandardCharsets.UTF_8.newDecoder()
                .onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT)
                .decode(ByteBuffer.wrap(bytes)).toString();
    }

    private static byte[] boundedRead(InputStream input, int limit) throws IOException {
        byte[] bytes = input.readNBytes(limit + 1);
        if (bytes.length > limit) throw new IOException("Entry expanded beyond safe limit");
        return bytes;
    }

    public static String getOverride(Path gameDir, String path, String shaderName) {
        if (path == null || shaderName == null || !STAGES.contains(shaderName)) return null;
        if (!path.endsWith(EXACT_SHADER_DIRECTORY)) return null;
        return loadOnce(gameDir).stages().get(shaderName);
    }

    /** Match VulkanMod's own #define insertion semantics, including "NAME value". */
    public static String injectDefines(String source, List<String> defines) {
        if (defines == null || defines.isEmpty()) return source;
        int firstLine = source.indexOf('\n');
        if (firstLine < 0) return source;
        StringBuilder macros = new StringBuilder();
        for (String define : defines) {
            if (define != null && !define.contains("\n") && !define.contains("\r")) {
                macros.append("#define ").append(define).append('\n');
            }
        }
        return source.substring(0, firstLine + 1)
                + macros + source.substring(firstLine + 1);
    }
}
