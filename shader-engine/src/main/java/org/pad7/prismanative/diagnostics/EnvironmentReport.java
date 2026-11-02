package org.pad7.prismanative.diagnostics;

import com.google.gson.GsonBuilder;
import com.google.gson.JsonObject;
import org.pad7.prismanative.backend.vulkanmod.VulkanModMixinPlugin;
import org.pad7.prismanative.engine.CpuWorkScheduler;
import org.pad7.prismanative.m7.M7Controller;
import org.pad7.prismanative.post.M6BloomController;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;

/** Safe metadata only; creating a report must not initialize the Vulkan device. */
public final class EnvironmentReport {
    private EnvironmentReport() {}

    public static void write(Path gameDir, String state, String selectedPack, int pipelines) {
        write(gameDir, state, selectedPack, pipelines, 0L);
    }

    public static void write(Path gameDir, String state, String selectedPack, int pipelines,
                             long cloudBindSelections) {
        write(gameDir, state, selectedPack, pipelines, cloudBindSelections,
                new CpuWorkScheduler.Snapshot(0, 0, 0, 0, 0, 0), false);
    }

    public static void write(Path gameDir, String state, String selectedPack, int pipelines,
                             long cloudBindSelections, CpuWorkScheduler.Snapshot workers,
                             boolean bloomSelected) {
        JsonObject report = new JsonObject();
        report.addProperty("schema", 1);
        report.addProperty("engine", "PrismaNative M7 integrated scene/underwater/rays/local lights");
        report.addProperty("minecraftTarget", "1.21.11");
        report.addProperty("java", System.getProperty("java.version", "unknown"));
        report.addProperty("os", System.getProperty("os.name", "unknown"));
        report.addProperty("architecture", System.getProperty("os.arch", "unknown"));
        report.addProperty("backendAbiAccepted", VulkanModMixinPlugin.isSupported());
        report.addProperty("backendSha256", VulkanModMixinPlugin.artifactHash());
        report.addProperty("backendReason", VulkanModMixinPlugin.reason());
        report.addProperty("state", state);
        report.addProperty("selectedPack", selectedPack);
        report.addProperty("livePrismaPipelines", pipelines);
        report.addProperty("cloudVboBindSelections", cloudBindSelections);
        report.addProperty("bloomSelected", bloomSelected);
        report.addProperty("cpuWorkers", workers.workers());
        report.addProperty("cpuQueueDepth", workers.queued());
        report.addProperty("cpuJobsSubmitted", workers.submitted());
        report.addProperty("cpuJobsCompleted", workers.completed());
        report.addProperty("cpuJobsFailed", workers.failed());
        report.addProperty("cpuJobsRejected", workers.rejected());
        report.addProperty("m6BloomQuality", M6BloomController.quality());
        report.addProperty("m6BloomFrames", M6BloomController.frames());
        report.addProperty("m6BloomCpuSubmitMeanMs", M6BloomController.meanSubmitMs());
        report.addProperty("m6BloomCpuSubmitMaxMs", M6BloomController.worstSubmitMs());
        report.addProperty("m6LastFrameIntervalMs", M6BloomController.frameIntervalMs());
        report.addProperty("gpuEffectTimingAvailable", false);
        report.addProperty("m7PostStatus", M7Controller.status());
        report.addProperty("m7PostFrames", M7Controller.frames());
        report.addProperty("m7SceneUniformUploads", M7Controller.updatedUniforms());
        report.addProperty("m7LocalLightScans", M7Controller.localLightScans());
        report.addProperty("m7LocalLightCandidates", M7Controller.localLightCandidates());
        report.addProperty("m7PostCpuSubmitMeanMs", M7Controller.meanSubmitMs());
        report.addProperty("m7PostCpuSubmitMaxMs", M7Controller.worstSubmitMs());
        report.addProperty("gpuRenderingValidation", "not_run_by_this_report");
        Path directory = gameDir.resolve("config/prismanative");
        try {
            if (Files.isSymbolicLink(directory) || Files.isSymbolicLink(directory.getParent())) return;
            Files.createDirectories(directory);
            Path temporary = Files.createTempFile(directory, "environment-", ".tmp");
            try {
                Files.writeString(temporary, new GsonBuilder().setPrettyPrinting().create().toJson(report));
                Files.move(temporary, directory.resolve("environment-report.json"), StandardCopyOption.REPLACE_EXISTING);
            } finally { Files.deleteIfExists(temporary); }
        } catch (IOException | SecurityException error) {
            System.getLogger("PrismaNative").log(System.Logger.Level.WARNING,
                    "Could not save environment report: " + error.getMessage());
        }
    }
}
