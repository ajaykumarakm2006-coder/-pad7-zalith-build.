# PrismaNative v0.4 Pad7 SurfaceRecovery compatibility audit

Historical evidence for surfacecompat1. Current 0.4.1 support and retry8 validation
are documented in [RENDERER_COMPATIBILITY.md](RENDERER_COMPATIBILITY.md).

Status: Compiled and static-ABI-tested on the user's non-root Xiaomi Pad 7, 2026-10-31. No in-game Vulkan GPU validation was performed.

Exactly three checked SurfaceRecovery variants are approved as experimental. The baseline official renderer SHA256 is 36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977.

- SurfaceRecovery Fixed2: 9762ef533da4f795084b29d178ad6ba5d45c3866848787621b43b73766d62738
- Before-Beryl SurfaceRecovery: 297b4eb7d5ed3b6cc10befd09f37380272a883e6d15824da89333d126aa20bb4
- Locally saved SurfaceRecoveryFix: 5514c7c23f98874c48f11162f2f9124bd3386bf555017da6d6a7457ffb1ab9f1

Each modified JAR passed the complete VulkanModAbi.requiredSignatures() method-descriptor/access audit from PrismaNative 0.4. The SurfaceRecovery Fixed2 and local variant differ from official classes in PipelineConfigs (early-Z path string), PipelineManager (early-Z path string), Renderer (sync-object count), SwapChain, RendererMixin, plus SurfaceRecovery. Before-Beryl additionally changes VRenderSystemMixin. Pipeline.Builder and Pipeline bytecode remain identical to official for these three versions.

Excluded: recovery retry8 (429fff6eb65969c4a30bda97f58f8604472afea904f96c6ff457f8a115edf171). It also changes Pipeline.Builder and Pipeline plus other direct graphics classes and requires independent validation.

Local smoke: native Java21 compatibility class compile succeeded; all exact known hashes correctly accepted after bytecode check; retry8 rejected. An unmodified upstream PrismaNative v0.4 JAR (SHA256 08a6f3001ccd0357e343f835242203faff8ad972c3ad25e79f078b0213e2cb62) was repackaged with only this ABI verifier and version metadata changed. Packaged local SHA256 64f86e84bae74e75510e29191d0862874408ad26dae19f54e0bfbf33c53d842c, 99316 bytes, 63 JAR entries. This does not replace the separately checked-in Gradle source build or claim identical CI output bytes.

**Important**: binary signature agreement does not prove stable renderer operation, Mixin transforms or Vulkan GPU pipeline correctness. Test in an isolated profile with the Identity-v0.4 native ZIP, then Daylight-v0.4. Do not attempt Bliss/OptiFine/Iris GLSL packs in this native-only engine.
