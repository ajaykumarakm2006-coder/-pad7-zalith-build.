# PrismaNative testing strategy

Audit baseline: `pad7/prismanative-v03` at `3c24b3fcc6bffb90280d40f1db8a7f31da2144c8`, inspected 2026-10-30. This document defines future tests; it does not report engine implementation or Android compatibility. Milestone IDs and component paths are defined in [IMPLEMENTATION_ROADMAP.md](IMPLEMENTATION_ROADMAP.md).

## Evidence available now

`shader-engine/tests/test_native_pack_source.sh` compiles only `NativePackSource.java` and `NativePackSourceTest.java`, then starts three separate JVMs:

1. Missing configuration returns original-source selection.
2. An enabled generated Natural ZIP supplies both terrain stages, including the `prismaLocalLight` marker.
3. A `../escape.zip` configuration is rejected.

Each invocation also checks that an unrelated stage and renderer path are untouched and that one valid macro is inserted. Separate JVMs reset the static snapshot: these are **not reload tests**. They do not load Fabric, apply the mixin, resolve GLSL includes, run shaderc, validate SPIR-V, instantiate Vulkan resources or compare rendered pixels. An enabled result proves source selection only.

The README reports a prior Termux build and loader-test pass; that is historical project evidence, not a build reproduced in this audit. Read-only device inspection found the original Gradle 9.2.1 wrapper and a saved `prismanative-v03-gradle.log` ending BUILD SUCCESSFUL with `test NO-SOURCE`; device source/JAR hashes match the repository prototype. The Git checkout has no Gradle wrapper or wrapper distribution checksum. `build.gradle` uses a moving Loom `1.14-SNAPSHOT`, official Mojang mappings and Java release 21; it declares no VulkanMod compile dependency. A string-targeted mixin can compile without checking the actual target method. No Gradle build or Android GPU test was performed for these documentation changes.

The audit reran sample generation successfully in an isolated `/tmp` copy. The host Java 21 runtime exposes `jdk.compiler` but has no `javac` executable or `lib/ct.sym`; the original `javac --release 21` invocation failed with `release version 21 not supported`. A scratch-only launcher invoking `java -m jdk.compiler/com.sun.tools.javac.Main` and replacing `--release 21` with `--source 21 --target 21` then ran the existing shell test: all three JVM invocations passed. This establishes a qualified host source-loader harness pass, **not** the checked-in toolchain's reproducibility or API-release conformance. No repository source changed for the workaround; no shader/native compiler or GPU test ran.

| Evidence category | Current status |
| --- | --- |
| Existing source-loader tests | Three JVM cases passed using the qualified scratch host launcher described above |
| Reproducible full mod build from checked-in toolchain | Not established |
| Mixin application against installed VulkanMod JAR | Not tested |
| Native compiler/reflection loading on Android | Not tested |
| Shader-pack rendering correctness | No PrismaNative GPU result |
| Pad 7 performance, memory or thermal stability | No measurements |
| Prizma reference-image comparison | No authoritative reference captures verified |
| Read-only Android device/artifact inspection | Connected Termux reports Android 16/arm64-v8a/model 2410CRP4CI; saved profile JAR hash matches public release; separate local recovery JAR identified. Live profile/native selection and execution remain unverified; see ARCHITECTURE.md |

## Test layers and promotion rules

A passing layer grants only its stated evidence. Pack status should progress through `discovered`, `parsed`, `translated`, `SPIR-V validated`, `pipeline created`, `render verified`, then `device/profile measured`. Keep these states distinct in reports and release notes. A parser pass must not become a compatibility badge.

| Layer | Test environment | Required assertions | Does not establish |
| --- | --- | --- | --- |
| Pure Java contracts | Java 21 host CI; no Minecraft/GPU | Bounded archives, schema validation, deterministic graphs and layouts, capability rejection, cache identity, useful source diagnostics | Native ABI, GPU image correctness |
| Artifact and mixin ABI | Pinned approved VulkanMod JAR and game mappings | Exact method descriptors, fields, access, vertex stride, resource binding contract; mixin application and unsupported-artifact gate | Driver/native availability |
| Compiler and reflection | Host shaderc/SPIRV-Tools plus Android native smoke test | Full stage-pair contracts, valid target environment, includes/options, owned allocations on success and failure | Correct uniform values or pass routing |
| Backend contract harness | Instrumented adapter/fake fence completions | Resource generations, frame-slot ownership, barriers, state restoration, reload rollback | Real Vulkan synchronization correctness |
| Vulkan rendering | Desktop software/device where available, then Pad 7 | Pixel fixtures, validation diagnostics, resource transitions, real pipeline states | Other drivers or sustained Android performance |
| Product/device qualification | Exact Pad 7 profile and pack hashes | World-family coverage, HUD preservation, lifecycle/recovery, quality, CPU/GPU/frame pacing, memory, thermals | Universal pack/device compatibility |

Use a single immutable dependency manifest for CI and device builds. M0 must add a wrapper with its distribution checksum, pin a working Loom release, declare the approved VulkanMod artifact for compile/ABI checks, and verify all external hashes. Do not download a different `0.6.8` binary silently when a hash is unavailable. Keep launcher-native libraries selected by the isolated profile; do not bundle a competing LWJGL stack merely to make host tests pass.

## Automated test groups

### Pack boundaries and configuration

Exercise bounded reads with missing/oversized manifests, truncated ZIPs, forged expanded sizes, duplicate normalized names, slash variants, absolute/traversal names, symlinks, malformed UTF-8, excessive entries, compression expansion limits and cancellation. Future `.mcaddon` tests must bound nesting, select resource modules deterministically and report behavior/script/world members without installing them. Validate decoded-image dimensions and total texels before allocating image buffers.

Cover missing stage pairs, unknown manifest/schema versions, missing required features, unknown options, per-pack configuration migration, cache corruption and a changed pack at the same path. A failed candidate must leave the previous configuration/pipeline generation active. Tests must inspect outside-directory sentinels to establish that imports cannot write beyond PrismaNative's own destination. Preserve original archives.

The legacy source adapter needs tests for both exact allowed stages, renderer-path boundaries, source byte limits and accepted/rejected macro forms. Add a source whose `#version` follows whitespace/comments to document the accepted dialect; do not assume the prototype's first-newline insertion preserves every valid GLSL form.

### GLSL frontend and semantic contracts

Use project-owned tiny programs with known expected contracts, rather than compile-success tests alone:

- Conditional includes, guarded cycles, nested macros and option-selected programs; document the chosen include dialect. Iris and Vitrail do not use identical expansion rules.
- Legacy attributes/matrices, sampler aliases and name collisions; matching cross-stage varying types, arrays/matrices occupying multiple locations, interpolation and fragment-output indices.
- Uniform scalar/vector/matrix arrays, std140 alignment/strides, per-frame versus per-draw updates and matrix order. Verify emitted layout against reflection and known bytes, including nonuniform scale/translation fixtures.
- OpenGL-to-Vulkan projection, depth range, texture/screen origin and winding conversion applied exactly once. Check reconstructed positions, not only shader text.
- Program fallback and dimension directories; options/profiles changing stage selection, formats, target sizes or render state. Cache invalidation must follow those semantic changes.
- Explicit rejection of unavailable geometry/tessellation/compute, storage images, required extensions and missing vertex inputs. Never supply zero attributes or discard mandatory programs to obtain a passing compile.

Host CI validates generated modules with `spirv-val` for the selected Vulkan/SPIR-V target and records the validator version. Compile both stages together through interface validation. Shaderc success alone cannot verify descriptor type/count, UBO offsets, output routing, alpha/depth/blend state or resources actually supplied by Minecraft.

### Render graph, resources and synchronization

Assert graph rejection of undefined reads, feedback without a legal distinct image/version, incompatible attachment/descriptor formats, overlapping resource lifetimes and missing initial clears. Verify noncontiguous target routing, ping-pong flips, `clear=false` history initialization/reset, relative/absolute sizes and resize invalidation.

Hazard fixtures must include color/depth writes followed by sampled reads, transfer copies followed by reads, and same-layout hazards. Check stage/access masks and mip/layer ranges against expected producer/consumer dependencies. An unchanged layout does not eliminate a memory dependency. First release uses VulkanMod's existing graphics queue; multi-queue ownership is outside its tested contract.

For frames in flight, delay fence completions deliberately. A new reload generation must not free pipelines, descriptor pools, image views, uniforms or images still referenced by any pending frame. Exercise failed compilation, pipeline-variant failure, cancellation, resize during reload, repeated enable/disable, out-of-date swapchain/no-image frames, and shutdown with a pending candidate. The harness must inspect recorded ownership events and bounded live resources; a mock success alone is insufficient.

Test cold/warm caches against identical reflected contracts and rendered outputs. Invalidate on backend ABI, compiler version/options, transforms, bindings, vertex format, target formats, quality options, pack/include content and device pipeline-cache identity. Truncated or stale persistent caches must be discarded safely. Do not require bit-identical SPIR-V from different compiler versions.

### Native allocation and compiler tests

The inspected VulkanMod source has compiler include-lifetime, target-environment and result-release risks. Repeated include-heavy success/failure tests must establish callback allocation lifetime, exactly-once release, bounded native memory and valid module ownership before reuse. Run serialized compilation first; concurrent job tests are meaningful only after compiler/options ownership has been defined.

Test Android initialization of shaderc and the reflection path separately. VulkanMod's generic `SpirvShader` path uses SPIRV-Cross; success in the terrain-only shaderc path does not establish SPIRV-Cross availability. Query the actual loaded native library versions/ABI where available without logging credentials or unrelated system data. Linux ARM64 native tests cannot certify Android Bionic binaries.

### Bedrock conversion

Author original fixtures for MER independent RGB ramps, MERS alpha/subsurface and tie precedence, albedo alpha versus material alpha, asymmetric normals on all six block faces, normal/heightmap exclusivity, constant/image forms, missing or mismatched images, animated tile frames and padded mip chains. Verify albedo decoding separately from linear normal/material channels.

Cover old/new local-light schema layouts, day keys at noon/sunset/midnight/sunrise and the cyclic seam, numeric-equivalent duplicate keys, per-biome precedence, unmapped biomes/material faces and unsupported fog/world commands. Water-at-geometry and atmosphere-at-camera blending need separate acceptance scenes. Every unsupported/approximated field must survive into the machine report with its source JSON pointer; aggregate counts alone can hide a missing material family.

## Owned rendering fixture packs

Create these future fixtures under `shader-engine/src/test/resources/packs/` with original minimal shaders/textures and explicit expected contracts. They are proposed files, not artifacts added by this architecture task. Keep visual capture metadata/tools under `shader-engine/tests/visual/`; legacy shell tests remain in their existing location.

| Fixture ID | Purpose and expected evidence | First gate |
| --- | --- | --- |
| `PN-NativeIdentity` | Stock terrain-equivalent decoding, alpha cutout, fog, fades and lightmap; image matches approved stock baseline within measured nondeterminism | M0–M1 |
| `PN-NativeFailure` | Invalid GLSL, incompatible binding, missing stage and lazy pipeline-state failure; candidate never replaces working generation | M1 |
| `PN-ClipDepth` | Labeled screen corners, near/far depth planes and asymmetric geometry; correct origin, depth reconstruction, culling and screenshots | M2 |
| `PN-WorldFamilies` | Distinct diagnostic outputs for terrain, entities, particles, sky/cloud/weather and translucent water; GUI remains original | M2–M3 |
| `PN-MaterialBasis` | Face/UV arrows, asymmetric normals, material IDs and atlas-edge mip patterns; stable across chunk rebuilds | M3 |
| `PN-ShadowCasters` | Offscreen occluder, alpha-tested foliage and thin surfaces; visible correct shadows with documented bias/filter bounds | M4 |
| `PN-PC-OneTarget` | Minimal declared Java vertex/fragment subset; known uniform/matrix/texture results and explicit unsupported variants | M6 |
| `PN-PingPong` | Two composite passes with labeled attachment/frame IDs, explicit flips and persistent history; no stale reads | M7 |
| `PN-DepthSnapshots` | Opaque/translucent/hand depth markers; pre-translucent and pre-hand copies have distinct expected content | M7 |
| `PN-BedrockMaterials` | Tiny original `.mcpack`/`.mcaddon` with mapped blocks, MER/MERS and schema variations; report and pixels agree | M8 |
| `PN-BiomeWater` | Known camera/geometry-side biome transitions, keyframe seam and underwater boundary; no abrupt invalid blending | M8 |
| `PN-CostIsolation` | Independently toggle shadows, water samples, light count and optional post effects; GPU/CPU/memory A/B deltas | M9 |

For external references, begin only after the corresponding feature gates pass: evaluate a pinned MakeUp Ultra Fast low profile, then selected BSL/Complementary profiles as increasingly demanding cases. These names are **candidates**, not supported packs or promised milestones. Record author release URL, archive SHA-256, options/profile and requested features before running. Keep downloads local unless their licenses permit redistribution; CI should use original fixtures. Vitrail's or Iris's compatibility reports are useful comparisons, not PrismaNative results.

## Pad 7 validation procedure

A connected Termux device was inspected read-only, but no Android test was executed. Future qualification targets Xiaomi Pad 7, Android 16, ARM64, Java 21, Minecraft 1.21.11, Fabric and the exact **live selected** VulkanMod Android artifact. The saved incoming profile snapshot and distinct local recovery build must not be treated as interchangeable or presumed active. Preserve existing uncommitted renderer work and use an isolated checkout/profile.

1. Create an isolated launcher profile with a recorded mod/native inventory and only one VulkanMod renderer. Preserve the normal profile. Verify baseline stock VulkanMod launch before PrismaNative. Do not change launcher branches or require root.
2. Record renderer JAR/native hashes, launcher/runtime versions, device build fingerprint, Vulkan GPU/driver/API/extension/enabled-feature report, resolution, display mode/refresh rate, render/simulation distance, battery/charging and ambient conditions. No hardware capability is inferred from the product name alone.
3. Use an authorized disposable validation-world copy and preconfigured capture positions. Never edit user worlds, issue world-changing commands, change gameplay lighting or write world data from the mod. Minecraft may save its own state while running a copy; do not describe a loaded save as inherently read-only. Preserve the original and reset the disposable fixture between comparable runs.
4. Capture stock identity first, then each diagnostic fixture. Include cutout foliage, near/far chunks and fades, entities, animated textures, particles, clouds, rain, sky, water/glass sorting, underwater view, hand and existing status-effect rendering. Record camera/FOV/time/weather using read-only state; settings must match the reference.
5. Verify the world/UI boundary with captured HUD, menus, crosshair, tooltips, subtitles and touch/control overlays where supplied by the launcher. Shader world scaling or tone mapping must not change their rendering resolution, colors or input behavior. Screenshots must capture the final intended output. Compare deterministic UI regions exactly when the baseline permits it; mask timestamps/animation deliberately.
6. Exercise resize/orientation if supported by the launcher, pause, background/resume, window/swapchain recreation, dimension transition and profile reload. Reload valid/invalid packs repeatedly with multiple frames in flight. Collect diagnostics and live-resource counts.
7. Test precommit failure rollback and next-launch safe mode after an interrupted activation. Simulate the pending activation marker in a test profile; do not deliberately crash or hang a device through malformed GPU workloads. Device loss/native crashes may require process restart; a Java catch block cannot guarantee recovery.
8. Run image correctness checks before performance qualification, then capture sustained measurements below. Repeat at least three matched runs for a claimed result and retain raw traces/captures.

Use validation layers/synchronization validation in a host Vulkan environment and on Android only when the launcher/driver supports an ordinary non-root setup. Their absence is a recorded limitation; do not root the device or claim clean validation from a normal run without layers. AGI, Perfetto and hardware counters may be unavailable on the installed build; in-process timestamps and frame/resource counters remain useful. Java-in-launcher thermal access may need an Android bridge; report unavailable thermal metrics rather than substituting battery temperature for GPU junction temperature.

## Independent quality and performance gates

The 60 FPS aspiration corresponds to a 16.67 ms whole-frame interval. Shader effects do not receive that entire budget, and CPU/GPU work overlaps: do not add their times as if they execute serially. Establish stock baselines with the same distance/resolution/workload first. Select supported profile settings only after measured headroom exists.

| Dimension | Record | Qualification rule |
| --- | --- | --- |
| Visual correctness | Lossless captures, diagnostic pixel values, difference maps, depth/material debug views, short motion clips | No unexplained routing/encoding/depth errors; documented per-fixture tolerances and masks; no unnoticed family/HUD degradation |
| CPU cost | Frame preparation/submission p50/p95/p99, chunk-build activity, compile stutters | Compare identical stock/shader workload; distinguish loading/compilation from steady play; investigate regressions before adding effects |
| GPU cost | Nonblocking timestamp p50/p95/p99 per pass and whole world/frame where supported | Poll availability after fence completion, honor queue timestamp support/valid bits/period; unavailable measurements stay unavailable |
| Presentation/frame pacing | Presented-frame interval distribution, missed refreshes, long frames and resolution transitions | A 60 FPS claim needs sustained pacing evidence, not an average counter screenshot; define and publish the test's tolerated misses |
| Memory | Heap, compiler/native allocation counters, live/peak images/buffers/descriptors, retired generations; process PSS if accessible | Resource ledger reaches a bounded plateau after repeated reloads/resizes; distinguish retained bounded caches from monotonically growing allocations |
| Thermal stability | Public thermal severity/headroom when accessible, battery/power state and frame times over 20–30 minutes | No claim from a cold burst; publish degradation over time and any adaptive quality reductions; missing sensors are explicit |
| Startup/reload | Cold/warm compilation/pipeline duration and blocked render-thread intervals | Cancellation/rollback safe; cache benefit reported separately from steady rendering |

Choose numerical release thresholds from M0 stock measurements and M9 profile experiments, then lock them before qualification. Do not invent Pad 7 GPU times, memory ceilings or thermal limits during architecture planning. Native identity should add no passes; any measurable added cost must be explained. Heavy optional effects need per-effect A/B deltas and may remain disabled.

For same-engine regression, use aligned captures and diagnostic pixel assertions plus SSIM/difference maps where useful. For Bedrock/Java appearance comparison, use matched semantic regions and color/shadow/water/fog measurements; full-frame SSIM conflates geometry and renderer differences. No Prizma similarity score is valid without authoritative versioned reference captures and controlled settings. See [PRIZMA_VISUAL_PRESET.md](PRIZMA_VISUAL_PRESET.md).

## Required evidence in an implementation release

Store machine-readable test records and human-readable limitations with each milestone artifact. A minimal evidence record includes:

```json
{
  "schema": 1,
  "milestone": "M1",
  "source_commit": "<PrismaNative SHA>",
  "artifact_sha256": "<mod JAR hash>",
  "toolchain": {"java": "<version>", "gradle": "<version>", "loom": "<pinned version>"},
  "backend": {"jar_sha256": "<installed hash>", "source_commit": "<if established>", "native_set": "<manifest hash>"},
  "pack": {"id": "PN-NativeIdentity", "sha256": "<archive hash>", "profile": "identity", "options": {}},
  "device": {"model": "<observed>", "android": "<build>", "gpu": "<observed>", "driver": "<observed>"},
  "settings": {"world_pixels": null, "display_pixels": null, "render_distance": null},
  "tests": [{"id": "native_identity_pixels", "status": "not_run", "evidence": []}],
  "limitations": ["Replace placeholders with observations; never publish them as measurements."]
}
```

Results use `pass`, `fail`, `not_run` or `unavailable`, with exact commands, expected/observed behavior and evidence paths. Attach build/test logs, compatibility reports, capability report, resource ledger, reference/candidate images and timing traces as appropriate. A release can state that it builds while its Android gate remains `not_run`; it cannot state that it renders correctly without that evidence. Protected/working branch changes remain outside this test workflow; development occurs on isolated milestone branches.

## Source basis

- Existing [source-loader test](../shader-engine/tests/NativePackSourceTest.java), [test runner](../shader-engine/tests/test_native_pack_source.sh) and [build definition](../shader-engine/build.gradle).
- VulkanMod Android pinned source: [ShaderLoadUtil](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/shader/ShaderLoadUtil.java), [PipelineConfigs](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/shader/PipelineConfigs.java), [SpirvCompiler](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/shader/SpirvCompiler.java), [Renderer](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/Renderer.java).
- Iris 1.21.11 pinned source: [IncludeGraph](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/shaderpack/include/IncludeGraph.java), [RenderTargets](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/targets/RenderTargets.java); Vitrail [target schedule](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/main/java/dev/vitrail/pack/target/TargetSchedule.java).
- Bedrock primary schema evidence: [texture sets](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Reference/Content/TextureSetsReference/TextureSetsConcepts/TextureSetsIntroduction.md), [keyframes](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/KeyFrameJSONSyntax.md), [biome application](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/BiomeCustomization.md). Mojang samples are inspection references, not a license to redistribute their assets as fixtures.
