package org.pad7.prismanative.backend.vulkanmod;

import net.fabricmc.loader.api.FabricLoader;
import org.objectweb.asm.tree.ClassNode;
import org.spongepowered.asm.mixin.extensibility.IMixinConfigPlugin;
import org.spongepowered.asm.mixin.extensibility.IMixinInfo;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Set;

/** Optional compatibility gate; never initializes a VulkanMod or Minecraft class. */
public final class VulkanModMixinPlugin implements IMixinConfigPlugin {
    private static volatile VulkanModAbi.Result result =
            new VulkanModAbi.Result(false, "unavailable", "VulkanMod ABI has not been inspected");

    @Override public void onLoad(String mixinPackage) {
        try {
            var container = FabricLoader.getInstance().getModContainer("vulkanmod");
            if (container.isEmpty()) {
                result = new VulkanModAbi.Result(false, "unavailable", "VulkanMod is not installed");
                return;
            }
            List<Path> paths = container.get().getOrigin().getPaths();
            Path artifact = paths.stream().filter(Files::isRegularFile).findFirst().orElse(null);
            result = artifact == null
                    ? new VulkanModAbi.Result(false, "unavailable", "No certifiable VulkanMod JAR origin")
                    : VulkanModAbi.inspect(artifact);
        } catch (RuntimeException error) {
            result = new VulkanModAbi.Result(false, "unavailable", "VulkanMod inspection failed: " + error.getMessage());
        }
        System.getLogger("PrismaNative").log(result.supported()
                ? System.Logger.Level.INFO : System.Logger.Level.WARNING, result.reason());
    }

    public static boolean isSupported() { return result.supported(); }
    public static String reason() { return result.reason(); }
    public static String artifactHash() { return result.artifactHash(); }

    @Override public boolean shouldApplyMixin(String targetClassName, String mixinClassName) {
        return result.supported();
    }
    @Override public String getRefMapperConfig() { return null; }
    @Override public void acceptTargets(Set<String> myTargets, Set<String> otherTargets) {}
    @Override public List<String> getMixins() { return null; }
    @Override public void preApply(String targetClassName, ClassNode targetClass,
                                   String mixinClassName, IMixinInfo mixinInfo) {}
    @Override public void postApply(String targetClassName, ClassNode targetClass,
                                    String mixinClassName, IMixinInfo mixinInfo) {}
}
