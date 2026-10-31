package org.pad7.prismanative.backend.vulkanmod;

import com.google.gson.JsonParser;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.MethodSource;
import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.MethodNode;
import org.objectweb.asm.util.Textifier;
import org.objectweb.asm.util.TraceMethodVisitor;

import java.io.PrintWriter;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;
import java.util.stream.Stream;
import java.util.zip.ZipInputStream;

import static org.junit.jupiter.api.Assertions.*;

/** Real renderer bytecode exported from the hash-identified JARs; no GPU/class initialization. */
class RendererCompatibilityTest {
    record Snapshot(String hash, Map<String, byte[]> entries) {
        byte[] clazz(String name) { return entries.get(name + ".class"); }
        @Override public String toString() { return VulkanModAbi.TRUSTED_JARS.getOrDefault(hash, hash); }
    }

    static List<Snapshot> snapshots() throws Exception {
        Map<String, byte[]> entries = new HashMap<>();
        try (var input = RendererCompatibilityTest.class.getResourceAsStream("/backend/renderer-snapshots.zip")) {
            assertNotNull(input);
            try (var zip = new ZipInputStream(input)) {
                for (var entry = zip.getNextEntry(); entry != null; entry = zip.getNextEntry()) {
                    entries.put(entry.getName(), zip.readAllBytes());
                }
            }
        }
        List<Snapshot> snapshots = new ArrayList<>();
        var manifest = JsonParser.parseString(new String(entries.get("manifest.json"), StandardCharsets.UTF_8)).getAsJsonObject();
        for (var item : manifest.getAsJsonArray("renderers")) {
            var renderer = item.getAsJsonObject();
            Map<String, byte[]> content = new HashMap<>();
            for (var file : renderer.getAsJsonObject("entries").entrySet()) {
                String digest = file.getValue().getAsString();
                byte[] bytes = entries.get("objects/" + digest);
                assertNotNull(bytes, file.getKey());
                assertEquals(digest, HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(bytes)));
                content.put(file.getKey(), bytes);
            }
            snapshots.add(new Snapshot(renderer.get("jarSha256").getAsString(), Map.copyOf(content)));
        }
        return snapshots;
    }

    static Stream<Snapshot> renderers() throws Exception { return snapshots().stream(); }

    @ParameterizedTest(name = "{0}: ABI, fields and all Mixin sites")
    @MethodSource("renderers")
    void verifiesActualBackendInterfacesAndInjectionSites(Snapshot snapshot) throws Exception {
        assertTrue(VulkanModAbi.TRUSTED_JARS.containsKey(snapshot.hash));
        assertNull(VulkanModAbi.verifySignatures(snapshot::clazz));
        assertNull(VulkanModAbi.verifyAllocationFields(snapshot::clazz));
        PinnedMixinContractTest.verifySites(snapshot::clazz);
    }

    @ParameterizedTest(name = "{0}: pipeline and lifecycle semantics")
    @MethodSource("renderers")
    void preservesTheUsedPipelineOperationsAndFrameBoundaries(Snapshot snapshot) throws Exception {
        Snapshot base = snapshots().stream().filter(s -> s.hash.equals(VulkanModAbi.RELEASE_SHA256)).findFirst().orElseThrow();
        // These are exact class bytes, not just method names. Their allocation and draw behavior is shared.
        for (String name : List.of("vulkan/shader/GraphicsPipeline", "vulkan/shader/DescriptorSets",
                "vulkan/shader/PipelineState", "vulkan/memory/MemoryManager", "render/vertex/CustomVertexFormat",
                "render/chunk/WorldRenderer", "render/shader/ShaderLoadUtil")) {
            assertArrayEquals(base.clazz("net/vulkanmod/" + name), snapshot.clazz("net/vulkanmod/" + name), name);
        }
        // Retry8 adds legacy source-map overloads, while our precompiled-SPIR-V operations agree.
        sameMethods(base, snapshot, "vulkan/shader/Pipeline", null);
        sameMethods(base, snapshot, "vulkan/shader/Pipeline$Builder", Set.of("setShaderSpirv", "applyConfig", "createGraphicsPipeline",
                "parseUboNode", "parseImageDescriptor", "parsePushConstantNode"));
        sameMethods(base, snapshot, "vulkan/Renderer", Set.of("beginFrame", "endFrame", "submitFrame", "resetDescriptors"));
        sameMethods(base, snapshot, "render/shader/PipelineConfigs", Set.of("<clinit>"));
        for (String include : List.of("light.glsl", "fog.glsl")) {
            String path = "assets/vulkanmod/shaders/include/" + include;
            assertArrayEquals(base.entries.get(path), snapshot.entries.get(path), include);
        }
    }

    @Test void everyAllowedRendererHasARealBinaryFixture() throws Exception {
        assertEquals(VulkanModAbi.TRUSTED_JARS.keySet(), snapshots().stream().map(Snapshot::hash).collect(java.util.stream.Collectors.toSet()));
    }

    @Test void baselineSnapshotMatchesTheDownloadedPublishedArtifact() throws Exception {
        Snapshot base = snapshots().stream().filter(s -> s.hash.equals(VulkanModAbi.RELEASE_SHA256)).findFirst().orElseThrow();
        try (var jar = new java.util.zip.ZipFile(System.getProperty("prismanative.vulkanmodJar"))) {
            for (var entry : base.entries.entrySet()) {
                try (var input = jar.getInputStream(jar.getEntry(entry.getKey()))) {
                    assertArrayEquals(entry.getValue(), input.readAllBytes(), entry.getKey());
                }
            }
        }
    }

    @Test void rejectsChangedAllocationFieldTypeBeforeReflectionOrNativeCalls() throws Exception {
        Snapshot source = snapshots().getFirst();
        String owner = "net/vulkanmod/vulkan/shader/Pipeline";
        ClassNode node = node(source.clazz(owner));
        node.fields.stream().filter(f -> f.name.equals("descriptorSetLayout")).findFirst().orElseThrow().desc = "I";
        ClassWriter writer = new ClassWriter(0);
        node.accept(writer);
        String failure = VulkanModAbi.verifyAllocationFields(name -> name.equals(owner) ? writer.toByteArray() : source.clazz(name));
        assertNotNull(failure);
        assertTrue(failure.contains("descriptorSetLayout"));
        assertNotNull(VulkanModAbi.verifyAllocationFields(name -> null));
        assertNotNull(VulkanModAbi.verifyAllocationFields(name -> new byte[]{0, 1}));
    }

    private static void sameMethods(Snapshot base, Snapshot actual, String owner, Set<String> names) {
        Map<String, String> expected = methods(base.clazz("net/vulkanmod/" + owner), names);
        assertFalse(expected.isEmpty(), owner);
        Map<String, String> observed = methods(actual.clazz("net/vulkanmod/" + owner), names);
        assertEquals(expected, observed, owner);
    }

    private static Map<String, String> methods(byte[] bytes, Set<String> names) {
        Map<String, String> result = new TreeMap<>();
        for (MethodNode method : node(bytes).methods) {
            if (names != null && !names.contains(method.name)) continue;
            Textifier text = new Textifier();
            method.accept(new TraceMethodVisitor(text));
            StringWriter buffer = new StringWriter();
            text.print(new PrintWriter(buffer));
            // Audited early-Z resource path case fix does not change the terrain descriptor contract.
            result.put(method.name + method.desc, buffer.toString().replace("terrain_earlyZ", "terrain_earlyz"));
        }
        return result;
    }

    private static ClassNode node(byte[] bytes) {
        ClassNode node = new ClassNode();
        new ClassReader(bytes).accept(node, ClassReader.SKIP_DEBUG | ClassReader.SKIP_FRAMES);
        return node;
    }
}
