package org.pad7.prismanative.backend.vulkanmod;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.LinkedHashMap;
import java.util.Map;

import static org.junit.jupiter.api.Assertions.*;

class VulkanModAbiTest {
    @TempDir Path temporary;

    @Test void acceptsCompleteExactSignatureSetWithoutLoadingClasses() {
        assertNull(VulkanModAbi.verifySignatures(classes(false, false)::get));
    }

    @Test void rejectsChangedTerrainMethodDescriptor() {
        String reason = VulkanModAbi.verifySignatures(classes(true, false)::get);
        assertNotNull(reason);
        assertTrue(reason.contains("getTerrainShader"), reason);
    }

    @Test void rejectsChangedMethodAccess() {
        String reason = VulkanModAbi.verifySignatures(classes(false, true)::get);
        assertNotNull(reason);
        assertTrue(reason.contains("getTerrainShader"), reason);
    }

    @Test void rejectsMissingOrMalformedClass() {
        assertTrue(VulkanModAbi.verifySignatures(name -> null).startsWith("Missing ABI class"));
        assertTrue(VulkanModAbi.verifySignatures(name -> new byte[]{0, 1}).startsWith("Unreadable ABI class"));
    }

    @Test void rejectsUnknownBinaryEvenIfItsVersionMightBeTheSame() throws Exception {
        Path jar = temporary.resolve("same-version.jar");
        Files.writeString(jar, "not the renderer JAR");
        var result = VulkanModAbi.inspect(jar);
        assertFalse(result.supported());
        assertEquals(64, result.artifactHash().length());
        assertTrue(result.reason().contains("Unrecognized"));
    }

    @Test void rejectsDirectoriesAndMissingArtifacts() {
        assertFalse(VulkanModAbi.inspect(temporary).supported());
        assertFalse(VulkanModAbi.inspect(temporary.resolve("missing.jar")).supported());
    }

    @Test void listsOnlyExactReviewedSurfaceRecoveryVariants() {
        assertEquals(4, VulkanModAbi.TRUSTED_JARS.size());
        assertEquals("Official Endiq VulkanMod Android Vul 0.6.8",
                VulkanModAbi.TRUSTED_JARS.get(VulkanModAbi.RELEASE_SHA256));
        assertTrue(VulkanModAbi.TRUSTED_JARS.containsKey(
                "9762ef533da4f795084b29d178ad6ba5d45c3866848787621b43b73766d62738"));
        assertTrue(VulkanModAbi.TRUSTED_JARS.containsKey(
                "297b4eb7d5ed3b6cc10befd09f37380272a883e6d15824da89333d126aa20bb4"));
        assertTrue(VulkanModAbi.TRUSTED_JARS.containsKey(
                "5514c7c23f98874c48f11162f2f9124bd3386bf555017da6d6a7457ffb1ab9f1"));
        assertFalse(VulkanModAbi.TRUSTED_JARS.containsKey(
                "429fff6eb65969c4a30bda97f58f8604472afea904f96c6ff457f8a115edf171"));
    }

    private static Map<String, byte[]> classes(boolean changeDescriptor, boolean changeAccess) {
        Map<String, byte[]> classes = new LinkedHashMap<>();
        VulkanModAbi.requiredSignatures().forEach((name, methods) -> {
            ClassWriter writer = new ClassWriter(0);
            writer.visit(Opcodes.V21, Opcodes.ACC_PUBLIC, name, null, "java/lang/Object", null);
            methods.forEach((signature, requiredAccess) -> {
                int split = signature.indexOf('(');
                String method = signature.substring(0, split);
                String descriptor = signature.substring(split);
                boolean terrain = method.equals("getTerrainShader");
                if (terrain && changeDescriptor) descriptor = "()Lnet/vulkanmod/vulkan/shader/GraphicsPipeline;";
                int access = terrain && changeAccess ? Opcodes.ACC_PRIVATE : requiredAccess;
                writer.visitMethod(access | Opcodes.ACC_NATIVE, method, descriptor, null, null).visitEnd();
            });
            writer.visitEnd();
            classes.put(name, writer.toByteArray());
        });
        return classes;
    }
}
