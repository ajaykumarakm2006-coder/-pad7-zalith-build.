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
        assertTrue(result.reason().contains("Uncertified"));
    }

    @Test void rejectsDirectoriesAndMissingArtifacts() {
        assertFalse(VulkanModAbi.inspect(temporary).supported());
        assertFalse(VulkanModAbi.inspect(temporary.resolve("missing.jar")).supported());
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
