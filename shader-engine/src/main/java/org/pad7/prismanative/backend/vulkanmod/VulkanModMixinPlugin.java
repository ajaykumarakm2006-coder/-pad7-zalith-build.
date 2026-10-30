package org.pad7.prismanative.backend.vulkanmod;

import org.objectweb.asm.tree.ClassNode;
import org.spongepowered.asm.mixin.extensibility.IMixinConfigPlugin;
import org.spongepowered.asm.mixin.extensibility.IMixinInfo;

import java.util.List;
import java.util.Set;

/**
 * Skips the experimental renderer hook when class bytes do not match the
 * audited signature. The stock VulkanMod renderer is left unchanged.
 */
public final class VulkanModMixinPlugin implements IMixinConfigPlugin {
    private static final System.Logger LOG = System.getLogger("PrismaNativeABI");

    @Override
    public void onLoad(String mixinPackage) {}

    @Override
    public String getRefMapperConfig() { return null; }

    @Override
    public boolean shouldApplyMixin(String targetClassName, String mixinClassName) {
        if (!mixinClassName.endsWith(".ShaderLoadMixin")) return false;
        if (!VulkanModAbi.TARGET.equals(targetClassName)) return false;

        ClassLoader context = Thread.currentThread().getContextClassLoader();
        ClassLoader own = VulkanModMixinPlugin.class.getClassLoader();
        boolean valid = (context != null && VulkanModAbi.compatible(context))
                || (own != null && own != context && VulkanModAbi.compatible(own));
        if (!valid) {
            LOG.log(System.Logger.Level.WARNING,
                    "PrismaNative shader hook DISABLED: unknown VulkanMod ShaderLoadUtil ABI; stock shaders retained");
        } else {
            LOG.log(System.Logger.Level.INFO,
                    "PrismaNative shader hook ABI accepted; Vulkan GPU behavior still unverified");
        }
        return valid;
    }

    @Override
    public void acceptTargets(Set<String> myTargets, Set<String> otherTargets) {}

    @Override
    public List<String> getMixins() { return null; }

    @Override
    public void preApply(String targetClassName, ClassNode targetClass,
                         String mixinClassName, IMixinInfo mixinInfo) {}

    @Override
    public void postApply(String targetClassName, ClassNode targetClass,
                          String mixinClassName, IMixinInfo mixinInfo) {}
}
