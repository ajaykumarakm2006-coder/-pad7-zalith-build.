package org.pad7.prismanative.post;

import com.mojang.blaze3d.resource.GraphicsResourceAllocator;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.LevelTargetBundle;
import net.minecraft.client.renderer.PostChain;
import net.minecraft.resources.Identifier;
import org.pad7.prismanative.engine.EngineRuntime;
import net.fabricmc.loader.api.FabricLoader;
import java.io.IOException;

/**
 * Execute an opt-in low-resolution glow chain after world rendering but before
 * the HUD. All GPU resource allocation/draw commands remain on the render thread,
 * delegated to Minecraft/VulkanMod's existing PostChain and frame graph.
 */
public final class BloomPassController {
    private static final System.Logger LOG = System.getLogger("PrismaNativeBloom");
    private static final Identifier CHAIN = Identifier.fromNamespaceAndPath("prismanative", "mobile_bloom");
    private static boolean failedThisSession;
    private static boolean missingReported;
    private static boolean startupChecked;
    private static boolean armed;
    private static BloomActivationGuard guard;
    private static long completedFrames;

    private BloomPassController() {}

    public static void render(Minecraft minecraft, GraphicsResourceAllocator allocator) {
        if (!EngineRuntime.bloomEnabled() || failedThisSession) return;
        try {
            if (!startupChecked) {
                startupChecked = true;
                guard = new BloomActivationGuard(FabricLoader.getInstance().getGameDir());
                if (guard.pending()) {
                    failedThisSession = true;
                    LOG.log(System.Logger.Level.WARNING,
                            "Previous bloom run was interrupted; disabled until "
                                    + "config/prismanative/bloom-activation.pending is intentionally removed");
                    return;
                }
                guard.begin();
                armed = true;
            }
            PostChain post = minecraft.getShaderManager().getPostChain(
                    CHAIN, LevelTargetBundle.MAIN_TARGETS);
            if (post == null) {
                if (!missingReported) {
                    missingReported = true;
                    LOG.log(System.Logger.Level.WARNING,
                            "Bloom chain unavailable; stock output retained. Check shader resource loading.");
                }
                failedThisSession = true;
                return;
            }
            post.process(minecraft.getMainRenderTarget(), allocator);
            completedFrames++;
            if (completedFrames >= 120 && armed) {
                guard.complete();
                armed = false;
            }
            if (completedFrames == 1) {
                LOG.log(System.Logger.Level.INFO,
                        "PrismaNative M5 bloom postchain executed on render thread (GPU pixels unverified)");
            }
        } catch (IOException | RuntimeException | LinkageError failure) {
            failedThisSession = true;
            if (armed && guard != null) {
                try { guard.complete(); armed = false; }
                catch (IOException ignored) {}
            }
            LOG.log(System.Logger.Level.WARNING,
                    "Bloom disabled after rendering exception; scene remains stock", failure);
        }
    }

    /** Called after VulkanMod's ordinary renderer idle/shutdown path. */
    public static void onRendererShutdown() {
        if (armed && guard != null) {
            try { guard.complete(); }
            catch (IOException ignored) {}
        }
        armed = false;
        guard = null;
        startupChecked = false;
        failedThisSession = false;
        missingReported = false;
        completedFrames = 0L;
    }

    public static boolean disabledForSession() { return failedThisSession; }
    public static long completedFrames() { return completedFrames; }
}
