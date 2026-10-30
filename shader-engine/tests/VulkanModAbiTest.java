package org.pad7.prismanative.backend.vulkanmod;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.MethodNode;

import java.io.ByteArrayInputStream;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.jar.JarFile;

public final class VulkanModAbiTest {
    public static void main(String[] args) throws Exception {
        if (args.length != 1) throw new IllegalArgumentException("Expected VulkanMod JAR");
        byte[] expected;
        try (JarFile jar = new JarFile(Path.of(args[0]).toFile())) {
            var entry = jar.getJarEntry(VulkanModAbi.RESOURCE);
            if (entry == null) throw new AssertionError("Class not in renderer JAR");
            try (var input = jar.getInputStream(entry)) { expected = input.readAllBytes(); }
        }
        if (!VulkanModAbi.compatible(new ByteArrayInputStream(expected))) {
            throw new AssertionError("Real renderer ABI not accepted");
        }
        System.out.println("PASS audited VulkanMod ShaderLoadUtil ABI");

        ClassNode node = new ClassNode();
        new ClassReader(expected).accept(node, 0);
        MethodNode edited = null;
        for (MethodNode m : node.methods) {
            if (m.name.equals("loadShader") && m.desc.contains("Ljava/util/List;")) {
                edited = m;
                break;
            }
        }
        if (edited == null) throw new AssertionError("No expected method");
        edited.desc = "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;";
        ClassWriter writer = new ClassWriter(0);
        node.accept(writer);
        if (VulkanModAbi.compatible(new ByteArrayInputStream(writer.toByteArray()))) {
            throw new AssertionError("Mutated renderer ABI must be rejected");
        }
        System.out.println("PASS incompatible method descriptor rejected");
        if (VulkanModAbi.compatible(new ByteArrayInputStream(new byte[] {1,2,3,4}))) {
            throw new AssertionError("Corrupt class must be rejected");
        }
        System.out.println("PASS corrupt renderer class rejected");
    }
}
