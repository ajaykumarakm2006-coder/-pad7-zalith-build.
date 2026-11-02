package org.pad7.prismanative.mixin;

import com.mojang.blaze3d.resource.CrossFrameResourcePool;
import net.minecraft.client.DeltaTracker;
import net.minecraft.client.Minecraft;
import net.minecraft.client.Camera;
import net.minecraft.client.renderer.GameRenderer;
import org.pad7.prismanative.post.BloomPassController;
import org.pad7.prismanative.post.M6BloomController;
import org.pad7.prismanative.cloud.CloudGridPatchPolicy;
import org.pad7.prismanative.engine.EngineRuntime;
import org.pad7.prismanative.m7.M7Controller;
import org.pad7.prismanative.m7.M7Options;
import org.spongepowered.asm.mixin.Final;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** World-only: the GUI and touchscreen overlay remain completely untouched. */
@Mixin(GameRenderer.class)
public abstract class BloomGameRendererMixin {
    @Shadow @Final private Minecraft minecraft;
    @Shadow @Final private CrossFrameResourcePool resourcePool;
    @Shadow private float getFov(Camera camera, float partialTick, boolean changingFov) {
        throw new AssertionError("Mixin shadow");
    }

    @Inject(method = "render", at = @At(value = "INVOKE",
            target = "Lnet/minecraft/client/renderer/LevelRenderer;doEntityOutline()V",
            shift = At.Shift.AFTER), require = 0)
    private void prismaNative$postBloom(DeltaTracker deltaTracker, boolean renderLevel,
                                        CallbackInfo callback) {
        if (!EngineRuntime.bloomEnabled()) return;
        if (M7Options.PACK.equals(EngineRuntime.activePack())) {
            float partialTick = deltaTracker.getGameTimeDeltaPartialTick(false);
            M7Controller.render(minecraft, resourcePool, partialTick,
                    getFov(minecraft.gameRenderer.getMainCamera(), partialTick, true));
        }
        else if (CloudGridPatchPolicy.M6_PACK.equals(EngineRuntime.activePack()))
            M6BloomController.render(minecraft, resourcePool);
        else
            BloomPassController.render(minecraft, resourcePool);
    }
}
