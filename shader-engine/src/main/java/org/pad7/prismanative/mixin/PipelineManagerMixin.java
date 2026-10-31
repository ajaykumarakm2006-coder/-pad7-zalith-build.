package org.pad7.prismanative.mixin;

import net.vulkanmod.render.vertex.TerrainRenderType;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import org.pad7.prismanative.engine.EngineRuntime;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/** Leaves stock creation intact; a validated candidate is selected only for terrain. */
@Mixin(targets = "net.vulkanmod.render.shader.PipelineManager", remap = false)
public abstract class PipelineManagerMixin {
    @Inject(method = "init()V", at = @At("RETURN"), remap = false)
    private static void prismaNative$backendReady(CallbackInfo callback) {
        EngineRuntime.onBackendReady();
    }

    @Inject(method = "getTerrainShader(Lnet/vulkanmod/render/vertex/TerrainRenderType;)Lnet/vulkanmod/vulkan/shader/GraphicsPipeline;",
            at = @At("RETURN"), cancellable = true, remap = false)
    private static void prismaNative$selectTerrain(TerrainRenderType type,
                                                   CallbackInfoReturnable<GraphicsPipeline> callback) {
        GraphicsPipeline stock = callback.getReturnValue();
        callback.setReturnValue(EngineRuntime.chooseTerrain(stock));
    }

    @Inject(method = "destroyPipelines()V", at = @At("HEAD"), remap = false)
    private static void prismaNative$backendDestroy(CallbackInfo callback) {
        EngineRuntime.onBackendDestroy();
    }
}
