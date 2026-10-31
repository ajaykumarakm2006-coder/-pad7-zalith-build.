package org.pad7.prismanative.mixin;

import org.lwjgl.system.MemoryStack;
import org.lwjgl.system.MemoryUtil;
import org.pad7.prismanative.backend.vulkanmod.PipelineConstructionScope;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.Redirect;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

import java.nio.Buffer;
import java.nio.LongBuffer;

@Mixin(targets = "net.vulkanmod.vulkan.shader.DescriptorSets", remap = false)
public abstract class DescriptorSetsConstructionMixin {
    @Inject(method = "createDescriptorPool(Lorg/lwjgl/system/MemoryStack;)V", at = @At("HEAD"), remap = false)
    private void prismaNative$capturePartialDescriptors(MemoryStack stack, CallbackInfo callback) {
        PipelineConstructionScope.captureDescriptorSets(this);
    }

    @Redirect(method = "createDescriptorSets(Lorg/lwjgl/system/MemoryStack;)V", at = @At(value = "INVOKE",
            target = "Lorg/lwjgl/system/MemoryUtil;memAllocLong(I)Ljava/nio/LongBuffer;"), remap = false)
    private LongBuffer prismaNative$trackTemporaryLayoutBuffer(int capacity) {
        LongBuffer buffer = MemoryUtil.memAllocLong(capacity);
        PipelineConstructionScope.track(buffer, () -> MemoryUtil.memFree(buffer));
        return buffer;
    }

    @Redirect(method = "createDescriptorSets(Lorg/lwjgl/system/MemoryStack;)V", at = @At(value = "INVOKE",
            target = "Lorg/lwjgl/system/MemoryUtil;memFree(Ljava/nio/Buffer;)V"), remap = false)
    private void prismaNative$releaseTemporaryLayoutBuffer(Buffer buffer) {
        PipelineConstructionScope.releaseTemporary(buffer);
    }
}
