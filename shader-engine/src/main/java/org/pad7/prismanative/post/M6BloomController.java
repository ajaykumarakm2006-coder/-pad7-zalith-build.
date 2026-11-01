package org.pad7.prismanative.post;

import com.mojang.blaze3d.resource.GraphicsResourceAllocator;
import net.fabricmc.loader.api.FabricLoader;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.LevelTargetBundle;
import net.minecraft.client.renderer.PostChain;
import net.minecraft.resources.Identifier;
import java.io.IOException;

/** M6-only adaptive GPU postchain. M5 renderer remains untouched. */
public final class M6BloomController {
    private static final System.Logger LOG = System.getLogger("PrismaNativeM6");
    private static M6PerformanceSettings settings;
    private static AdaptiveBloomPolicy policy;
    private static BloomActivationGuard guard;
    private static boolean disabled, armed;
    private static long lastFrame, frames, totalSubmitNs, worstSubmitNs;
    private static String quality = "not-started";
    private M6BloomController() {}

    public static void render(Minecraft mc, GraphicsResourceAllocator allocator) {
        if (disabled) return;
        try {
            if (settings == null) {
                var dir = FabricLoader.getInstance().getGameDir();
                settings = M6PerformanceSettings.read(dir);
                policy = new AdaptiveBloomPolicy(settings.targetFrameMs());
            }
            if (settings.bloom() == M6PerformanceSettings.Mode.OFF) {
                quality = "off";
                return;
            }
            if (guard == null) {
                guard = new BloomActivationGuard(FabricLoader.getInstance().getGameDir(), "m6-bloom-activation.pending");
                if (guard.pending()) {
                    disabled = true;
                    LOG.log(System.Logger.Level.WARNING,
                            "M6 bloom disabled after prior interrupted launch");
                    return;
                }
                guard.begin();
                armed = true;
            }
            long now = System.nanoTime();
            AdaptiveBloomPolicy.Quality selected = policy.quality();
            if (settings.bloom() == M6PerformanceSettings.Mode.LITE)
                selected = AdaptiveBloomPolicy.Quality.LITE;
            else if (settings.bloom() == M6PerformanceSettings.Mode.BALANCED)
                selected = AdaptiveBloomPolicy.Quality.BALANCED;
            else if (lastFrame > 0)
                selected = policy.observe(now - lastFrame);
            lastFrame = now;
            String label = selected.name().toLowerCase(java.util.Locale.ROOT);
            if (!quality.equals(label)) {
                quality = label;
                LOG.log(System.Logger.Level.INFO, "M6 bloom " + label
                        + "; heuristic uses frame pacing, not GPU utilization");
            }
            Identifier chain = Identifier.fromNamespaceAndPath("prismanative",
                    selected == AdaptiveBloomPolicy.Quality.LITE
                            ? "mobile_bloom_m6_lite" : "mobile_bloom_m6_balanced");
            PostChain post = mc.getShaderManager().getPostChain(chain, LevelTargetBundle.MAIN_TARGETS);
            if (post == null) throw new IllegalStateException("M6 bloom postchain not loaded: " + chain);
            long start = System.nanoTime();
            post.process(mc.getMainRenderTarget(), allocator);
            long elapsed = System.nanoTime() - start;
            totalSubmitNs += elapsed;
            worstSubmitNs = Math.max(worstSubmitNs, elapsed);
            frames++;
            if (armed && frames >= 120) { guard.complete(); armed = false; }
        } catch (IOException | RuntimeException | LinkageError failure) {
            disabled = true;
            LOG.log(System.Logger.Level.WARNING, "M6 bloom disabled; previous frame retained", failure);
            try { if (armed && guard != null) guard.complete(); }
            catch (IOException ignored) {}
            armed = false;
        }
    }

    public static String quality() { return disabled ? "disabled" : quality; }
    public static long frames() { return frames; }
    public static double meanSubmitMs() {
        return frames == 0 ? 0 : (double) totalSubmitNs / frames / 1_000_000.0;
    }
    public static double worstSubmitMs() { return worstSubmitNs / 1_000_000.0; }
    public static double frameIntervalMs() {
        return policy == null ? 0 : policy.lastFrameMillis();
    }
    public static void shutdown() {
        try { if (armed && guard != null) guard.complete(); }
        catch (IOException ignored) {}
        disabled = armed = false;
        guard = null;
        settings = null;
        policy = null;
        frames = lastFrame = totalSubmitNs = worstSubmitNs = 0;
        quality = "not-started";
    }
}
