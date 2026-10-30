package org.pad7.prismanative.mixin;

import net.fabricmc.loader.api.FabricLoader;
import org.pad7.prismanative.NativePackSource;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

import java.util.List;

/**
 * Alters ONLY VulkanMod's external GLSL shader-source result, before VulkanMod
 * compiles SPIR-V. No gameplay/HUD/input/render-target/frame-loop changes.
 */
@Mixin(targets = "net.vulkanmod.render.shader.ShaderLoadUtil", remap = false)
public abstract class ShaderLoadMixin {
    @Inject(
        method = "loadShader(Ljava/lang/String;Ljava/lang/String;Ljava/util/List;)Ljava/lang/String;",
        at = @At("RETURN"),
        cancellable = true,
        remap = false
    )
    private static void prismaNative$overrideShader(
            String path, String shaderName, List<String> defines,
            CallbackInfoReturnable<String> cir
    ) {
        if (cir.getReturnValue() == null) return;
        String replacement = NativePackSource.getOverride(
                FabricLoader.getInstance().getGameDir(), path, shaderName
        );
        if (replacement != null) {
            // The original method injects macros after loading. Maintain semantics.
            if (defines != null && !defines.isEmpty()) {
                replacement = NativePackSource.injectDefines(replacement, defines);
            }
            cir.setReturnValue(replacement);
        }
    }
}
