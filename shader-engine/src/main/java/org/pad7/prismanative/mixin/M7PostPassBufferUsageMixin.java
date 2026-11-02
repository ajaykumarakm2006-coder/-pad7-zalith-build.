package org.pad7.prismanative.mixin;

import com.mojang.blaze3d.buffers.GpuBuffer;
import net.minecraft.client.renderer.PostPass;
import org.spongepowered.asm.mixin.Final;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.ModifyArg;

/**
 * The stock PostPass custom UBO is immutable (UNIFORM-only). Give only M7
 * postpasses COPY_DST so our CPU scene snapshot can be written through the
 * existing command encoder without allocating a new buffer each frame.
 */
@Mixin(PostPass.class)
public abstract class M7PostPassBufferUsageMixin {
    @Shadow @Final private String name;

    @ModifyArg(method = "<init>",
            at = @At(value = "INVOKE",
                    target = "Lcom/mojang/blaze3d/systems/GpuDevice;createBuffer(Ljava/util/function/Supplier;ILjava/nio/ByteBuffer;)Lcom/mojang/blaze3d/buffers/GpuBuffer;"),
            index = 1, require = 0)
    private int prismaNative$sceneUniformUploadable(int usage) {
        return name.contains("prismanative:m7_") ? usage | GpuBuffer.USAGE_COPY_DST : usage;
    }
}
