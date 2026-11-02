package org.pad7.prismanative.mixin;

import com.mojang.blaze3d.buffers.GpuBuffer;
import net.minecraft.client.renderer.PostPass;
import java.util.Map;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Accessor;

/** Existing Mojang post uniforms are refreshed without replacing RenderPass. */
@Mixin(PostPass.class)
public interface M7PostPassAccess {
    @Accessor("customUniforms") Map<String, GpuBuffer> prismaNative$getCustomUniforms();
}
