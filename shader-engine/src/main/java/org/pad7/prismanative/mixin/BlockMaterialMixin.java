package org.pad7.prismanative.mixin;

import net.minecraft.core.BlockPos;
import net.minecraft.world.level.block.state.BlockState;
import net.vulkanmod.render.vertex.TerrainBuilder;
import net.vulkanmod.render.model.quad.ModelQuadView;
import net.vulkanmod.render.chunk.build.light.data.QuadLightData;
import org.joml.Vector3f;
import org.pad7.prismanative.material.TerrainMaterialBits;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.ModifyArg;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Tag light-emitting block geometry without modifying world/game logic. */
@Mixin(targets = "net.vulkanmod.render.chunk.build.renderer.BlockRenderer", remap = false)
public abstract class BlockMaterialMixin {
    @Unique private int prismaNative$material = TerrainMaterialBits.NONE;

    @Inject(method = "renderBlock(Lnet/minecraft/world/level/block/state/BlockState;Lnet/minecraft/core/BlockPos;Lorg/joml/Vector3f;)V",
            at = @At("HEAD"), remap = false)
    private void prismaNative$setBlockMaterial(BlockState state, BlockPos pos,
                                                Vector3f offset, CallbackInfo callback) {
        prismaNative$material = state.getLightEmission() > 0
                ? TerrainMaterialBits.EMISSIVE : TerrainMaterialBits.NONE;
    }

    @ModifyArg(
            method = "bufferQuad(Lnet/vulkanmod/render/vertex/TerrainBuilder;Lorg/joml/Vector3f;Lnet/vulkanmod/render/model/quad/ModelQuadView;Lnet/vulkanmod/render/chunk/build/light/data/QuadLightData;)V",
            at = @At(value = "INVOKE",
                    target = "Lnet/vulkanmod/render/vertex/TerrainBufferBuilder;vertex(FFFIFFII)V"),
            index = 6, remap = false)
    private int prismaNative$tagBlockLight(int light) {
        return TerrainMaterialBits.encode(light, prismaNative$material);
    }
}
