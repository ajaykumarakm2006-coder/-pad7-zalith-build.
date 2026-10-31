package org.pad7.prismanative.mixin;

import org.pad7.prismanative.engine.EngineRuntime;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Renderer-owned safe boundaries only; no input, GUI or world-state interception. */
@Mixin(targets = "net.vulkanmod.vulkan.Renderer", remap = false)
public abstract class RendererLifecycleMixin {
    @Inject(method = "beginFrame()V", at = @At("RETURN"), remap = false)
    private void prismaNative$frameBoundary(CallbackInfo callback) {
        EngineRuntime.onFrameBoundary();
    }

    @Inject(method = "endFrame()V", at = @At(value = "INVOKE",
            target = "Lnet/vulkanmod/vulkan/Renderer;submitFrame()V", shift = At.Shift.AFTER), remap = false)
    private void prismaNative$submittedFrame(CallbackInfo callback) {
        EngineRuntime.onFrameComplete();
    }
}
