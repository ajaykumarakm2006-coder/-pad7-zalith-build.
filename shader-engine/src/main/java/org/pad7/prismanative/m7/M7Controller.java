package org.pad7.prismanative.m7;

import com.mojang.blaze3d.resource.GraphicsResourceAllocator;
import net.fabricmc.loader.api.FabricLoader;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.LevelTargetBundle;
import net.minecraft.client.renderer.PostChain;
import net.minecraft.resources.Identifier;
import org.pad7.prismanative.post.AdaptiveBloomPolicy;
import org.pad7.prismanative.post.BloomActivationGuard;
import java.io.IOException;
import org.pad7.prismanative.mixin.M7PostChainAccess;

/**
 * One integrated M7 GPU post pipeline. The separate M6 pipeline and M5
 * rollback are retained. All GPU calls are made on GameRenderer's thread.
 *
 * M7 effects share one depth-aware composite rather than independent full-screen
 * overlays. The two resource variants are quality tiers in the same mod.
 */
public final class M7Controller {
    private static final System.Logger LOG = System.getLogger("PrismaNativeM7");
    private static final M7WorldSampler WORLD = new M7WorldSampler();
    private static boolean failed, armed;
    private static M7Options options;
    private static AdaptiveBloomPolicy policy;
    private static BloomActivationGuard guard;
    private static long lastNanos, frames, cpuSubmittedNanos, cpuWorstNanos;
    private static String quality = "not-started";
    private static int refreshedUniforms;

    private M7Controller() {}

    public static void render(Minecraft mc, GraphicsResourceAllocator allocator,
                              float partialTick, float fov) {
        if (failed || mc.level == null) return;
        try {
            if (options == null) {
                options = M7Options.load(FabricLoader.getInstance().getGameDir());
                policy = new AdaptiveBloomPolicy(16.67);
            }
            if (guard == null) {
                guard = new BloomActivationGuard(FabricLoader.getInstance().getGameDir(),
                        "m7-activation.pending");
                if (guard.pending()) {
                    failed = true;
                    LOG.log(System.Logger.Level.WARNING,
                            "Previous M7 post processing was interrupted; reverting to stock"
                                    + " until m7-activation.pending is intentionally cleared");
                    return;
                }
                guard.begin();
                armed = true;
            }
            long now = System.nanoTime();
            AdaptiveBloomPolicy.Quality tier = lastNanos > 0
                    ? policy.observe(now - lastNanos) : policy.quality();
            lastNanos = now;
            String selected = tier == AdaptiveBloomPolicy.Quality.LITE
                    ? "m7_integrated_lite" : "m7_integrated_balanced";
            if (!selected.equals(quality)) {
                quality = selected;
                LOG.log(System.Logger.Level.INFO, "M7 integrated quality: " + quality);
            }
            PostChain chain = mc.getShaderManager().getPostChain(
                    Identifier.fromNamespaceAndPath("prismanative", selected),
                    LevelTargetBundle.MAIN_TARGETS);
            if (chain == null)
                throw new IllegalStateException("Missing M7 post chain: " + selected);
            var frame = WORLD.capture(mc, options, partialTick, fov);
            var passes = ((M7PostChainAccess)chain).prismaNative$getPasses();
            int uploads = M7PostUniformUpdater.update(passes, frame, options);
            if (uploads < 2)
                throw new IllegalStateException("M7 dynamic scene parameters not connected");
            refreshedUniforms += uploads;
            long begin = System.nanoTime();
            chain.process(mc.getMainRenderTarget(), allocator);
            long elapsed = System.nanoTime() - begin;
            cpuSubmittedNanos += elapsed;
            cpuWorstNanos = Math.max(cpuWorstNanos, elapsed);
            frames++;
            if (armed && frames >= 120) {
                guard.complete();
                armed = false;
            }
            if (frames == 1)
                LOG.log(System.Logger.Level.INFO,
                        "M7 single integrated post chain submitted; Android GPU pixels unverified");
        } catch (IOException | RuntimeException | LinkageError failure) {
            failed = true;
            LOG.log(System.Logger.Level.WARNING,
                    "M7 post disabled after exception; preserving existing world image", failure);
            try { if (armed && guard != null) guard.complete(); }
            catch (IOException ignored) {}
            armed = false;
        }
    }

    public static String status() { return failed ? "disabled" : quality; }
    public static long frames() { return frames; }
    public static long localLightScans() { return WORLD.scans(); }
    public static int localLightCandidates() { return WORLD.lastCandidates(); }
    public static int updatedUniforms() { return refreshedUniforms; }
    public static double meanSubmitMs() {
        return frames == 0 ? 0 : (double) cpuSubmittedNanos / frames / 1_000_000.0;
    }
    public static double worstSubmitMs() { return cpuWorstNanos / 1_000_000.0; }

    public static void shutdown() {
        try { if (armed && guard != null) guard.complete(); }
        catch (IOException ignored) {}
        failed = armed = false;
        options = null;
        policy = null;
        guard = null;
        frames = lastNanos = cpuSubmittedNanos = cpuWorstNanos = 0;
        quality = "not-started";
        refreshedUniforms = 0;
        WORLD.reset();
    }
}
