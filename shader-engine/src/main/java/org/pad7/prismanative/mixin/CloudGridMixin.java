package org.pad7.prismanative.mixin;

import org.pad7.prismanative.cloud.CloudCoveragePreprocessor;
import org.pad7.prismanative.cloud.CloudGridPatchPolicy;
import org.pad7.prismanative.cloud.M7CloudProcessor;
import org.pad7.prismanative.m7.M7Profile;
import org.spongepowered.asm.mixin.Final;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/**
 * Safe constructor RETURN hook: the stock CloudGrid is fully initialized.
 * We change private pixel colors and recompute the existing renderFaces array
 * without modifying final references, Minecraft gameplay or Vulkan resources.
 */
@Mixin(targets="net.vulkanmod.render.sky.CloudRenderer$CloudGrid", remap=false)
public abstract class CloudGridMixin {
    @Shadow @Final private int width;
    @Shadow @Final private int[] pixels;
    @Shadow @Final private byte[] renderFaces;

    @Inject(method="<init>([II)V", at=@At("RETURN"), remap=false)
    private void prismaNative$processCloudAtlas(int[] rawPixels, int gridWidth, CallbackInfo ci) {
        boolean m7 = M7Profile.cloudsEnabled();
        if (!m7 && !CloudGridPatchPolicy.enabled()) return;
        var stats = CloudCoveragePreprocessor.enhance(pixels, width);
        int softened = m7 ? M7CloudProcessor.soften(pixels, width) : 0;
        byte[] optimizedFaces = CloudCoveragePreprocessor.occupancyFaces(pixels, width);
        System.arraycopy(optimizedFaces, 0, renderFaces, 0, optimizedFaces.length);
        System.getLogger("PrismaNativeClouds").log(System.Logger.Level.INFO,
                (m7 ? "M7" : "M6") + " CPU cloud atlas: " + stats.modified() + " colored cells, "
                        + stats.eroded() + " sparse corners removed; edge alpha adjusted " + softened + " cells");
    }
}
