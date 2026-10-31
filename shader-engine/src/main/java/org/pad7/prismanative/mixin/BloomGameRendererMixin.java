package org.pad7.prismanative.mixin;

import com.mojang.blaze3d.resource.CrossFrameResourcePool;
import net.minecraft.client.DeltaTracker;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;
import org.pad7.prismanative.post.BloomPassController;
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

    @Inject(method = "render", at = @At(value = "INVOKE",
            target = "Lnet/minecraft/client/renderer/LevelRenderer;doEntityOutline()V",
            shift = At.Shift.AFTER), require = 0)
    private void prismaNative$postBloom(DeltaTracker deltaTracker, boolean renderLevel,
                                        CallbackInfo callback) {
        BloomPassController.render(minecraft, resourcePool);
    }
}
