package org.pad7.prismanative.ui.mixin;

import net.minecraft.client.gui.components.Button;
import net.minecraft.client.gui.screens.Screen;
import net.minecraft.client.gui.screens.options.OptionsScreen;
import net.minecraft.network.chat.Component;
import org.pad7.prismanative.ui.ShaderScreen;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Entry remains accessible when the renderer ABI gate disables shader hooks. */
@Mixin(OptionsScreen.class)
public abstract class OptionsScreenMixin extends Screen {
    protected OptionsScreenMixin(Component title) { super(title); }

    @Inject(method = "init", at = @At("RETURN"))
    private void prismaNative$addSelector(CallbackInfo callback) {
        addRenderableWidget(Button.builder(Component.literal("PrismaNative..."), button ->
                minecraft.setScreen(new ShaderScreen(this))).bounds(6, 6, 115, 20).build());
    }
}
