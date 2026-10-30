package org.pad7.prismanative;

import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.loader.api.FabricLoader;

public final class PrismaNativeMod implements ClientModInitializer {
    @Override
    public void onInitializeClient() {
        // Read-only configuration; no changes to Minecraft settings/worlds.
        NativePackSource.initialize(FabricLoader.getInstance().getGameDir());
    }
}
