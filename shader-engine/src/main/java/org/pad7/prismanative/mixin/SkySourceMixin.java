package org.pad7.prismanative.mixin;

import com.mojang.blaze3d.shaders.ShaderSource;
import com.mojang.blaze3d.pipeline.RenderPipeline;
import com.mojang.blaze3d.pipeline.CompiledRenderPipeline;
import com.mojang.blaze3d.shaders.ShaderType;
import net.minecraft.client.renderer.ShaderDefines;
import net.minecraft.resources.Identifier;
import net.fabricmc.loader.api.FabricLoader;
import org.pad7.prismanative.engine.RecoveryJournal;
import org.pad7.prismanative.pack.NativePackLoader;
import org.pad7.prismanative.settings.EngineSettings;
import org.pad7.prismanative.sky.SkyShaderPatcher;
import org.pad7.prismanative.sky.SkyCompileGuard;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

import java.nio.file.Path;
import java.io.IOException;

/**
 * One shader-source hook exclusively for minecraft:core/sky, before VulkanMod
 * compiles that shader to SPIR-V. Not a global shader replacement.
 *
 * Sky shaders are compiled/cached at startup; selecting a pack requires a
 * Minecraft restart to rebuild them. No mid-frame shader-cache invalidation.
 */
@Mixin(targets = "net.vulkanmod.render.engine.VkGpuDevice", remap = false)
public abstract class SkySourceMixin {
    @Unique private static final System.Logger prismaNative$LOGGER = System.getLogger("PrismaNativeSky");
    @Unique private static volatile boolean prismaNative$logged;
    @Unique private static volatile boolean prismaNative$skyAttemptStarted;

    @Inject(method = "getCachedShaderSrc", at = @At("RETURN"),
            cancellable = true, remap = false)
    private void prismaNative$skySource(Identifier resourceLocation, ShaderType shaderType,
                                       ShaderDefines defines, ShaderSource source,
                                       CallbackInfoReturnable<String> result) {
        if (!"core/sky".equals(resourceLocation.getPath()) || result.getReturnValue() == null) return;
        try {
            Path root = FabricLoader.getInstance().getGameDir();
            EngineSettings settings = EngineSettings.load(root);
            if (!settings.enabled() || new RecoveryJournal(root).pending()) return;
            SkyCompileGuard guard = new SkyCompileGuard(root);
            // If the previous boot crashed before sky compilation completed,
            // preserve stock sky this launch, with no automatic retry loop.
            if (!prismaNative$skyAttemptStarted && guard.pending()) return;
            var loaded = NativePackLoader.load(root, settings.pack());
            if (loaded.pack().isEmpty()) return;
            String atmosphere = loaded.pack().orElseThrow().includes().get(SkyShaderPatcher.PACK_INCLUDE);
            if (atmosphere == null) return;
            if (!prismaNative$skyAttemptStarted) {
                guard.begin();
                prismaNative$skyAttemptStarted = true;
            }
            String patched = switch (shaderType) {
                case VERTEX -> SkyShaderPatcher.vertex(result.getReturnValue());
                case FRAGMENT -> SkyShaderPatcher.fragment(result.getReturnValue(), atmosphere);
            };
            result.setReturnValue(patched);
            if (!prismaNative$logged) {
                prismaNative$logged = true;
                prismaNative$LOGGER.log(System.Logger.Level.INFO,
                        "PrismaNative M4 sky source installed at VulkanMod compilation. "
                                + "Sky remains cached until shader reload/restart; GPU pixels unverified.");
            }
        } catch (IOException | RuntimeException failure) {
            // If a vertex stage was already patched, leave the guard marker.
            // On next launch both sky stages then fall back to stock.
            prismaNative$LOGGER.log(System.Logger.Level.WARNING,
                    "PrismaNative sky effect rejected; stock shader source retained", failure);
        }
    }

    /** Successful VulkanMod precompilation of the existing sky pipeline. */
    @Inject(method = "precompilePipeline", at = @At("RETURN"), remap = false)
    private void prismaNative$precompiledSky(RenderPipeline pipeline, ShaderSource source,
            CallbackInfoReturnable<CompiledRenderPipeline> result) {
        prismaNative$finishSkyCompilation(pipeline);
    }

    /** Also support a lazily compiled sky path outside ShaderManager.apply. */
    @Inject(method = "compilePipeline(Lcom/mojang/blaze3d/pipeline/RenderPipeline;)V",
            at = @At("RETURN"), remap = false)
    private void prismaNative$compiledSky(RenderPipeline pipeline, CallbackInfo result) {
        prismaNative$finishSkyCompilation(pipeline);
    }

    @Unique private static void prismaNative$finishSkyCompilation(RenderPipeline pipeline) {
        if (!prismaNative$skyAttemptStarted
                || !"pipeline/sky".equals(pipeline.getLocation().getPath())) return;
        try {
            new SkyCompileGuard(FabricLoader.getInstance().getGameDir()).complete();
            prismaNative$skyAttemptStarted = false;
        } catch (IOException failure) {
            prismaNative$LOGGER.log(System.Logger.Level.WARNING,
                    "Sky recovery marker could not be cleared", failure);
        }
    }
}
