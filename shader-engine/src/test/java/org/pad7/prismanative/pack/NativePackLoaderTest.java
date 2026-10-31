package org.pad7.prismanative.pack;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import org.pad7.prismanative.NativePackSource;
import org.pad7.prismanative.settings.EngineSettings;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.HexFormat;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

import static org.junit.jupiter.api.Assertions.*;

class NativePackLoaderTest {
    private static final String VERTEX_PATH = "shaders/basic/terrain/terrain.vsh";
    private static final String FRAGMENT_PATH = "shaders/basic/terrain/terrain.fsh";
    private static final String SOURCE = "#version 450\nvoid main() {}\n";

    @TempDir Path gameDir;

    @Test void missingConfigurationIsDisabledWithoutCreatingFiles() {
        var result = NativePackLoader.load(gameDir);
        assertTrue(result.pack().isEmpty());
        assertFalse(EngineSettings.load(gameDir).enabled());
        assertFalse(Files.exists(gameDir.resolve("config")));
        assertFalse(Files.exists(gameDir.resolve("shaderpacks")));
    }

    @Test void disabledConfigurationDoesNotLoadSelectedPack() throws Exception {
        writePack("native.zip", entries());
        new EngineSettings(false, "native.zip").save(gameDir);
        assertTrue(NativePackLoader.load(gameDir).pack().isEmpty());
        assertFalse(EngineSettings.load(gameDir).enabled());
    }

    @Test void enabledPairHasImmutableSourcesAndArchiveHash() throws Exception {
        var contents = entries();
        contents.put("shaders/lib/shared.glsl", bytes("float shade() { return 1.0; }\n"));
        Path archive = writePack("native.zip", contents);
        new EngineSettings(true, "native.zip").save(gameDir);
        var result = NativePackLoader.load(gameDir);
        assertTrue(result.loaded(), result.message());
        NativePack pack = result.pack().orElseThrow();
        assertEquals("native.zip", pack.name());
        assertEquals(SOURCE, pack.vertexSource());
        assertEquals(SOURCE, pack.fragmentSource());
        assertEquals("float shade() { return 1.0; }\n", pack.includes().get("shaders/lib/shared.glsl"));
        assertEquals(HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256")
                .digest(Files.readAllBytes(archive))), pack.sha256());
        assertThrows(UnsupportedOperationException.class, () -> pack.stages().put("extra", "text"));
        assertThrows(UnsupportedOperationException.class, () -> pack.includes().clear());
        assertEquals(pack.sha256(), NativePackLoader.load(gameDir).pack().orElseThrow().sha256());
    }

    @Test void candidateLoadDoesNotChangeSelectionOrEnableEngine() throws Exception {
        writePack("first.zip", entries());
        writePack("second.zip", entries());
        EngineSettings settings = new EngineSettings(false, "first.zip");
        settings.save(gameDir);
        byte[] before = Files.readAllBytes(config());
        assertTrue(NativePackLoader.load(gameDir, "second.zip").loaded());
        assertArrayEquals(before, Files.readAllBytes(config()));
        assertEquals(settings, EngineSettings.load(gameDir));
    }

    @Test void invalidFilenamesNeverEscapeShaderpacks() {
        for (String filename : List.of("../escape.zip", "/escape.zip", "folder/pack.zip", "folder\\pack.zip",
                ".hidden.zip", "C:pack.zip", "pack.jar", " native.zip", "native.zip ", "bad\n.zip")) {
            assertTrue(NativePackLoader.load(gameDir, filename).pack().isEmpty(), filename);
        }
        assertTrue(NativePackLoader.load(gameDir, null).pack().isEmpty());
    }

    @Test void packSymlinkIsRejectedEvenWhenTargetIsValid() throws Exception {
        Path archive = writePack("real.zip", entries());
        Path link = archive.resolveSibling("alias.zip");
        Files.createSymbolicLink(link, archive.getFileName());
        var result = NativePackLoader.load(gameDir, "alias.zip");
        assertTrue(result.pack().isEmpty());
        assertTrue(result.message().contains("symbolic link"), result.message());
    }

    @Test void invalidPropertiesUnicodeEscapeFallsBack() throws Exception {
        Files.createDirectories(config().getParent());
        Files.writeString(config(), "enabled=true\npack=broken\\uNOTHEX.zip\n");
        var result = NativePackLoader.load(gameDir);
        assertTrue(result.pack().isEmpty());
        assertTrue(result.message().contains("Configuration rejected"), result.message());
    }

    @Test void oversizedConfigurationFallsBack() throws Exception {
        Files.createDirectories(config().getParent());
        Files.writeString(config(), "enabled=true\n" + "x".repeat(8193));
        assertFalse(EngineSettings.load(gameDir).enabled());
        assertTrue(EngineSettings.read(gameDir).message().contains("8 KiB"));
    }

    @Test void symbolicConfigurationIsNotReadOrOverwritten() throws Exception {
        Path sentinel = gameDir.resolve("outside.properties");
        Files.writeString(sentinel, "enabled=true\npack=native.zip\n");
        byte[] before = Files.readAllBytes(sentinel);
        Files.createDirectories(config().getParent());
        Files.createSymbolicLink(config(), sentinel);
        assertFalse(EngineSettings.load(gameDir).enabled());
        assertThrows(IOException.class, () -> new EngineSettings(false, "").save(gameDir));
        assertArrayEquals(before, Files.readAllBytes(sentinel));
    }

    @Test void settingsRoundTripUnicodeAndLeaveNoTemporaryFile() throws Exception {
        Path worldSentinel = gameDir.resolve("world-sentinel.txt");
        Files.writeString(worldSentinel, "unchanged");
        var selected = new EngineSettings(true, "Färben.zip");
        selected.save(gameDir);
        assertEquals(selected, EngineSettings.load(gameDir));
        new EngineSettings(false, "Färben.zip").save(gameDir);
        assertEquals(new EngineSettings(false, "Färben.zip"), EngineSettings.load(gameDir));
        try (var files = Files.list(config().getParent())) {
            assertEquals(List.of("prismanative.properties"), files.map(path -> path.getFileName().toString()).toList());
        }
        assertEquals("unchanged", Files.readString(worldSentinel));
    }

    @Test void settingsCannotWriteThroughSymbolicConfigDirectory() throws Exception {
        Path outside = Files.createDirectory(gameDir.resolve("external-config"));
        Files.createSymbolicLink(gameDir.resolve("config"), outside);
        assertThrows(IOException.class, () -> new EngineSettings(true, "native.zip").save(gameDir));
        try (var files = Files.list(outside)) { assertEquals(0L, files.count()); }
    }

    @Test void enablingWithoutPackOrSavingUnsafeNameFails() {
        assertThrows(IOException.class, () -> new EngineSettings(true, "").save(gameDir));
        assertThrows(IOException.class, () -> new EngineSettings(false, "../escape.zip").save(gameDir));
        assertFalse(Files.exists(config()));
    }

    @Test void optionalCloudShadersRequireBothStagesAndRemainImmutable() throws Exception {
        String cloudV = "shaders/basic/clouds/clouds.vsh";
        String cloudF = "shaders/basic/clouds/clouds.fsh";
        Map<String, byte[]> incomplete = entries();
        incomplete.put(cloudV, bytes(SOURCE));
        writePack("cloud-incomplete.zip", incomplete);
        var denied = NativePackLoader.load(gameDir, "cloud-incomplete.zip");
        assertFalse(denied.loaded());
        assertTrue(denied.message().contains("must both be present"), denied.message());

        Map<String, byte[]> complete = entries();
        complete.put(cloudV, bytes(SOURCE));
        complete.put(cloudF, bytes(SOURCE));
        writePack("cloud-complete.zip", complete);
        var loaded = NativePackLoader.load(gameDir, "cloud-complete.zip");
        assertTrue(loaded.loaded(), loaded.message());
        NativePack pack = loaded.pack().orElseThrow();
        assertTrue(pack.hasClouds());
        assertEquals(SOURCE, pack.cloudVertexSource());
        assertEquals(SOURCE, pack.cloudFragmentSource());
        assertThrows(UnsupportedOperationException.class, () -> pack.stages().clear());
        assertFalse(NativePackLoader.load(gameDir, "cloud-incomplete.zip").loaded());
    }

    @Test void missingStageAndWrongManifestAreRejected() throws Exception {
        var missing = entries();
        missing.remove(FRAGMENT_PATH);
        writePack("missing.zip", missing);
        assertTrue(NativePackLoader.load(gameDir, "missing.zip").message().contains("Missing native pack entry"));
        var wrong = entries();
        wrong.put("prisma-pack.properties", bytes("format=2\ntarget=universal\n"));
        writePack("wrong.zip", wrong);
        assertFalse(NativePackLoader.load(gameDir, "wrong.zip").loaded());
    }

    @Test void malformedManifestPropertiesAreRecoverable() throws Exception {
        var contents = entries();
        contents.put("prisma-pack.properties", bytes("format=1\ntarget=vulkanmod-terrain\nname=\\uNOTHEX\n"));
        writePack("bad-manifest.zip", contents);
        assertFalse(NativePackLoader.load(gameDir, "bad-manifest.zip").loaded());
    }

    @Test void malformedUtf8InEitherSourceOrIncludeIsRejected() throws Exception {
        for (String invalidPath : List.of(VERTEX_PATH, FRAGMENT_PATH, "shaders/lib/bad.glsl")) {
            var contents = entries();
            byte[] prefix = bytes("#version 450\n");
            byte[] malformed = java.util.Arrays.copyOf(prefix, prefix.length + 2);
            malformed[prefix.length] = (byte) 0xc3;
            malformed[prefix.length + 1] = (byte) 0x28;
            contents.put(invalidPath, malformed);
            writePack("bad-utf8.zip", contents);
            var result = NativePackLoader.load(gameDir, "bad-utf8.zip");
            assertFalse(result.loaded(), invalidPath);
            assertTrue(result.message().contains("UTF-8"), result.message());
        }
    }

    @Test void unsafeArchivePathsAreRejectedWithoutExtraction() throws Exception {
        for (String invalid : List.of("../escape.txt", "/absolute.txt", "shaders\\escape.glsl",
                "shaders/a/../escape.glsl", "shaders//escape.glsl", "C:/escape.glsl")) {
            var contents = entries();
            contents.put(invalid, bytes("unsafe"));
            writePack("unsafe.zip", contents);
            assertFalse(NativePackLoader.load(gameDir, "unsafe.zip").loaded(), invalid);
        }
        assertFalse(Files.exists(gameDir.resolve("escape.txt")));
    }

    @Test void caseAmbiguousEntriesAreRejected() throws Exception {
        var contents = entries();
        contents.put("SHADERS/basic/terrain/terrain.vsh", bytes(SOURCE));
        writePack("ambiguous.zip", contents);
        var result = NativePackLoader.load(gameDir, "ambiguous.zip");
        assertFalse(result.loaded());
        assertTrue(result.message().contains("case-ambiguous"), result.message());
    }

    @Test void exactDuplicateZipEntriesAreRejected() throws Exception {
        var contents = entries();
        contents.put("unused/a.txt", bytes("first"));
        contents.put("unused/b.txt", bytes("second"));
        Path archive = writePack("duplicate.zip", contents);
        byte[] serialized = Files.readAllBytes(archive);
        byte[] oldName = bytes("unused/b.txt");
        byte[] duplicate = bytes("unused/a.txt");
        int replacements = 0;
        for (int offset = 0; offset <= serialized.length - oldName.length; offset++) {
            if (java.util.Arrays.equals(serialized, offset, offset + oldName.length, oldName, 0, oldName.length)) {
                System.arraycopy(duplicate, 0, serialized, offset, duplicate.length);
                replacements++;
            }
        }
        assertEquals(2, replacements, "Replace the local and central filename without changing data/CRC");
        Files.write(archive, serialized);
        var result = NativePackLoader.load(gameDir, "duplicate.zip");
        assertFalse(result.loaded());
        assertTrue(result.message().contains("Duplicate"), result.message());
    }

    @Test void corruptArchiveReturnsRecoverableFailure() throws Exception {
        Path directory = Files.createDirectories(gameDir.resolve("shaderpacks"));
        Files.write(directory.resolve("broken.zip"), new byte[] {0x50, 0x4b, 0x03});
        var result = NativePackLoader.load(gameDir, "broken.zip");
        assertFalse(result.loaded());
        assertTrue(result.message().contains("stock rendering retained"), result.message());
        assertFalse(Files.exists(config()));
    }

    @Test void oversizedStageAndManifestAreRejected() throws Exception {
        var largeStage = entries();
        largeStage.put(VERTEX_PATH, bytes("#version 450\n" + " ".repeat(NativePackLoader.MAX_STAGE_BYTES)));
        writePack("large-stage.zip", largeStage);
        assertFalse(NativePackLoader.load(gameDir, "large-stage.zip").loaded());
        var largeManifest = entries();
        largeManifest.put("prisma-pack.properties", bytes("format=1\ntarget=vulkanmod-terrain\n" + "x".repeat(8193)));
        writePack("large-manifest.zip", largeManifest);
        assertFalse(NativePackLoader.load(gameDir, "large-manifest.zip").loaded());
    }

    @Test void totalIncludeSourceBudgetIsEnforced() throws Exception {
        var contents = entries();
        for (int index = 0; index < 8; index++) {
            contents.put("shaders/lib/source" + index + ".glsl", new byte[NativePackLoader.MAX_STAGE_BYTES]);
        }
        writePack("many-sources.zip", contents);
        var result = NativePackLoader.load(gameDir, "many-sources.zip");
        assertFalse(result.loaded());
        assertTrue(result.message().contains("2 MiB"), result.message());
    }

    @Test void entryCountAndArchiveByteBudgetsAreEnforced() throws Exception {
        var entries = entries();
        for (int index = 0; index < NativePackLoader.MAX_ENTRIES; index++) {
            entries.put("unused/" + index + ".txt", new byte[0]);
        }
        writePack("many-entries.zip", entries);
        assertTrue(NativePackLoader.load(gameDir, "many-entries.zip").message().contains("1024"));
        Files.write(gameDir.resolve("shaderpacks/large.zip"), new byte[NativePackLoader.MAX_ARCHIVE_BYTES + 1]);
        assertTrue(NativePackLoader.load(gameDir, "large.zip").message().contains("8 MiB"));
    }

    @Test void catalogOnlyListsEligibleRegularZipsInDeterministicOrder() throws Exception {
        writePack("z-last.zip", entries());
        writePack("A-first.ZIP", entries());
        Files.writeString(gameDir.resolve("shaderpacks/readme.txt"), "not a pack");
        Files.writeString(gameDir.resolve("shaderpacks/.hidden.zip"), "hidden");
        Files.createDirectory(gameDir.resolve("shaderpacks/directory.zip"));
        Files.createSymbolicLink(gameDir.resolve("shaderpacks/link.zip"), Path.of("z-last.zip"));
        assertEquals(List.of("A-first.ZIP", "z-last.zip"), NativePackLoader.listPacks(gameDir));
    }

    @Test void catalogDoesNotCreateMissingDirectory() {
        assertEquals(List.of(), NativePackLoader.listPacks(gameDir));
        assertFalse(Files.exists(gameDir.resolve("shaderpacks")));
    }

    @Test void versionDirectiveAllowsOnlyLeadingCommentsAndWhitespace() {
        String source = "\n// leading comment\n/* #version 100 is a comment */\n#version 450\nvoid main() {}";
        int end = NativePackLoader.versionDirectiveEnd(source);
        assertTrue(end > 0);
        assertEquals("void main() {}", source.substring(end));
        assertEquals(-1, NativePackLoader.versionDirectiveEnd("float x;\n#version 450\n"));
        assertEquals(-1, NativePackLoader.versionDirectiveEnd("/* unterminated\n#version 450\n"));
        assertEquals(-1, NativePackLoader.versionDirectiveEnd("#versions 450\n"));
    }

    @Test void defineInsertionFollowsActualVersionAndPreservesValues() {
        String original = "\n/* header */\n#version 450\nvoid main() {}";
        String transformed = NativePackSource.injectDefines(original,
                List.of("ENABLED", "NEGATIVE=-1.25", "RAW_VALUE vec2(1.0, 2.0)", "BAD\n#undef ENABLED"));
        assertTrue(transformed.startsWith("\n/* header */\n#version 450\n#define ENABLED\n"), transformed);
        assertTrue(transformed.contains("#define NEGATIVE -1.25\n"), transformed);
        assertTrue(transformed.contains("#define RAW_VALUE vec2(1.0, 2.0)\n"), transformed);
        assertFalse(transformed.contains("#undef"));
        assertEquals(original, NativePackSource.injectDefines(original, List.of()));
    }

    @Test void legacyFacadeCannotInterceptOtherRendererOrStage() {
        assertNull(NativePackSource.getOverride(gameDir, "other://renderer/shaders/basic/", NativePack.VERTEX_STAGE));
        assertNull(NativePackSource.getOverride(gameDir, "jar:file:/vulkan.jar!/assets/vulkanmod/shaders/basic/", "blit/blit.fsh"));
    }

    private Path config() { return gameDir.resolve("config/prismanative.properties"); }

    private static Map<String, byte[]> entries() {
        Map<String, byte[]> contents = new LinkedHashMap<>();
        contents.put("prisma-pack.properties", bytes("format=1\ntarget=vulkanmod-terrain\nname=Original Test Fixture\n"));
        contents.put(VERTEX_PATH, bytes(SOURCE));
        contents.put(FRAGMENT_PATH, bytes(SOURCE));
        return contents;
    }

    private Path writePack(String filename, Map<String, byte[]> entries) throws IOException {
        Path directory = Files.createDirectories(gameDir.resolve("shaderpacks"));
        Path target = directory.resolve(filename);
        try (OutputStream output = Files.newOutputStream(target); ZipOutputStream archive = new ZipOutputStream(output)) {
            for (var entry : entries.entrySet()) {
                ZipEntry zipEntry = new ZipEntry(entry.getKey());
                zipEntry.setTime(0);
                archive.putNextEntry(zipEntry);
                archive.write(entry.getValue());
                archive.closeEntry();
            }
        }
        return target;
    }

    private static byte[] bytes(String source) { return source.getBytes(StandardCharsets.UTF_8); }
}
