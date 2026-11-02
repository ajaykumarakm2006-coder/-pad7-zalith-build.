package org.pad7.prismanative.engine;

import net.fabricmc.loader.api.FabricLoader;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import org.pad7.prismanative.backend.vulkanmod.VulkanModBackend;
import org.pad7.prismanative.backend.vulkanmod.VulkanModMixinPlugin;
import org.pad7.prismanative.diagnostics.EnvironmentReport;
import org.pad7.prismanative.pack.NativePackLoader;
import org.pad7.prismanative.post.BloomPassController;
import org.pad7.prismanative.post.M6BloomController;
import org.pad7.prismanative.m7.M7Controller;
import org.pad7.prismanative.m7.M7Options;
import org.pad7.prismanative.m7.M7Profile;
import org.pad7.prismanative.settings.EngineSettings;

import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.concurrent.atomic.AtomicReference;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.CompletionException;

/**
 * Native terrain + cloud sessions. All Vulkan work runs in verified renderer hooks;
 * screens only enqueue requests. Stock shader loading is never intercepted.
 */
public final class EngineRuntime {
    private static final System.Logger LOG = System.getLogger("PrismaNative");
    private static final int PROBATION_FRAMES = 120;
    private static final AtomicReference<EngineSettings> REQUEST = new AtomicReference<>();
    private static final EngineSession<Generation> SESSION = new EngineSession<>(
            EngineRuntime::retireGeneration,
            EngineRuntime::destroyGeneration);
    private static Path gameDir;
    private static RecoveryJournal journal;
    private static EngineSettings settings;
    private static boolean ready;
    private static boolean usedThisFrame;
    private static int submittedFrames;
    private static volatile String status = "Waiting for VulkanMod";
    private static volatile String activePack = "Stock VulkanMod";
    private static volatile long cloudBindSelections;
    private static boolean firstCloudBindReported;
    private static volatile boolean contactShadowPackReady;
    private static volatile boolean bloomPackReady;
    private static CpuWorkScheduler cpuWorkers;
    private record PendingPreparation(EngineSettings selection,
                                      CompletableFuture<ShaderPackPreparer.Prepared> future) {}
    private static volatile PendingPreparation preparation;

    private record Generation(EngineSettings settings, String hash,
                              GraphicsPipeline pipeline, GraphicsPipeline clouds,
                              boolean cached, boolean contactShadow, boolean bloom) {}

    private static void retireGeneration(Generation generation) {
        VulkanModBackend.retire(generation.pipeline());
        VulkanModBackend.retire(generation.clouds());
    }

    private static void destroyGeneration(Generation generation) {
        VulkanModBackend.destroyNow(generation.pipeline());
        VulkanModBackend.destroyNow(generation.clouds());
    }

    private EngineRuntime() {}

    public static void initialize(Path directory) {
        if (gameDir != null) return;
        gameDir = directory;
        journal = new RecoveryJournal(directory);
        settings = EngineSettings.load(directory);
        if (!VulkanModMixinPlugin.isSupported()) status = VulkanModMixinPlugin.reason();
        else if (!settings.enabled()) status = "Disabled — stock VulkanMod";
        writeReport();
    }

    private static void initializeIfNeeded() {
        if (gameDir == null) initialize(FabricLoader.getInstance().getGameDir());
    }

    /** PipelineManager.init RETURN: the untouched stock shaders already exist. */
    public static void onBackendReady() {
        initializeIfNeeded();
        ready = true;
        if (!settings.enabled()) return;
        if (journal.pending()) {
            status = "Safe mode: interrupted activation. Select a pack to retry; stock retained.";
            writeReport();
            return;
        }
        request(settings);
    }

    /**
     * Queue all shaderc/GLSL/cache work in bounded CPU worker threads. It is
     * safe to use the async compiler here because it never creates Vulkan GPU
     * objects or accesses live world data.
     */
    private static synchronized void schedule(EngineSettings selection) {
        if (!selection.enabled()) return;
        PendingPreparation current = preparation;
        if (current != null && current.selection().equals(selection)) return;
        if (current != null) current.future().cancel(false);
        if (cpuWorkers == null) cpuWorkers = CpuWorkScheduler.forDevice();
        CpuWorkScheduler workers = cpuWorkers;
        // Source ZIP parsing is one job, but terrain and clouds are independently
        // compiled by separate bounded workers once the immutable sources exist.
        CompletableFuture<ShaderPackPreparer.Sources> sources = workers.submit(
                () -> ShaderPackPreparer.loadSources(gameDir, selection.pack(), EngineRuntime::backendInclude));
        CompletableFuture<CompiledProgramCache.Program> terrain = sources.thenCompose(src ->
                workers.submit(() -> ShaderPackPreparer.compileTerrain(gameDir, src)));
        CompletableFuture<CompiledProgramCache.Program> clouds = sources.thenCompose(src ->
                src.cloudVertex() == null
                        ? CompletableFuture.completedFuture(null)
                        : workers.submit(() -> ShaderPackPreparer.compileClouds(gameDir, src)));
        CompletableFuture<ShaderPackPreparer.Prepared> future = terrain.thenCombine(clouds,
                (t, c) -> ShaderPackPreparer.combine(sources.join(), t, c));
        preparation = new PendingPreparation(selection, future);
    }

    /** Queue from an ordinary settings button; never allocate GPU objects here. */
    public static void request(EngineSettings selection) {
        if (!VulkanModMixinPlugin.isSupported()) {
            status = VulkanModMixinPlugin.reason();
            return;
        }
        REQUEST.set(selection);
        if (selection.enabled()) schedule(selection);
        status = selection.enabled() ? "CPU workers preparing: " + selection.pack() : "Disable queued";
    }

    /** Renderer.beginFrame RETURN, after its frame-slot fence wait. */
    public static void onFrameBoundary() {
        if (!ready) return;
        EngineSettings requested = REQUEST.get();
        if (requested == null) return;
        if (!requested.enabled()) {
            if (!REQUEST.compareAndSet(requested, null)) return;
            PendingPreparation current = preparation;
            if (current != null) current.future().cancel(false);
            preparation = null;
            SESSION.disable();
            contactShadowPackReady = false;
            bloomPackReady = false;
            activePack = "Stock VulkanMod";
            settings = requested;
            saveSettings(requested);
            clearJournal();
            status = "Disabled — stock VulkanMod";
            writeReport();
            return;
        }
        PendingPreparation current = preparation;
        if (current == null || !current.selection().equals(requested)) {
            schedule(requested);
            return;
        }
        if (!current.future().isDone()) return; // Never stall the render thread.
        if (!REQUEST.compareAndSet(requested, null)) return;
        preparation = null;
        try {
            ShaderPackPreparer.Prepared prepared = current.future().join();
            prepare(requested, prepared);
        } catch (CompletionException | java.util.concurrent.CancellationException failure) {
            status = "CPU shader preparation rejected; stock/previous kept: " + concise(failure);
            LOG.log(System.Logger.Level.WARNING, status, failure);
            writeReport();
        }
    }

    /** Renderer thread only: create/recreate GPU pipelines from validated SPIR-V. */
    private static void prepare(EngineSettings requested, ShaderPackPreparer.Prepared prepared) {
        var pack = prepared.pack();
        GraphicsPipeline candidateTerrain = null;
        GraphicsPipeline candidateClouds = null;
        try {
            journal.begin(requested.pack(), pack.sha256());
            status = "Building GPU terrain" + (pack.hasClouds() ? " + clouds: " : ": ") + pack.name();
            candidateTerrain = VulkanModBackend.create(pack.sha256().substring(0, 12),
                    prepared.terrain().vertex(), prepared.terrain().fragment());
            if (prepared.clouds() != null) {
                candidateClouds = VulkanModBackend.createClouds(pack.sha256().substring(0, 12),
                        prepared.clouds().vertex(), prepared.clouds().fragment());
            }
            boolean contact = pack.includes().containsKey(
                    "shaders/basic/terrain/prisma/contact_shadow.glsl");
            boolean bloom = pack.includes().containsKey(
                    "shaders/basic/terrain/prisma/bloom_marker.glsl");
            SESSION.stage(new Generation(requested, pack.sha256(), candidateTerrain, candidateClouds,
                    prepared.cached(), contact, bloom));
            candidateTerrain = null;
            candidateClouds = null;
            submittedFrames = 0;
            status = "Prepared by CPU worker; awaiting GPU terrain draw: " + pack.name();
        } catch (IOException | RuntimeException | LinkageError failure) {
            VulkanModBackend.destroyNow(candidateClouds);
            VulkanModBackend.destroyNow(candidateTerrain);
            clearJournal();
            status = "GPU pack rejected; previous/stock retained: " + concise(failure);
            LOG.log(System.Logger.Level.WARNING, status, failure);
        }
        writeReport();
    }

    /** Called before WorldRenderer binds the selected pipeline's SectionData. */
    public static GraphicsPipeline chooseTerrain(GraphicsPipeline stock) {
        if (!ready || (SESSION.active() == null && SESSION.pending() == null)) return stock;
        Generation previous = SESSION.active();
        Generation selected = SESSION.select(null,
                generation -> VulkanModBackend.preflight(generation.pipeline()), failure -> {
                    clearJournal();
                    status = "Pipeline rejected before draw: " + concise(failure);
                    LOG.log(System.Logger.Level.WARNING, status, failure);
                });
        if (selected == null) {
            activePack = "Stock VulkanMod";
            return stock;
        }
        usedThisFrame = true;
        if (selected != previous) {
            firstCloudBindReported = false;
            cloudBindSelections = 0;
            settings = selected.settings();
            contactShadowPackReady = selected.contactShadow();
            bloomPackReady = selected.bloom();
            activePack = settings.pack();
            saveSettings(settings);
            status = "Active native terrain" + (selected.clouds() != null ? " + clouds: " : ": ")
                    + activePack + (selected.cached() ? " (SPIR-V cache)" : "");
            LOG.log(System.Logger.Level.INFO, status);
            writeReport();
        }
        return selected.pipeline();
    }

    /**
     * Called immediately before the VulkanMod CloudRenderer VBO.bind operation,
     * after its blend/depth/cull state has been configured. The stock cloud
     * pipeline is always returned on failure or for terrain-only packs.
     */
    public static GraphicsPipeline chooseClouds(GraphicsPipeline stock) {
        if (!ready) return stock;
        Generation active = SESSION.active();
        if (active == null || active.clouds() == null) return stock;
        if (M7Options.PACK.equals(active.settings().pack()) && !M7Profile.cloudsEnabled())
            return stock;
        try {
            VulkanModBackend.preflight(active.clouds());
            cloudBindSelections++;
            if (!firstCloudBindReported) {
                firstCloudBindReported = true;
                status = "Native cloud shader selected at cloud VBO bind: " + activePack
                        + " (image correctness still unverified)";
                LOG.log(System.Logger.Level.INFO, status);
                writeReport();
            }
            usedThisFrame = true;
            return active.clouds();
        } catch (RuntimeException | LinkageError failure) {
            SESSION.disable();
            contactShadowPackReady = false;
            bloomPackReady = false;
            activePack = "Stock VulkanMod";
            status = "Cloud pipeline rejected; disabled native pack: " + concise(failure);
            clearJournal();
            LOG.log(System.Logger.Level.WARNING, status, failure);
            writeReport();
            return stock;
        }
    }

    /** Submitted frames are a recovery probation, not proof of image correctness. */
    public static void onFrameComplete() {
        boolean advanced = usedThisFrame && SESSION.active() != null;
        if (advanced && ++submittedFrames == PROBATION_FRAMES) clearJournal();
        usedThisFrame = false;
        if (advanced && submittedFrames % 600 == 0) writeReport();
    }

    public static void onBackendDestroy() {
        // PipelineManager teardown is reached after the renderer's idle wait.
        SESSION.destroy(EngineRuntime::destroyGeneration);
        VulkanModBackend.destroyAllNow();
        BloomPassController.onRendererShutdown();
        M6BloomController.shutdown();
        M7Controller.shutdown();
        ready = false;
        usedThisFrame = false;
        contactShadowPackReady = false;
        bloomPackReady = false;
        PendingPreparation inFlight = preparation;
        if (inFlight != null) inFlight.future().cancel(false);
        preparation = null;
        CpuWorkScheduler oldWorkers = cpuWorkers;
        cpuWorkers = null;
        if (oldWorkers != null) oldWorkers.close();
        REQUEST.set(null);
        cloudBindSelections = 0;
        firstCloudBindReported = false;
        activePack = "Stock VulkanMod";
    }

    private static String backendInclude(String name) {
        if (!name.equals("light.glsl") && !name.equals("fog.glsl")) return null;
        String path = "/assets/vulkanmod/shaders/include/" + name;
        try (InputStream input = EngineRuntime.class.getResourceAsStream(path)) {
            if (input == null) return null;
            byte[] bytes = input.readNBytes(256 * 1024 + 1);
            if (bytes.length > 256 * 1024) throw new IllegalArgumentException("Backend include too large: " + name);
            return new String(bytes, StandardCharsets.UTF_8);
        } catch (IOException error) {
            throw new IllegalArgumentException("Backend include unavailable: " + name, error);
        }
    }

    private static void saveSettings(EngineSettings selected) {
        try { selected.save(gameDir); }
        catch (IOException | SecurityException error) {
            LOG.log(System.Logger.Level.WARNING, "Active selection could not be saved: " + concise(error));
        }
    }

    private static void clearJournal() {
        try { if (journal != null) journal.clear(); }
        catch (IOException | SecurityException error) {
            LOG.log(System.Logger.Level.WARNING, "Recovery marker could not be cleared: " + concise(error));
        }
    }

    private static void writeReport() {
        if (gameDir != null) EnvironmentReport.write(gameDir, status, activePack,
                ready ? VulkanModBackend.livePipelineCount() : 0,
                cloudBindSelections, workerStats(), bloomEnabled());
    }

    private static String concise(Throwable error) {
        String text = error.getMessage();
        if (text == null) return error.getClass().getSimpleName();
        return text.length() > 2000 ? text.substring(0, 2000) : text;
    }

    public static boolean contactShadowsEnabled() { return contactShadowPackReady; }
    public static boolean bloomEnabled() { return bloomPackReady && ready; }
    public static CpuWorkScheduler.Snapshot workerStats() {
        CpuWorkScheduler workerPool = cpuWorkers;
        return workerPool == null ? new CpuWorkScheduler.Snapshot(0, 0, 0, 0, 0, 0)
                : workerPool.snapshot();
    }
    public static String status() { return status; }
    public static String activePack() { return activePack; }
    public static EngineSettings configured() { initializeIfNeeded(); return settings; }
}
