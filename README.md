# PrismaNative Engine

**An experimental Android-first native Vulkan terrain-shader engine for Minecraft Java.**

PrismaNative explores a safer, more testable way to load and activate native terrain shader programs in **Minecraft Java 1.21.11**, using **Fabric**, **Java 21**, and **VulkanMod for Android**. The project is developed with Android ARM64 devices and the Zalith Launcher environment in mind.

> **Project status: experimental alpha.** The native terrain-program path and its host/compiler validation are implemented, but Android in-game GPU acceptance is still pending. This is not yet a complete shader engine or a performance-certified release.

## What the project is working toward

- A native Vulkan shader path designed around the renderer that actually owns rendering and presentation.
- Strict renderer compatibility checks instead of assuming that matching version labels mean matching binaries.
- Bounded shader-pack loading, explicit validation, safe activation and recovery to the stock renderer.
- Practical testing and documentation for Android ARM64 rather than assuming desktop results transfer to mobile.

## Implemented in PrismaNative 0.4.1-alpha

- Bounded native ZIP loading, include resolution and shader-source validation.
- `shaderc` compilation to SPIR-V, with terrain-stage interface and descriptor checks.
- Exact VulkanMod JAR hash and bytecode/ABI gates for five audited renderer builds.
- Transactional candidate activation, lazy pipeline-variant preflight, SPIR-V caching and interrupted-activation recovery.
- An in-game **Options → PrismaNative** menu for pack selection, Apply/Reload, Disable, refresh and status messages.
- Four sample packs: Identity, Daylight, Natural and WarmTorch.
- Stock VulkanMod pipelines are left intact; failed candidate activation is designed to retain or restore stock rendering.

The current implementation is on the [`pad7/prismanative-renderer-compat` branch](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./tree/pad7/prismanative-renderer-compat). The branch contains the engine source, tests, documentation and validation evidence. The default `main` branch is this project overview.

## Validation and what it does — and does not — prove

The 0.4.1-alpha release records:

- A clean Gradle build and **69 JUnit tests** with no failures or skips.
- Six Python sample tests and three legacy loader checks.
- Eight sample shader stages compiled on Linux and through the connected Android 16 ARM64 `shaderc` C ABI.
- Independent `spirv-val` acceptance of 16 generated SPIR-V modules, plus Android stage-pair ABI checks.

These are build, compiler-interface, format and compatibility checks. **They do not establish successful shader rendering inside Zalith or Minecraft.** No Android Minecraft launch, rendered-image comparison, shaderc JNI test inside Zalith, GPU-resource lifetime acceptance, sustained-FPS test or thermal test was completed for this alpha. The live selected Zalith profile also remains unverified.

See the [0.4.1-alpha release notes](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./releases/tag/prismanative-v0.4.1-alpha) and [renderer compatibility evidence](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./blob/pad7/prismanative-renderer-compat/docs/validation/RENDERER_COMPATIBILITY.md) for the exact evidence and limits.

## Current scope and limitations

PrismaNative currently targets **terrain programs only**. The following are not implemented or not validated: a complete multi-pass render graph, entity and sky shader replacement, cast shadows, water reflections, full PC OptiFine/Iris shader-pack translation, Bedrock resource-pack conversion, PBR materials, and adaptive resolution.

Compilation and reload currently run synchronously on the renderer thread and may cause a hitch. The Daylight sample uses a fixed artistic light direction; it is not a world-time sun system. No FPS, battery, thermal or visual-quality improvement is claimed.

## Target environment

| Component | Current target |
| --- | --- |
| Minecraft | Java Edition 1.21.11 |
| Mod loader | Fabric Loader 0.18.4+ |
| Java | Java 21 |
| Renderer | VulkanMod Android, exact audited builds only |
| Device focus | Android ARM64 |
| Launcher environment | Zalith Launcher; live-profile GPU acceptance pending |

The compatibility layer accepts only the exact renderer binaries listed in the [compatibility report](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./blob/pad7/prismanative-renderer-compat/docs/validation/RENDERER_COMPATIBILITY.md). Unknown binaries are rejected from PrismaNative hooks and should remain on stock rendering.

## Download and test

- [PrismaNative 0.4.1-alpha release](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./releases/tag/prismanative-v0.4.1-alpha)
- [Engine documentation and build instructions](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./blob/pad7/prismanative-renderer-compat/shader-engine/README.md)
- [Architecture notes](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./blob/pad7/prismanative-renderer-compat/docs/ARCHITECTURE.md)
- [Compatibility matrix](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./blob/pad7/prismanative-renderer-compat/docs/COMPATIBILITY_MATRIX.md)
- [Third-party notices](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./blob/pad7/prismanative-renderer-compat/shader-engine/THIRD_PARTY_NOTICES.md)

Use an **isolated test profile** and keep a working stock profile/world separate. Follow the engine README for installation and recovery instructions. Do not treat this experimental alpha as a drop-in replacement for a working launcher or renderer setup.

## Development principles

1. Prefer explicit compatibility checks over guessed renderer support.
2. Preserve stock rendering and provide a clear recovery path.
3. Separate compiler/test evidence from actual device-rendering evidence.
4. Document unsupported features instead of silently approximating them.
5. Keep gameplay, movement, controls, HUD and world data outside the scope of this shader-engine work.

## Maintainer

Developed independently by [ajaykumarakm2006-coder](https://github.com/ajaykumarakm2006-coder).

## Licensing

A top-level project license is not currently published. Licensing and redistribution terms need to be made explicit before the project is presented as reusable open-source software or accepts external contributions.
