PrismaNative 0.4.1-alpha implements the first native terrain shader path for Minecraft Java 1.21.11 / Fabric / Java 21 / VulkanMod Android. It preserves the v0.3 packs and adds a guarded compiler/pipeline path, selection and recovery.

Implemented:
- Exact VulkanMod JAR hash and bytecode ABI gate; stock shaders remain intact.
- Bounded native ZIP loading, include resolution, shaderc → SPIR-V compilation and terrain interface validation.
- Transactional candidate activation, lazy variant preflight, frame-slot retirement, SPIR-V cache and interrupted-activation recovery.
- Options → PrismaNative menu with pack selection, Apply/Reload, Disable, refresh and status messages.
- Four sample packs: preserved Natural/WarmTorch, Identity and original Daylight terrain lighting.

Validation: clean Gradle build; 69 JUnit tests with no failures/skips; six Python sample tests; three legacy loader checks. All eight sample stages compiled on Linux and through the connected Android 16 ARM64 shaderc C ABI. Twelve intentional Android syntax errors were rejected. Independent spirv-val accepted all 16 modules; all four Android stage pairs passed the engine's ABI reflector.

Android GPU acceptance is pending. No Minecraft launch, shaderc JNI test in Zalith, rendered-image comparison, GPU resource lifetime validation, sustained FPS or thermal test was completed. Compilation/reload is synchronous and may hitch. Daylight uses a fixed artistic light direction; no shadows, water reflection, PC shader-pack translation, Bedrock conversion or complete shader engine is claimed.

This update preserves the earlier SurfaceRecovery compatibility work and adds repeatable bytecode/field checks for five exact renderer builds: official Endiq Vul, SurfaceRecovery Fixed2, before-Beryl, saved SurfaceRecoveryFix, and source-built recovery retry8. Full hashes and the precise validation limits are in docs/validation/RENDERER_COMPATIBILITY.md and the evidence bundle. Unknown binaries stay disabled; a shared filename/version is insufficient. No renderer/launcher installation was changed.

Stock SurfaceRecovery builds may include their own lighting. Disable restores that original pipeline. The supplied Identity pack is an upstream-source reference and may differ from those modified stock shaders. Use one PrismaNative JAR alongside one supported VulkanMod JAR in an isolated test profile.

Put the mod JAR in `mods/`. Extract the Sample-Packs bundle, then put its individual pack ZIPs into `shaderpacks/` without extracting those ZIPs. Open Options → PrismaNative... and Apply/Reload; terrain activation finishes when terrain is next drawn. Manual `config/prismanative.properties` remains supported. Set `enabled=false` before restart for stock recovery.

The validation bundle contains test reports, expanded GLSL, SPIR-V, Android evidence, notices and build provenance. SHA256SUMS identifies each asset. This repository is private; downloading requires an authorized GitHub session.

Source and successful CI run are recorded in the attached `build-evidence.json`. Implementation branch: `pad7/prismanative-renderer-compat`.
