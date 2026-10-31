PrismaNative 0.4.0-alpha implements the first native terrain shader path for Minecraft Java 1.21.11 / Fabric / Java 21 / VulkanMod Android. It preserves the v0.3 packs and adds a guarded compiler/pipeline path, selection and recovery.

Implemented:
- Exact VulkanMod JAR hash and bytecode ABI gate; stock shaders remain intact.
- Bounded native ZIP loading, include resolution, shaderc → SPIR-V compilation and terrain interface validation.
- Transactional candidate activation, lazy variant preflight, frame-slot retirement, SPIR-V cache and interrupted-activation recovery.
- Options → PrismaNative menu with pack selection, Apply/Reload, Disable, refresh and status messages.
- Four sample packs: preserved Natural/WarmTorch, Identity and original Daylight terrain lighting.

Validation: clean Gradle build; 55 JUnit tests with no failures/skips; six Python sample tests; three legacy loader checks. All eight sample stages compiled on Linux and through the connected Android 16 ARM64 shaderc C ABI. Twelve intentional Android syntax errors were rejected. Independent spirv-val accepted all 16 modules; all four Android stage pairs passed the engine's ABI reflector.

Android GPU acceptance is pending. No Minecraft launch, shaderc JNI test in Zalith, rendered-image comparison, GPU resource lifetime validation, sustained FPS or thermal test was completed. Compilation/reload is synchronous and may hitch. Daylight uses a fixed artistic light direction; no shadows, water reflection, PC shader-pack translation, Bedrock conversion or complete shader engine is claimed.

Install only in an isolated test profile. This adapter accepts the Endiq-jar VulkanMod Android `Vul` release JAR with SHA-256 `36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977`; other renderer builds disable PrismaNative's backend hooks. Keep existing working recovery/launcher profiles separate.

Put the mod JAR in `mods/`. Extract the Sample-Packs bundle, then put its individual pack ZIPs into `shaderpacks/` without extracting those ZIPs. Open Options → PrismaNative... and Apply/Reload; terrain activation finishes when terrain is next drawn. Manual `config/prismanative.properties` remains supported. Set `enabled=false` before restart for stock recovery.

The validation bundle contains test reports, expanded GLSL, SPIR-V, Android evidence, notices and build provenance. SHA256SUMS identifies each asset. This repository is private; downloading requires an authorized GitHub session.

Source and successful CI run are recorded in the attached `build-evidence.json`. Implementation branch: `pad7/prismanative-m01-native-engine`.
