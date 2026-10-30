# PrismaNative Engine v0.3-alpha (MC Java 1.21.11 / Fabric / VulkanMod Android)

This is an isolated **standalone shader loader Fabric mod** for VulkanMod's existing Vulkan pipeline, not the complete shader engine. Intended to be tested on non-root Xiaomi Pad 7 / ZalithLauncher2.

## Implemented

- Optional ZIP native shader-pack loading from the current Minecraft profile's shaderpacks directory.
- Pack selection by config/prismanative.properties, requires Minecraft restart.
- Stage scope: shaders/basic/terrain/terrain.vsh and shaders/basic/terrain/terrain.fsh only.
- No new render pass, render target, sampler, extra pipeline, graphics backend, gameplay/input/HUD/UI changes.
- Invalid or missing ZIP/disabled config returns original VulkanMod GLSL. Arbitrary user-authored GLSL syntax errors can still fail Vulkan shader compilation.
- Two example native packs use existing Minecraft packed block-/sky-light data to tint lit surfaces without globally brightening unlit regions.
- The sample shaders do not create dynamic torch illumination, cast shadows, volumetric fog, SSR, AO, or real water effects.

## Prototype test configuration (do not change your normal profile)

Copy the mod JAR to an isolated test instance's mods directory, alongside its *one* VulkanMod JAR. Avoid running the older PrismaMobile compositor mod in that instance during first smoke testing.

Copy one of the example ZIP files into shaderpacks/ and create config/prismanative.properties with exactly these lines:

    enabled=true
    pack=PrismaNative-Natural-v0.3.zip

For the alternative profile change the pack value to PrismaNative-WarmTorch-v0.3.zip and restart.

To disable (or recover from shader compile problems):

    enabled=false

Or remove only the PrismaNativeEngine JAR. No Minecraft worlds or settings are modified by the loader. The config file is read once per launch, never automatically written.

## Build and tests

The source lives at ~/Pad7Dev/source/PrismaNativeEngine on the tablet.
Run:
    python3 samples/build_samples.py
    bash tests/test_native_pack_source.sh
    ./gradlew build --offline --no-daemon

Status: NativePackSource Java test PASS (disabled, enabled ZIP, invalid path).
Gradle build SUCCESS on Termux with Java 21 and Fabric Loom 1.14.10.
Not yet validated by launching Minecraft / Vulkan GPU, nor GLSL-to-SPIR-V compilation on Pad 7.
No performance improvement guaranteed. Compatible shader ABI is specifically the existing VulkanMod-Android 0.6.8 1.21.11 terrain layout.
