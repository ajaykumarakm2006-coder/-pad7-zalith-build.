package org.pad7.prismanative.backend.vulkanmod;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.MethodNode;

import java.io.IOException;
import java.io.InputStream;
import java.util.Objects;

/**
 * Source-loading ABI gate; never loads/initializes VulkanMod or any native library.
 * A matching method signature is necessary but NOT sufficient to certify Vulkan
 * driver/pipeline compatibility. Unsupported ABIs fail closed.
 */
public final class VulkanModAbi {
    public static final String TARGET = "net.vulkanmod.render.shader.ShaderLoadUtil";
    public static final String RESOURCE = "net/vulkanmod/render/shader/ShaderLoadUtil.class";
    private static final String LOAD_DESC =
            "(Ljava/lang/String;Ljava/lang/String;Ljava/util/List;)Ljava/lang/String;";
    private static final String GET_DESC =
            "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;";
    private static final String DEFINES_DESC =
            "(Ljava/lang/String;Ljava/util/List;)Ljava/lang/String;";

    private VulkanModAbi() {}

    public static boolean compatible(InputStream classBytes) {
        if (classBytes == null) return false;
        try (InputStream input = classBytes) {
            ClassNode node = new ClassNode();
            new ClassReader(input).accept(node,
                    ClassReader.SKIP_CODE | ClassReader.SKIP_DEBUG | ClassReader.SKIP_FRAMES);
            if (!Objects.equals(node.name, TARGET.replace('.', '/'))) return false;
            return hasMethod(node, "loadShader", LOAD_DESC)
                    && hasMethod(node, "getShaderSource", GET_DESC)
                    && hasMethod(node, "injectDefines", DEFINES_DESC);
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }

    private static boolean hasMethod(ClassNode node, String name, String desc) {
        for (MethodNode method : node.methods) {
            if (method.name.equals(name) && method.desc.equals(desc)
                    && (method.access & (Opcodes.ACC_PUBLIC | Opcodes.ACC_STATIC))
                            == (Opcodes.ACC_PUBLIC | Opcodes.ACC_STATIC)) {
                return true;
            }
        }
        return false;
    }

    public static boolean compatible(ClassLoader loader) {
        try (InputStream stream = loader.getResourceAsStream(RESOURCE)) {
            return compatible(stream);
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }
}
