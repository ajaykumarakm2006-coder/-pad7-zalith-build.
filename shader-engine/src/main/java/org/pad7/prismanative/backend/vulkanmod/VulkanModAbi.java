package org.pad7.prismanative.backend.vulkanmod;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassVisitor;
import org.objectweb.asm.MethodVisitor;
import org.objectweb.asm.Opcodes;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.HexFormat;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Function;
import java.util.zip.ZipFile;

/**
 * Certification of the renderer binary, before loading any VulkanMod classes.
 * A shared version string is intentionally insufficient: local recovery builds
 * have changed these internals without changing the major renderer version.
 */
public final class VulkanModAbi {
    public static final String RELEASE_SHA256 =
            "36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977";
    /**
     * Exact, audited Android VulkanMod binaries only. Surface recovery variants
     * preserve the shader pipeline ABI but alter swapchain/early-Z behavior.
     * A method-signature audit still runs on every accepted binary. No fallback
     * to unrecognized hashes is permitted.
     */
    public static final Map<String, String> TRUSTED_JARS = Map.of(
            RELEASE_SHA256,
                    "Official Endiq VulkanMod Android Vul 0.6.8",
            "9762ef533da4f795084b29d178ad6ba5d45c3866848787621b43b73766d62738",
                    "Pad7 SurfaceRecovery Fixed2 (experimental)",
            "297b4eb7d5ed3b6cc10befd09f37380272a883e6d15824da89333d126aa20bb4",
                    "Pad7 before-Beryl SurfaceRecovery (experimental)",
            "5514c7c23f98874c48f11162f2f9124bd3386bf555017da6d6a7457ffb1ab9f1",
                    "Pad7 local SurfaceRecoveryFix (experimental)"
    );

    private static final int MAX_CLASS_BYTES = 4 * 1024 * 1024;
    private static final Map<String, Map<String, Integer>> REQUIRED = requiredMethods();

    public record Result(boolean supported, String artifactHash, String reason) {}

    private VulkanModAbi() {}

    public static Result inspect(Path artifact) {
        String hash = "unavailable";
        try {
            if (!Files.isRegularFile(artifact)) {
                return new Result(false, hash, "VulkanMod must be the certified JAR, not a development directory");
            }
            try (InputStream input = Files.newInputStream(artifact)) {
                MessageDigest digest = MessageDigest.getInstance("SHA-256");
                input.transferTo(new java.io.OutputStream() {
                    @Override public void write(int value) { digest.update((byte) value); }
                    @Override public void write(byte[] bytes, int offset, int length) {
                        digest.update(bytes, offset, length);
                    }
                });
                hash = HexFormat.of().formatHex(digest.digest());
            }
            String trustedName = TRUSTED_JARS.get(hash);
            if (trustedName == null) {
                return new Result(false, hash,
                        "Unrecognized VulkanMod binary; shader hooks disabled. Exact approved JAR required.");
            }
            try (ZipFile zip = new ZipFile(artifact.toFile())) {
                String failure = verifySignatures(name -> {
                    try {
                        var entry = zip.getEntry(name + ".class");
                        if (entry == null || entry.getSize() > MAX_CLASS_BYTES) return null;
                        try (InputStream input = zip.getInputStream(entry)) {
                            byte[] bytes = input.readNBytes(MAX_CLASS_BYTES + 1);
                            return bytes.length > MAX_CLASS_BYTES ? null : bytes;
                        }
                    } catch (IOException error) {
                        return null;
                    }
                });
                return failure == null
                        ? new Result(true, hash,
                                trustedName + "; expected Java ABI confirmed (GPU behavior requires live testing)")
                        : new Result(false, hash, failure);
            }
        } catch (IOException | NoSuchAlgorithmException | RuntimeException error) {
            return new Result(false, hash, "Cannot inspect VulkanMod ABI: " + error.getMessage());
        }
    }

    /** Returns null on agreement; public for a build-time bytecode gate. */
    public static String verifySignatures(Function<String, byte[]> classes) {
        for (var requiredClass : REQUIRED.entrySet()) {
            byte[] bytes = classes.apply(requiredClass.getKey());
            if (bytes == null) return "Missing ABI class: " + requiredClass.getKey();
            Map<String, Integer> observed = new LinkedHashMap<>();
            try {
                new ClassReader(bytes).accept(new ClassVisitor(Opcodes.ASM9) {
                    @Override public MethodVisitor visitMethod(int access, String name, String descriptor,
                                                               String signature, String[] exceptions) {
                        observed.put(name + descriptor, access);
                        return null;
                    }
                }, ClassReader.SKIP_CODE | ClassReader.SKIP_DEBUG | ClassReader.SKIP_FRAMES);
            } catch (RuntimeException error) {
                return "Unreadable ABI class: " + requiredClass.getKey();
            }
            for (var method : requiredClass.getValue().entrySet()) {
                Integer access = observed.get(method.getKey());
                if (access == null || (access & method.getValue()) != method.getValue()) {
                    return "VulkanMod ABI mismatch: " + requiredClass.getKey() + "." + method.getKey();
                }
            }
        }
        return null;
    }

    public static Map<String, Map<String, Integer>> requiredSignatures() { return REQUIRED; }

    private static Map<String, Map<String, Integer>> requiredMethods() {
        int pub = Opcodes.ACC_PUBLIC, stat = Opcodes.ACC_PUBLIC | Opcodes.ACC_STATIC;
        Map<String, Map<String, Integer>> classes = new LinkedHashMap<>();
        classes.put("net/vulkanmod/render/shader/PipelineManager", Map.of(
                "init()V", stat,
                "destroyPipelines()V", stat,
                "getTerrainShader(Lnet/vulkanmod/render/vertex/TerrainRenderType;)Lnet/vulkanmod/vulkan/shader/GraphicsPipeline;", stat));
        classes.put("net/vulkanmod/render/sky/CloudRenderer", Map.of(
                "renderClouds(FIDDDJF)V", pub));
        classes.put("net/vulkanmod/render/VBO", Map.of(
                "bind(Lnet/vulkanmod/vulkan/shader/GraphicsPipeline;)V", pub));
        // Verify every new material-tagging Mixin destination before allowing
        // a renderer binary. Exact signatures, not version strings.
        classes.put("net/vulkanmod/render/chunk/build/renderer/FluidRenderer", Map.of(
                "renderLiquid(Lnet/minecraft/class_2680;Lnet/minecraft/class_3610;Lnet/minecraft/class_2338;)V", pub,
                "putQuad(Lnet/vulkanmod/render/model/quad/ModelQuad;Lnet/vulkanmod/render/vertex/TerrainBufferBuilder;FFFZ)V", Opcodes.ACC_PRIVATE));
        classes.put("net/vulkanmod/render/chunk/build/renderer/BlockRenderer", Map.of(
                "renderBlock(Lnet/minecraft/class_2680;Lnet/minecraft/class_2338;Lorg/joml/Vector3f;)V", pub,
                "bufferQuad(Lnet/vulkanmod/render/vertex/TerrainBuilder;Lorg/joml/Vector3f;Lnet/vulkanmod/render/model/quad/ModelQuadView;Lnet/vulkanmod/render/chunk/build/light/data/QuadLightData;)V", pub));
        classes.put("net/vulkanmod/render/vertex/TerrainBufferBuilder", Map.of(
                "vertex(FFFIFFII)V", pub));
        // Native sky-disc shader-source hook on the actual VulkanMod compiler.
        classes.put("net/vulkanmod/render/engine/VkGpuDevice", Map.of(
                "getCachedShaderSrc(Lnet/minecraft/class_2960;Lcom/mojang/blaze3d/shaders/ShaderType;Lnet/minecraft/class_10149;Lnet/minecraft/class_12289;)Ljava/lang/String;",
                Opcodes.ACC_PROTECTED,
                "compilePipeline(Lcom/mojang/blaze3d/pipeline/RenderPipeline;)V", pub,
                "precompilePipeline(Lcom/mojang/blaze3d/pipeline/RenderPipeline;Lnet/minecraft/class_12289;)Lcom/mojang/blaze3d/pipeline/CompiledRenderPipeline;", pub));
        classes.put("net/vulkanmod/render/shader/ShaderLoadUtil", Map.of(
                "loadShader(Ljava/lang/String;Ljava/lang/String;Ljava/util/List;)Ljava/lang/String;", stat));
        classes.put("net/vulkanmod/vulkan/shader/Pipeline$Builder", Map.of(
                "setShaderSpirv(Lnet/vulkanmod/vulkan/shader/SpirvCompiler$ShaderKind;Ljava/nio/ByteBuffer;)V", pub,
                "applyConfig(Lnet/vulkanmod/vulkan/shader/PipelineConfig;)Lnet/vulkanmod/vulkan/shader/Pipeline$Builder;", pub,
                "createGraphicsPipeline()Lnet/vulkanmod/vulkan/shader/GraphicsPipeline;", pub));
        classes.put("net/vulkanmod/vulkan/shader/GraphicsPipeline", Map.of(
                "getHandle(Lnet/vulkanmod/vulkan/shader/PipelineState;)J", pub,
                "cleanUp()V", pub,
                "createGraphicsPipeline(Lnet/vulkanmod/vulkan/shader/PipelineState;)J", Opcodes.ACC_PRIVATE,
                "getBindingDescription(Lcom/mojang/blaze3d/vertex/VertexFormat;)Lorg/lwjgl/vulkan/VkVertexInputBindingDescription$Buffer;", Opcodes.ACC_PRIVATE | Opcodes.ACC_STATIC,
                "getAttributeDescriptions(Lcom/mojang/blaze3d/vertex/VertexFormat;)Lorg/lwjgl/vulkan/VkVertexInputAttributeDescription$Buffer;", Opcodes.ACC_PRIVATE | Opcodes.ACC_STATIC));
        classes.put("net/vulkanmod/vulkan/shader/Pipeline", Map.of(
                "createDescriptorSetLayout()V", Opcodes.ACC_PROTECTED));
        classes.put("net/vulkanmod/vulkan/shader/DescriptorSets", Map.of(
                "createDescriptorPool(Lorg/lwjgl/system/MemoryStack;)V", Opcodes.ACC_PRIVATE,
                "createDescriptorSets(Lorg/lwjgl/system/MemoryStack;)V", Opcodes.ACC_PRIVATE));
        classes.put("net/vulkanmod/vulkan/Renderer", Map.of(
                "beginFrame()V", pub,
                "endFrame()V", pub,
                "getBoundRenderPass()Lnet/vulkanmod/vulkan/framebuffer/RenderPass;", pub,
                "getFramesNum()I", stat));
        classes.put("net/vulkanmod/vulkan/memory/MemoryManager", Map.of(
                "addFrameOp(Ljava/lang/Runnable;)V", pub));
        return java.util.Collections.unmodifiableMap(classes);
    }
}
