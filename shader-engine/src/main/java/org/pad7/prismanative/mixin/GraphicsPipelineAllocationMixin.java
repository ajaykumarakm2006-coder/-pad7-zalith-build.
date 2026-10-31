package org.pad7.prismanative.mixin;

import com.mojang.blaze3d.vertex.VertexFormat;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import org.lwjgl.system.MemoryUtil;
import org.lwjgl.vulkan.VkAllocationCallbacks;
import org.lwjgl.vulkan.VkDevice;
import org.lwjgl.vulkan.VkGraphicsPipelineCreateInfo;
import org.lwjgl.vulkan.VkVertexInputAttributeDescription;
import org.lwjgl.vulkan.VkVertexInputBindingDescription;
import org.pad7.prismanative.backend.vulkanmod.PipelineConstructionScope;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.Redirect;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

import java.nio.LongBuffer;

import static org.lwjgl.vulkan.VK10.*;

/** Exception safety applies only to explicitly managed PrismaNative pipelines. */
@Mixin(targets = "net.vulkanmod.vulkan.shader.GraphicsPipeline", remap = false)
public abstract class GraphicsPipelineAllocationMixin {
    // Exact descriptors checked against the certified release using javap/ASM.
    @Inject(method = "getBindingDescription(Lcom/mojang/blaze3d/vertex/VertexFormat;)Lorg/lwjgl/vulkan/VkVertexInputBindingDescription$Buffer;",
            at = @At("RETURN"), remap = false)
    private static void prismaNative$trackBindings(VertexFormat format,
            CallbackInfoReturnable<VkVertexInputBindingDescription.Buffer> callback) {
        var buffer = callback.getReturnValue();
        PipelineConstructionScope.track(buffer, () -> MemoryUtil.memFree(buffer));
    }

    @Inject(method = "getAttributeDescriptions(Lcom/mojang/blaze3d/vertex/VertexFormat;)Lorg/lwjgl/vulkan/VkVertexInputAttributeDescription$Buffer;",
            at = @At("RETURN"), remap = false)
    private static void prismaNative$trackAttributes(VertexFormat format,
            CallbackInfoReturnable<VkVertexInputAttributeDescription.Buffer> callback) {
        var buffer = callback.getReturnValue();
        PipelineConstructionScope.track(buffer, () -> MemoryUtil.memFree(buffer));
    }

    @Redirect(method = "createGraphicsPipeline(Lnet/vulkanmod/vulkan/shader/PipelineState;)J",
            at = @At(value = "INVOKE", target = "Lorg/lwjgl/vulkan/VK10;vkCreateGraphicsPipelines(Lorg/lwjgl/vulkan/VkDevice;JLorg/lwjgl/vulkan/VkGraphicsPipelineCreateInfo$Buffer;Lorg/lwjgl/vulkan/VkAllocationCallbacks;Ljava/nio/LongBuffer;)I"),
            remap = false)
    private int prismaNative$releaseFailedVariant(VkDevice device, long cache,
            VkGraphicsPipelineCreateInfo.Buffer infos, VkAllocationCallbacks callbacks, LongBuffer handles) {
        boolean managed = ((GraphicsPipeline) (Object) this).name.startsWith("PrismaNative/");
        if (managed) {
            for (int i = handles.position(); i < handles.limit(); i++) handles.put(i, VK_NULL_HANDLE);
        }
        int result = vkCreateGraphicsPipelines(device, cache, infos, callbacks, handles);
        if (managed && result != VK_SUCCESS) {
            for (int i = handles.position(); i < handles.limit(); i++) {
                long handle = handles.get(i);
                if (handle != VK_NULL_HANDLE) vkDestroyPipeline(device, handle, callbacks);
                handles.put(i, VK_NULL_HANDLE);
            }
        }
        return result;
    }
}
