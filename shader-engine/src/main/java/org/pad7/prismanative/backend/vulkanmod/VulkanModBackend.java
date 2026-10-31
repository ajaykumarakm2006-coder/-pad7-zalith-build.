package org.pad7.prismanative.backend.vulkanmod;

import net.vulkanmod.render.shader.PipelineConfigs;
import net.vulkanmod.render.shader.ShaderLoadUtil;
import net.vulkanmod.vulkan.shader.PipelineConfig;
import com.mojang.blaze3d.vertex.DefaultVertexFormat;
import com.mojang.blaze3d.vertex.VertexFormat;
import net.vulkanmod.render.vertex.CustomVertexFormat;
import net.vulkanmod.vulkan.Renderer;
import net.vulkanmod.vulkan.memory.MemoryManager;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import net.vulkanmod.vulkan.shader.Pipeline;
import net.vulkanmod.vulkan.shader.PipelineState;
import net.vulkanmod.vulkan.shader.SpirvCompiler;
import org.lwjgl.system.MemoryUtil;

import java.nio.ByteBuffer;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.Set;

/** Native terrain + clouds pipelines; uses the renderer's device, resources and command stream. */
public final class VulkanModBackend {
    private static final Set<GraphicsPipeline> LIVE = Collections.newSetFromMap(new IdentityHashMap<>());
    private static final Set<GraphicsPipeline> RETIRED = Collections.newSetFromMap(new IdentityHashMap<>());

    private VulkanModBackend() {}

    /** Call only on the renderer thread, after PipelineManager.init has completed. */
    public static GraphicsPipeline create(String id, byte[] vertex, byte[] fragment) {
        return createPipeline("PrismaNative/terrain/" + id,
                CustomVertexFormat.COMPRESSED_TERRAIN, PipelineConfigs.TERRAIN, vertex, fragment);
    }

    /** Independent cloud draw path, with the stock VulkanMod cloud UBO schema. */
    public static GraphicsPipeline createClouds(String id, byte[] vertex, byte[] fragment) {
        var json = ShaderLoadUtil.getJsonConfig(ShaderLoadUtil.resolveShaderPath("basic/clouds"), "clouds");
        if (json == null) throw new IllegalStateException("VulkanMod's cloud configuration is missing");
        PipelineConfig config = PipelineConfig.fromJson("clouds", json);
        return createPipeline("PrismaNative/clouds/" + id,
                DefaultVertexFormat.POSITION_COLOR, config, vertex, fragment);
    }

    private static GraphicsPipeline createPipeline(String id, VertexFormat format,
                                                   PipelineConfig config, byte[] vertex, byte[] fragment) {
        if (!VulkanModMixinPlugin.isSupported()) throw new IllegalStateException(VulkanModMixinPlugin.reason());
        ByteBuffer vertexBuffer = MemoryUtil.memAlloc(vertex.length);
        ByteBuffer fragmentBuffer = null;
        try {
            fragmentBuffer = MemoryUtil.memAlloc(fragment.length);
            vertexBuffer.put(vertex).flip();
            fragmentBuffer.put(fragment).flip();
            Pipeline.Builder builder = new Pipeline.Builder(format, id);
            builder.applyConfig(config);
            builder.setShaderSpirv(SpirvCompiler.ShaderKind.VERTEX_SHADER, vertexBuffer);
            builder.setShaderSpirv(SpirvCompiler.ShaderKind.FRAGMENT_SHADER, fragmentBuffer);
            try (PipelineConstructionScope scope = PipelineConstructionScope.begin()) {
                try {
                    GraphicsPipeline pipeline = builder.createGraphicsPipeline();
                    for (var buffer : pipeline.getBuffers()) buffer.setUseGlobalBuffer(true);
                    LIVE.add(pipeline);
                    scope.commit();
                    return pipeline;
                } catch (RuntimeException | Error failure) {
                    scope.abort(failure);
                    throw failure;
                }
            }
        } finally {
            MemoryUtil.memFree(vertexBuffer);
            MemoryUtil.memFree(fragmentBuffer);
        }
    }

    /**
     * Realize the exact lazy state variant before a render path captures the
     * pipeline for descriptor/SectionData updates. A failure can still return
     * the stock pipeline before any candidate draw is recorded.
     */
    public static void preflight(GraphicsPipeline pipeline) {
        var renderer = Renderer.getInstance();
        if (renderer.getBoundRenderPass() == null) {
            throw new IllegalStateException("No active VulkanMod terrain render pass");
        }
        pipeline.getHandle(PipelineState.getCurrentPipelineState(renderer.getBoundRenderPass()));
    }

    /**
     * Called after beginFrame's fence wait, from the terrain/frame hook. The
     * current frame slot will not run this operation until its next safe cycle;
     * all preceding uses on the existing graphics queue then complete first.
     */
    public static void retire(GraphicsPipeline pipeline) {
        if (pipeline == null || !LIVE.contains(pipeline) || !RETIRED.add(pipeline)) return;
        MemoryManager.getInstance().addFrameOp(() -> destroyNow(pipeline));
    }

    /** Existing renderer teardown already waited for the device before this call. */
    public static void destroyNow(GraphicsPipeline pipeline) {
        if (pipeline == null || !LIVE.remove(pipeline)) return;
        RETIRED.remove(pipeline);
        pipeline.cleanUp();
    }

    public static void destroyAllNow() {
        for (GraphicsPipeline pipeline : LIVE.toArray(GraphicsPipeline[]::new)) destroyNow(pipeline);
    }

    public static int livePipelineCount() { return LIVE.size(); }
}
