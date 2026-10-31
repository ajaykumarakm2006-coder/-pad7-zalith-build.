package org.pad7.prismanative.mixin;

import net.vulkanmod.render.VBO;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import org.pad7.prismanative.engine.EngineRuntime;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Redirect;

/**
 * Switch the cloud shader at the last safe point: right before VBO binding,
 * after CloudRenderer sets its actual rasterization, blending and depth state.
 * Applies to both cloud VBO binds (prepass and color pass).
 */
@Mixin(targets = "net.vulkanmod.render.sky.CloudRenderer", remap = false)
public abstract class CloudRendererMixin {
    @Redirect(method = "renderClouds(FIDDDJF)V",
            at = @At(value = "INVOKE",
                    target = "Lnet/vulkanmod/render/VBO;bind(Lnet/vulkanmod/vulkan/shader/GraphicsPipeline;)V"),
            remap = false)
    private void prismaNative$bindClouds(VBO buffer, GraphicsPipeline stock) {
        buffer.bind(EngineRuntime.chooseClouds(stock));
    }
}
