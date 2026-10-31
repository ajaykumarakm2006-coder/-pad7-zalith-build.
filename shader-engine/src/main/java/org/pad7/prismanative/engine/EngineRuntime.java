package org.pad7.prismanative.engine;

import net.fabricmc.loader.api.FabricLoader;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import org.pad7.prismanative.backend.vulkanmod.VulkanModBackend;
import org.pad7.prismanative.backend.vulkanmod.VulkanModMixinPlugin;
import org.pad7.prismanative.compiler.IncludeResolver;
import org.pad7.prismanative.compiler.ShadercCompiler;
import org.pad7.prismanative.diagnostics.EnvironmentReport;
import org.pad7.prismanative.pack.NativePackLoader;
import org.pad7.prismanative.settings.EngineSettings;

import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.concurrent.atomic.AtomicReference;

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

    private record Generation(EngineSettings settings, String hash,
                              GraphicsPipeline pipeline, GraphicsPipeline clouds, boolean cached) {}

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
        prepare(settings);
    }

    /** Queue from an ordinary settings button; never allocate GPU objects here. */
    public static void request(EngineSettings selection) {
        if (!VulkanModMixinPlugin.isSupported()) {
            status = VulkanModMixinPlugin.reason();
            return;
        }
        REQUEST.set(selection);
        status = selection.enabled() ? "Queued: " + selection.pack() : "Disable queued";
    }

    /** Renderer.beginFrame RETURN, after its frame-slot fence wait. */
    public static void onFrameBoundary() {
        if (!ready) return;
        EngineSettings requested = REQUEST.getAndSet(null);
        if (requested == null) return;
        if (!requested.enabled()) {
            SESSION.disable();
            contactShadowPackReady = false;
            activePack = "Stock VulkanMod";
            settings = requested;
            saveSettings(requested);
            clearJournal();
            status = "Disabled — stock VulkanMod";
            writeReport();
        } else {
            prepare(requested);
        }
    }

    private static void prepare(EngineSettings requested) {
        var result = NativePackLoader.load(gameDir, requested.pack());
        if (result.pack().isEmpty()) {
            status = result.message();
            writeReport();
            return;
        }
        var pack = result.pack().orElseThrow();
        GraphicsPipeline candidateTerrain = null;
        GraphicsPipeline candidateClouds = null;
        try {
            // A failed compile/driver construction never replaces the active pair.
            journal.begin(requested.pack(), pack.sha256());
            status = "Compiling native terrain" + (pack.hasClouds() ? " + clouds: " : ": ") + pack.name();
            var compiler = new ShadercCompiler();
            var cache = new CompiledProgramCache(gameDir);
            String vertex = IncludeResolver.expand("shaders/basic/terrain/terrain.vsh", pack.vertexSource(),
                    pack.includes(), EngineRuntime::backendInclude);
            String fragment = IncludeResolver.expand("shaders/basic/terrain/terrain.fsh", pack.fragmentSource(),
                    pack.includes(), EngineRuntime::backendInclude);
            var terrain = cache.compile(vertex, fragment, compiler);
            candidateTerrain = VulkanModBackend.create(pack.sha256().substring(0, 12),
                    terrain.vertex(), terrain.fragment());
            boolean cached = terrain.cached();
            if (pack.hasClouds()) {
                String cloudVertex = IncludeResolver.expand("shaders/basic/clouds/clouds.vsh",
                        pack.cloudVertexSource(), pack.includes(), EngineRuntime::backendInclude);
                String cloudFragment = IncludeResolver.expand("shaders/basic/clouds/clouds.fsh",
                        pack.cloudFragmentSource(), pack.includes(), EngineRuntime::backendInclude);
                var cloudProgram = cache.compileClouds(cloudVertex, cloudFragment, compiler);
                candidateClouds = VulkanModBackend.createClouds(pack.sha256().substring(0, 12),
                        cloudProgram.vertex(), cloudProgram.fragment());
                cached &= cloudProgram.cached();
            }
            SESSION.stage(new Generation(requested, pack.sha256(), candidateTerrain, candidateClouds, cached));
            candidateTerrain = null; // Session now owns both pipelines.
            candidateClouds = null;
            submittedFrames = 0;
            status = "Ready; awaiting native terrain draw: " + pack.name()
                    + (pack.hasClouds() ? " (+ cloud pipeline)" : "");
        } catch (IOException | RuntimeException | LinkageError failure) {
            VulkanModBackend.destroyNow(candidateClouds);
            VulkanModBackend.destroyNow(candidateTerrain);
            clearJournal();
            status = "Pack rejected; previous/stock rendering retained: " + concise(failure);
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
            var activeSource = NativePackLoader.load(gameDir, settings.pack());
            contactShadowPackReady = activeSource.pack().isPresent()
                    && activeSource.pack().orElseThrow().includes()
                        .containsKey("shaders/basic/terrain/prisma/contact_shadow.glsl");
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
        if (usedThisFrame && SESSION.active() != null && ++submittedFrames == PROBATION_FRAMES) clearJournal();
        usedThisFrame = false;
    }

    public static void onBackendDestroy() {
        // PipelineManager teardown is reached after the renderer's idle wait.
        SESSION.destroy(EngineRuntime::destroyGeneration);
        VulkanModBackend.destroyAllNow();
        ready = false;
        usedThisFrame = false;
        contactShadowPackReady = false;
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
                ready ? VulkanModBackend.livePipelineCount() : 0, cloudBindSelections);
    }

    private static String concise(Throwable error) {
        String text = error.getMessage();
        if (text == null) return error.getClass().getSimpleName();
        return text.length() > 2000 ? text.substring(0, 2000) : text;
    }

    public static boolean contactShadowsEnabled() { return contactShadowPackReady; }
    public static String status() { return status; }
    public static String activePack() { return activePack; }
    public static EngineSettings configured() { initializeIfNeeded(); return settings; }
}
