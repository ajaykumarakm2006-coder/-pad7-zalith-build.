package org.pad7.prismanative;

import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.loader.api.FabricLoader;
import org.pad7.prismanative.engine.EngineRuntime;

public final class PrismaNativeMod implements ClientModInitializer {
    @Override
    public void onInitializeClient() {
        EngineRuntime.initialize(FabricLoader.getInstance().getGameDir());
    }
}
