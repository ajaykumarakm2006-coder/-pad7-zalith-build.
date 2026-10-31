package org.pad7.prismanative.mixin;

import net.minecraft.core.BlockPos;
import net.minecraft.world.level.block.state.BlockState;
import net.vulkanmod.render.vertex.TerrainBuilder;
import net.vulkanmod.render.model.quad.ModelQuadView;
import net.vulkanmod.render.chunk.build.light.data.QuadLightData;
import org.joml.Vector3f;
import org.pad7.prismanative.material.TerrainMaterialBits;
import org.pad7.prismanative.shadow.ContactShadowSampler;
import org.pad7.prismanative.engine.EngineRuntime;
import net.vulkanmod.render.chunk.build.frapi.render.AbstractBlockRenderContext;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.ModifyArg;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Tag light-emitting block geometry without modifying world/game logic. */
@Mixin(targets = "net.vulkanmod.render.chunk.build.renderer.BlockRenderer", remap = false)
public abstract class BlockMaterialMixin extends AbstractBlockRenderContext {
    protected BlockMaterialMixin() { super(); }
    @Unique private int prismaNative$shadowVisibility = 15;
    @Unique private int prismaNative$material = TerrainMaterialBits.NONE;

    @Inject(method = "renderBlock",
            at = @At("HEAD"), remap = false)
    private void prismaNative$setBlockMaterial(BlockState state, BlockPos pos,
                                                Vector3f offset, CallbackInfo callback) {
        prismaNative$material = state.getLightEmission() > 0
                ? TerrainMaterialBits.EMISSIVE : TerrainMaterialBits.NONE;
        // Only raycast during opt-in M4 chunk rebuilds; never each frame.
        prismaNative$shadowVisibility = EngineRuntime.contactShadowsEnabled()
                ? ContactShadowSampler.sample(renderRegion, pos) : 15;
    }

    @ModifyArg(
            method = "bufferQuad(Lnet/vulkanmod/render/vertex/TerrainBuilder;Lorg/joml/Vector3f;Lnet/vulkanmod/render/model/quad/ModelQuadView;Lnet/vulkanmod/render/chunk/build/light/data/QuadLightData;)V",
            at = @At(value = "INVOKE",
                    target = "Lnet/vulkanmod/render/vertex/TerrainBufferBuilder;vertex(FFFIFFII)V"),
            index = 6, remap = false)
    private int prismaNative$tagBlockLight(int light) {
        return TerrainMaterialBits.encodeShadow(
                TerrainMaterialBits.encode(light, prismaNative$material),
                prismaNative$shadowVisibility);
    }
}
