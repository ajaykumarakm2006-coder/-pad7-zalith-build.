package org.pad7.prismanative.cloud;

import net.fabricmc.loader.api.FabricLoader;
import org.pad7.prismanative.settings.EngineSettings;

/**
 * Enables CPU cloud preprocessing only in explicitly selected M6 profiles.
 * CloudGrid creation happens before a VulkanMod shader pipeline is activated.
 */
public final class CloudGridPatchPolicy {
    public static final String M6_PACK = "PrismaNative-EfficientAtmosphere-M6.zip";
    private CloudGridPatchPolicy() {}

    public static boolean enabled() {
        try {
            EngineSettings settings = EngineSettings.load(FabricLoader.getInstance().getGameDir());
            return settings.enabled() && M6_PACK.equals(settings.pack());
        } catch (RuntimeException | LinkageError e) {
            return false; // Stock cloud geometry on an unknown environment.
        }
    }
}
