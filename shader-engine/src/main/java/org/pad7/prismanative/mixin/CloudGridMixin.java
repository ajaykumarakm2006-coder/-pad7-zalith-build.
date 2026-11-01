package org.pad7.prismanative.mixin;

import net.vulkanmod.render.sky.CloudRenderer;
import org.pad7.prismanative.cloud.CloudCoveragePreprocessor;
import org.pad7.prismanative.cloud.CloudGridPatchPolicy;
import org.spongepowered.asm.mixin.Final;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/**
 * Optional M6 CPU cell shading and boundary-only cloud walls. Existing cloud
 * PNG, gameplay, weather, Minecraft cloud VBO/draw order remain unchanged.
 * Shadow names are VulkanMod's original CloudGrid fields/methods.
 */
@Mixin(targets="net.vulkanmod.render.sky.CloudRenderer$CloudGrid", remap=false)
public abstract class CloudGridMixin {
    @Shadow @Final private int width;
    @Shadow @Final private int[] pixels;

    @Inject(method="<init>([II)V",at=@At("HEAD"),remap=false)
    private void prismaNative$processCloudAtlas(int[] pixels, int width, CallbackInfo callback) {
        if (!CloudGridPatchPolicy.enabled()) return;
        CloudCoveragePreprocessor.Stats stats = CloudCoveragePreprocessor.enhance(pixels, width);
        System.getLogger("PrismaNativeClouds").log(System.Logger.Level.INFO,
                "M6 CPU cloud atlas: " + stats.cells() + " cells, "
                        + stats.modified() + " colored, " + stats.eroded() + " small corners eroded");
    }

    @Inject(method="computeRenderFaces()[B", at=@At("RETURN"),
            cancellable=true, remap=false, require=0)
    private void prismaNative$deduplicateWalls(CallbackInfoReturnable<byte[]> callback) {
        if (CloudGridPatchPolicy.enabled())
            callback.setReturnValue(CloudCoveragePreprocessor.occupancyFaces(pixels, width));
    }
}
