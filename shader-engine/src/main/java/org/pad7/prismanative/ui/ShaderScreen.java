package org.pad7.prismanative.ui;

import net.fabricmc.loader.api.FabricLoader;
import net.minecraft.client.gui.GuiGraphics;
import net.minecraft.client.gui.components.Button;
import net.minecraft.client.gui.components.Tooltip;
import net.minecraft.client.gui.screens.Screen;
import net.minecraft.network.chat.Component;
import org.pad7.prismanative.backend.vulkanmod.VulkanModMixinPlugin;
import org.pad7.prismanative.engine.EngineRuntime;
import org.pad7.prismanative.pack.NativePackLoader;
import org.pad7.prismanative.settings.EngineSettings;

import java.util.List;

/** Small native-pack selector. Full pack options/import management belongs to M5. */
public final class ShaderScreen extends Screen {
    private final Screen parent;
    private List<String> packs = List.of();
    private int selection = -1;

    public ShaderScreen(Screen parent) {
        super(Component.literal("PrismaNative — Native shaders"));
        this.parent = parent;
    }

    @Override protected void init() {
        packs = NativePackLoader.listPacks(FabricLoader.getInstance().getGameDir());
        String configured = EngineRuntime.configured().pack();
        if (selection < 0) selection = Math.max(0, packs.indexOf(configured));
        if (selection >= packs.size()) selection = 0;
        int left = width / 2 - 150;
        Button select = addRenderableWidget(Button.builder(selectionLabel(), button -> {
            selection = (selection + 1) % packs.size();
            button.setMessage(selectionLabel());
            button.setTooltip(Tooltip.create(Component.literal(packs.get(selection))));
        }).bounds(left, 48, 300, 20).build());
        select.active = !packs.isEmpty();
        select.setTooltip(Tooltip.create(Component.literal("Click to select the next ZIP in shaderpacks")));
        Button apply = addRenderableWidget(Button.builder(Component.literal("Apply / Reload"), button ->
                EngineRuntime.request(new EngineSettings(true, packs.get(selection))))
                .bounds(left, 74, 148, 20).build());
        apply.active = !packs.isEmpty() && VulkanModMixinPlugin.isSupported();
        addRenderableWidget(Button.builder(Component.literal("Disable effects"), button ->
                EngineRuntime.request(new EngineSettings(false, EngineRuntime.configured().pack())))
                .bounds(left + 152, 74, 148, 20).build());
        addRenderableWidget(Button.builder(Component.literal("Refresh pack list"), button -> rebuildWidgets())
                .bounds(left, 100, 300, 20).build());
        addRenderableWidget(Button.builder(Component.literal("Done"), button -> onClose())
                .bounds(width / 2 - 75, height - 28, 150, 20).build());
    }

    private Component selectionLabel() {
        return Component.literal(packs.isEmpty() ? "No ZIP packs in shaderpacks" : packs.get(selection));
    }

    @Override public void render(GuiGraphics graphics, int mouseX, int mouseY, float partialTick) {
        super.render(graphics, mouseX, mouseY, partialTick);
        graphics.drawCenteredString(font, title, width / 2, 16, 0xFFFFFFFF);
        graphics.drawCenteredString(font, "Copy native pack ZIPs into this instance's shaderpacks folder.", width / 2, 32, 0xFFCCCCCC);
        int y = 130;
        String text = "Active: " + EngineRuntime.activePack() + "\n" + EngineRuntime.status();
        for (var line : font.split(Component.literal(text), Math.max(100, width - 32))) {
            if (y > height - 42) break;
            graphics.drawString(font, line, 16, y, 0xFFFFFFFF);
            y += 11;
        }
    }

    @Override public void onClose() { minecraft.setScreen(parent); }
}
