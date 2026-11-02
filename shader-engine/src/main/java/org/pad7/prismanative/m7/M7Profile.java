package org.pad7.prismanative.m7;

import net.fabricmc.loader.api.FabricLoader;
import org.pad7.prismanative.settings.EngineSettings;

/**
 * Immutable per-launch pack selection used in chunk/atlas builder hooks.
 * Switching to M7 requires a restart so data already built with old material
 * IDs is reconstructed; this never forces a chunk or gameplay update.
 */
public final class M7Profile {
    private static volatile Boolean selected;
    private static volatile Boolean clouds;
    private M7Profile() {}

    public static boolean cloudsEnabled() {
        if (!selected()) return false;
        Boolean value = clouds;
        if (value != null) return value;
        synchronized (M7Profile.class) {
            if (clouds == null) clouds = M7Options.load(
                    FabricLoader.getInstance().getGameDir()).clouds();
            return clouds;
        }
    }

    public static boolean selected() {
        Boolean current = selected;
        if (current != null) return current;
        synchronized (M7Profile.class) {
            if (selected == null) {
                try {
                    EngineSettings state = EngineSettings.load(
                            FabricLoader.getInstance().getGameDir());
                    selected = state.enabled() && M7Options.PACK.equals(state.pack());
                } catch (RuntimeException | LinkageError failure) {
                    selected = false;
                }
            }
            return selected;
        }
    }
}
