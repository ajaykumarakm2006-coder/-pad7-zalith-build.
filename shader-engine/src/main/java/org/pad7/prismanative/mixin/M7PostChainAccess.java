package org.pad7.prismanative.mixin;

import net.minecraft.client.renderer.PostChain;
import net.minecraft.client.renderer.PostPass;
import java.util.List;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Accessor;

/** Read-only access to PostChain's already-built passes. */
@Mixin(PostChain.class)
public interface M7PostChainAccess {
    @Accessor("passes") List<PostPass> prismaNative$getPasses();
}
