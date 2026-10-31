package org.pad7.prismanative.mixin;

import net.fabricmc.fabric.api.client.render.fluid.v1.FluidRenderHandler;
import net.minecraft.core.BlockPos;
import net.minecraft.tags.FluidTags;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.material.FluidState;
import net.vulkanmod.render.vertex.TerrainBufferBuilder;
import org.pad7.prismanative.material.TerrainMaterialBits;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.ModifyArg;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Native water/lava ID from the fluid builder; glass stays untagged. */
@Mixin(targets = "net.vulkanmod.render.chunk.build.renderer.FluidRenderer", remap = false)
public abstract class FluidMaterialMixin {
    @Unique private int prismaNative$material = TerrainMaterialBits.NONE;

    @Inject(method = "render(Lnet/fabricmc/fabric/api/client/render/fluid/v1/FluidRenderHandler;Lnet/minecraft/world/level/block/state/BlockState;Lnet/minecraft/world/level/material/FluidState;Lnet/minecraft/core/BlockPos;Lnet/vulkanmod/render/vertex/TerrainBufferBuilder;)V",
            at = @At("HEAD"), remap = false)
    private void prismaNative$setFluidMaterial(FluidRenderHandler handler, BlockState block,
                                               FluidState fluid, BlockPos position,
                                               TerrainBufferBuilder builder, CallbackInfo callback) {
        prismaNative$material = fluid.is(FluidTags.WATER) ? TerrainMaterialBits.WATER
                : fluid.is(FluidTags.LAVA) ? TerrainMaterialBits.LAVA
                : TerrainMaterialBits.NONE;
    }

    @ModifyArg(
            method = "putQuad(Lnet/vulkanmod/render/model/quad/ModelQuad;Lnet/vulkanmod/render/vertex/TerrainBufferBuilder;FFFZ)V",
            at = @At(value = "INVOKE",
                    target = "Lnet/vulkanmod/render/vertex/TerrainBufferBuilder;vertex(FFFIFFII)V"),
            index = 6, remap = false)
    private int prismaNative$tagFluidLight(int light) {
        return TerrainMaterialBits.encode(light, prismaNative$material);
    }
}
