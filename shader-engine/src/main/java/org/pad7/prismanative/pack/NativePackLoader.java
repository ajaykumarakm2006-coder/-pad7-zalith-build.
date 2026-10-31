package org.pad7.prismanative.pack;

import org.pad7.prismanative.settings.EngineSettings;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.HashMap;
import java.util.HashSet;
import java.util.HexFormat;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Optional;
import java.util.Properties;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** Bounded read-only virtual filesystem for existing format=1 native packs. */
public final class NativePackLoader {
    public static final int MAX_ENTRIES = 1024;
    public static final int MAX_STAGE_BYTES = 256 * 1024;
    public static final int MAX_SOURCE_BYTES = 2 * 1024 * 1024;
    public static final int MAX_ARCHIVE_BYTES = 8 * 1024 * 1024;
    private static final long MAX_EXPANDED_BYTES = 16L * 1024 * 1024;
    private static final int MAX_MANIFEST_BYTES = 8192;
    private static final String MANIFEST = "prisma-pack.properties";

    private NativePackLoader() {}

    public record LoadResult(Optional<NativePack> pack, String message) {
        public LoadResult {
            pack = java.util.Objects.requireNonNull(pack, "pack");
            message = java.util.Objects.requireNonNull(message, "message");
        }
        public boolean loaded() { return pack.isPresent(); }
    }

    public static LoadResult load(Path gameDir) {
        EngineSettings.ReadResult configuration = EngineSettings.read(gameDir);
        if (!configuration.settings().enabled()) return empty(configuration.message());
        return load(gameDir, configuration.settings().pack());
    }

    /** Read a candidate by filename without changing its selection or enabling it. */
    public static LoadResult load(Path gameDir, String filename) {
        if (!EngineSettings.validPackFilename(filename)) return empty("Invalid native pack filename; stock rendering retained");
        try {
            Path directory = gameDir.resolve("shaderpacks").toRealPath();
            Path candidate = directory.resolve(filename);
            if (Files.isSymbolicLink(candidate) || !Files.isRegularFile(candidate, LinkOption.NOFOLLOW_LINKS)
                    || !candidate.toRealPath().getParent().equals(directory)) {
                throw new IOException("Selected pack is unavailable or is a symbolic link");
            }
            long archiveBytes = Files.size(candidate);
            if (archiveBytes > MAX_ARCHIVE_BYTES) throw new IOException("Pack ZIP exceeds 8 MiB native-pack budget");
            String archiveHash = sha256(candidate);
            try (ZipFile archive = new ZipFile(candidate.toFile())) {
                Map<String, ZipEntry> entries = inspectEntries(archive);
                Properties manifest = new Properties();
                manifest.load(new ByteArrayInputStream(read(archive, required(entries, MANIFEST), MAX_MANIFEST_BYTES)));
                if (!"1".equals(manifest.getProperty("format"))
                        || !"vulkanmod-terrain".equals(manifest.getProperty("target"))) {
                    throw new IOException("Unsupported native pack format/target (expected format=1,target=vulkanmod-terrain)");
                }
                Map<String, String> stages = new HashMap<>();
                int sourceBytes = 0;
                for (String stage : List.of(NativePack.VERTEX_STAGE, NativePack.FRAGMENT_STAGE)) {
                    String path = NativePack.STAGE_PREFIX + stage;
                    byte[] bytes = read(archive, required(entries, path), MAX_STAGE_BYTES);
                    sourceBytes += bytes.length;
                    String source = utf8(bytes, path);
                    if (versionDirectiveEnd(source) < 0) throw new IOException("Stage must begin with #version: " + path);
                    stages.put(stage, source);
                }
                boolean cloudVertex = entries.containsKey(NativePack.STAGE_PREFIX + NativePack.CLOUD_VERTEX_STAGE);
                boolean cloudFragment = entries.containsKey(NativePack.STAGE_PREFIX + NativePack.CLOUD_FRAGMENT_STAGE);
                if (cloudVertex != cloudFragment) {
                    throw new IOException("Optional cloud vertex and fragment stages must both be present");
                }
                if (cloudVertex) {
                    for (String stage : List.of(NativePack.CLOUD_VERTEX_STAGE, NativePack.CLOUD_FRAGMENT_STAGE)) {
                        String path = NativePack.STAGE_PREFIX + stage;
                        byte[] bytes = read(archive, required(entries, path), MAX_STAGE_BYTES);
                        sourceBytes += bytes.length;
                        if (sourceBytes > MAX_SOURCE_BYTES) throw new IOException("Native stages exceed source byte budget");
                        String source = utf8(bytes, path);
                        if (versionDirectiveEnd(source) < 0) throw new IOException("Cloud stage must begin with #version: " + path);
                        stages.put(stage, source);
                    }
                }
                Map<String, String> includes = new HashMap<>();
                for (Map.Entry<String, ZipEntry> item : entries.entrySet()) {
                    if (item.getKey().startsWith("shaders/") && item.getKey().endsWith(".glsl") && !item.getValue().isDirectory()) {
                        byte[] bytes = read(archive, item.getValue(), MAX_STAGE_BYTES);
                        sourceBytes += bytes.length;
                        if (sourceBytes > MAX_SOURCE_BYTES) throw new IOException("Pack source exceeds 2 MiB expanded budget");
                        includes.put(item.getKey(), utf8(bytes, item.getKey()));
                    }
                }
                if (Files.size(candidate) != archiveBytes || !sha256(candidate).equals(archiveHash)) {
                    throw new IOException("Pack changed during loading; retry after copying it completely");
                }
                return new LoadResult(Optional.of(new NativePack(filename, archiveHash, stages, includes)),
                        "Loaded native terrain source: " + filename);
            }
        } catch (IOException | SecurityException | IllegalArgumentException failure) {
            return empty("Native pack rejected; stock rendering retained: " + failure.getMessage());
        }
    }

    /** Eligible regular ZIPs only; catalog inspection never creates directories. */
    public static List<String> listPacks(Path gameDir) {
        Path directory = gameDir.resolve("shaderpacks");
        if (!Files.isDirectory(directory)) return List.of();
        try (var files = Files.list(directory)) {
            return files.filter(path -> !Files.isSymbolicLink(path))
                    .filter(path -> Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS))
                    .map(path -> path.getFileName().toString()).filter(EngineSettings::validPackFilename)
                    .sorted(String.CASE_INSENSITIVE_ORDER.thenComparing(java.util.Comparator.naturalOrder())).toList();
        } catch (IOException | SecurityException failure) {
            return List.of();
        }
    }

    private static Map<String, ZipEntry> inspectEntries(ZipFile archive) throws IOException {
        Map<String, ZipEntry> entries = new HashMap<>();
        Set<String> foldedNames = new HashSet<>();
        long expandedBytes = 0;
        var enumeration = archive.entries();
        while (enumeration.hasMoreElements()) {
            ZipEntry entry = enumeration.nextElement();
            if (entries.size() >= MAX_ENTRIES) throw new IOException("ZIP has more than 1024 entries");
            String name = entry.getName();
            validateArchivePath(name, entry.isDirectory());
            if (!foldedNames.add(name.toLowerCase(Locale.ROOT))) throw new IOException("Duplicate or case-ambiguous ZIP entry: " + name);
            if (entry.getSize() < 0) throw new IOException("ZIP entry lacks an expanded size: " + name);
            expandedBytes += entry.getSize();
            if (expandedBytes > MAX_EXPANDED_BYTES) throw new IOException("ZIP exceeds 16 MiB expanded budget");
            entries.put(name, entry);
        }
        return entries;
    }

    private static void validateArchivePath(String name, boolean directory) throws IOException {
        if (name.isEmpty() || name.length() > 512 || name.startsWith("/") || name.indexOf('\\') >= 0 || name.indexOf(':') >= 0) {
            throw new IOException("Invalid ZIP path: " + name);
        }
        String path = directory && name.endsWith("/") ? name.substring(0, name.length() - 1) : name;
        for (String part : path.split("/", -1)) {
            if (part.isEmpty() || part.equals(".") || part.equals("..")) throw new IOException("Unsafe ZIP path: " + name);
            for (int index = 0; index < part.length(); index++) {
                if (part.charAt(index) < 32 || part.charAt(index) == 127) throw new IOException("Control character in ZIP path");
            }
        }
    }

    private static ZipEntry required(Map<String, ZipEntry> entries, String path) throws IOException {
        ZipEntry entry = entries.get(path);
        if (entry == null || entry.isDirectory()) throw new IOException("Missing native pack entry: " + path);
        return entry;
    }

    private static byte[] read(ZipFile archive, ZipEntry entry, int limit) throws IOException {
        if (entry.getSize() > limit) throw new IOException("Oversized native entry: " + entry.getName());
        try (InputStream input = archive.getInputStream(entry)) {
            byte[] bytes = input.readNBytes(limit + 1);
            if (bytes.length > limit) throw new IOException("Expanded native entry exceeds limit: " + entry.getName());
            return bytes;
        }
    }

    private static String utf8(byte[] bytes, String path) throws IOException {
        try {
            return StandardCharsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT)
                    .onUnmappableCharacter(CodingErrorAction.REPORT).decode(ByteBuffer.wrap(bytes)).toString();
        } catch (CharacterCodingException failure) {
            throw new IOException("Native source is not valid UTF-8: " + path, failure);
        }
    }

    private static String sha256(Path file) throws IOException {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            try (InputStream input = Files.newInputStream(file)) {
                byte[] buffer = new byte[8192];
                int count;
                long bytesRead = 0;
                while ((count = input.read(buffer)) != -1) {
                    bytesRead += count;
                    if (bytesRead > MAX_ARCHIVE_BYTES) throw new IOException("Pack grew beyond the 8 MiB ZIP budget while loading");
                    digest.update(buffer, 0, count);
                }
            }
            return HexFormat.of().formatHex(digest.digest());
        } catch (NoSuchAlgorithmException impossible) {
            throw new AssertionError("Java requires SHA-256", impossible);
        }
    }

    private static LoadResult empty(String message) { return new LoadResult(Optional.empty(), message); }

    /** End of the first #version line, allowing only comments/whitespace before it. */
    public static int versionDirectiveEnd(String source) {
        int position = 0;
        while (position < source.length()) {
            if (Character.isWhitespace(source.charAt(position))) { position++; continue; }
            if (source.startsWith("//", position)) {
                int newline = source.indexOf('\n', position + 2);
                if (newline < 0) return -1;
                position = newline + 1;
                continue;
            }
            if (source.startsWith("/*", position)) {
                int end = source.indexOf("*/", position + 2);
                if (end < 0) return -1;
                position = end + 2;
                continue;
            }
            break;
        }
        if (!source.startsWith("#", position)) return -1;
        position++;
        while (position < source.length() && (source.charAt(position) == ' ' || source.charAt(position) == '\t')) position++;
        if (!source.startsWith("version", position)) return -1;
        position += "version".length();
        if (position >= source.length() || !Character.isWhitespace(source.charAt(position))) return -1;
        int newline = source.indexOf('\n', position);
        return newline < 0 ? source.length() : newline + 1;
    }
}
