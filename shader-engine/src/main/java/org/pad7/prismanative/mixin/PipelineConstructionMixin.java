package org.pad7.prismanative.mixin;

import net.vulkanmod.vulkan.shader.Pipeline;
import org.pad7.prismanative.backend.vulkanmod.PipelineConstructionScope;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

@Mixin(targets = "net.vulkanmod.vulkan.shader.Pipeline", remap = false)
public abstract class PipelineConstructionMixin {
    @Inject(method = "createDescriptorSetLayout()V", at = @At("HEAD"), remap = false)
    private void prismaNative$capturePartialCandidate(CallbackInfo callback) {
        PipelineConstructionScope.capturePipeline((Pipeline) (Object) this);
    }
}
