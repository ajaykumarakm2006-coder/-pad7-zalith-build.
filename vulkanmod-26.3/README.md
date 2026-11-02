# VulkanMod → Minecraft 26.3 source-port (work in progress)

**Status: no working 26.3 JAR has been built.** This branch is for the Vulkan renderer source migration. Do not merge it with the working Zalith runtime branch yet.

## Source baseline and evidence

- Uploaded binary was `VulkanMod-0.6.8+26.1.2.jar` (Minecraft **26.1.2**, not 26.2).
- Vanilla 26.3 test: Fabric Loader 0.20.1, LWJGL 3.4.1, Java 25 on Zalith 2.8/Android.
- VulkanMod bytecode v69 (Java 25), 81 declared mixins, 22 embedded jars.
- **20 mixins** directly reference one or more legacy graphics classes (conservative static signature scan).
- The public upstream branch at https://github.com/xCollateral/VulkanMod currently targets an older Minecraft line. **Exact matching source for the uploaded 26.1.2 release has not been established.**

## Reproduced fatal mixins

1. `render.RenderSystemMixin`: `@Overwrite initRenderer(Lcom/mojang/blaze3d/systems/GpuDevice;)V` is missing in 26.3 `RenderSystem`.
2. `render.MinecraftMixin`: `useVulkanBackend(GpuBackend[])` variable modification matches 0 targets.
3. Other missing targets: `CommandEncoder`, `GlStateManager`, `VertexFormat`, `RenderPipeline`, `ScreenManager`, `VertexMultiConsumer` variants.

**Do not** remove these mixins or simply change `fabric.mod.json` to 26.3. The engine would not initialize correctly.

## Core migration

Minecraft 26.3 replaced many Blaze3D GPU implementation types with **RenderPearl** (GPU device frontend and API, command encoder, render passes, shader pipeline). Review https://docs.neoforged.net/primer/docs/26.3/.

1. Restore/match the 26.1.2 mod source to the uploaded binary before trying to build.
2. Change source mappings/dependencies to 26.3, Java 25, LWJGL 3.4.1 and correct Fabric APIs.
3. Rebuild the custom device/backend selection around the RenderPearl lifecycle and SDL surface.
4. Adapt rendering/shader/pipeline/texture/buffer classes to changed APIs.
5. Fix mixin targets with bytecode verified against 26.3, compile, and smoke-test on Android.
6. Keep gameplay, controls, HUD and world logic unchanged.

## Alternate engineering direction

Minecraft 26.3 already has its own experimental Vulkan backend. Porting VulkanMod's **performance optimizations** to RenderPearl may be more maintainable than porting a second GPU backend. However, Zalith Android surface and feature support must be checked first.

The working experimental Zalith project remains on `pad7/lean-surfaceview-test`. Do not overwrite that branch with renderer-port experiments.
