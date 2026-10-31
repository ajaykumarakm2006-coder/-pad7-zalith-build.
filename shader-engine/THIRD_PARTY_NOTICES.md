# PrismaNative 0.4 third-party inventory

The Fabric JAR contains PrismaNative Java code and Mixin/metadata resources. It
does not bundle Minecraft, VulkanMod, LWJGL or native compiler libraries.

| Component | Use / provenance | License |
| --- | --- | --- |
| VulkanMod Android | Compile-only renderer ABI. Endiq-jar/VulkanMod-Android `Vul`, source `a43c82539b07ce52f98b172c1d0eb3aea31bac4d`; binary SHA-256 in `gradle/vulkanmod.lock.json`. Not redistributed in this release. | Repository Apache-2.0; mixed per-file notices remain upstream. |
| Terrain sample templates | Existing v0.3 templates retained, derived from VulkanMod Android. Identity retains them unchanged; Natural/WarmTorch retain published modifications; Daylight adds original lighting code. | Upstream Apache-2.0 text and attribution included in every sample ZIP. |
| Fabric Loader / Sponge Mixin | Runtime loader and injection interfaces; supplied by the launcher. | Apache-2.0 / MIT |
| LWJGL 3.3.3 | Existing runtime Java/native bindings; host-only natives used by tests. | BSD-3-Clause |
| shaderc / glslang / SPIR-V Tools | Existing shaderc runtime accessed through LWJGL; SPIR-V Tools used separately for validation. No compiler binary is redistributed. | Apache-2.0 / BSD-style and upstream notices |
| ASM | Bytecode inspection through Fabric's runtime dependency. | BSD-3-Clause |
| Gson | Diagnostic JSON through Minecraft's runtime dependency. | Apache-2.0 |
| JUnit 5 | Test-only. | EPL-2.0 |
| Gradle wrapper 9.2.1 | Build bootstrap; distribution checksum pinned. | Apache-2.0 |

References: https://github.com/Endiq-jar/VulkanMod-Android,
https://github.com/FabricMC/fabric-loader, https://github.com/SpongePowered/Mixin,
https://github.com/LWJGL/lwjgl3, https://github.com/google/shaderc,
https://github.com/KhronosGroup/glslang, https://github.com/KhronosGroup/SPIRV-Tools,
https://asm.ow2.io, https://github.com/google/gson, https://github.com/junit-team/junit5,
https://github.com/gradle/gradle.

No Iris, Vitrail, OptiFine, Bedrock or Prizma Visuals source/assets are bundled.
Allowlisted VulkanMod `light.glsl` and `fog.glsl` are read from the installed
renderer at runtime. Expanded compiler diagnostics in the validation bundle are
derived from those files; the sample attribution and upstream license accompany
that bundle.
