# PrismaNative architecture audit

Status: proposal for review, 2026-10-30. This change contains documentation only. Nothing in this document establishes Android rendering compatibility or a measured performance result.

## Decision

The project is realistic as a **native Vulkan forward engine with progressively tested compatibility frontends**. A universal, unchanged OpenGL shader-pack loader is not a realistic first deliverable. Translation must reproduce the renderer's inputs, outputs, state and scheduling as well as the shader language. Bedrock conversion is primarily resource/material and artistic-parameter conversion; it cannot reproduce unspecified RenderDragon internals.

Keep VulkanMod as device, chunk renderer, command submission and presentation owner. Put a narrow, versioned adapter around its internal interfaces. Feed that adapter one typed program/material/render-graph model from three independent sources: native PrismaNative packs, a declared PC GLSL subset, and converted Bedrock resources. Do not run Iris alongside VulkanMod as the integration strategy, introduce an OpenGL translation renderer, or replace the main pass globally without an audited world/UI boundary.

Native support should advance even when a PC pack requires unavailable MRT or attributes. Report such a pack's unmet requirements explicitly. The first working engine must affect scene rendering and own resources correctly; a final colour filter does not meet this project's goal.

## Inspected baseline and evidence

Repository: [`ajaykumarakm2006-coder/-pad7-zalith-build.`](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build.) — the terminal period is part of its name. Audited shader branch `pad7/prismanative-v03`, commit [`3c24b3fcc6bffb90280d40f1db8a7f31da2144c8`](https://github.com/ajaykumarakm2006-coder/-pad7-zalith-build./tree/3c24b3fcc6bffb90280d40f1db8a7f31da2144c8). Architecture work is isolated on `pad7/prismanative-architecture-audit`, based on that commit. Launcher branches are outside this work.

The tree contains three production Java classes, two mod metadata files, Gradle configuration, a small Java/shell test, a Python sample generator and shader templates under `shader-engine/`. `releases/` contains a prototype JAR and two native sample ZIPs. There is no checked-in Gradle wrapper, CI workflow, renderer compile dependency, Java-pack frontend, Bedrock importer, UI, graph, shadow renderer or resource manager. No `AGENTS.md` was found in the checkout.

| Source examined | Immutable revision | Relevant evidence |
| --- | --- | --- |
| VulkanMod Android, Endiq fork | `6339b8928c67707816360690460202a1122d0a25` | [PipelineManager](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/shader/PipelineManager.java), [WorldRenderer](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/chunk/WorldRenderer.java), [SpirvCompiler](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/shader/SpirvCompiler.java) |
| VulkanMod Android released `Vul` tag | `a43c82539b07ce52f98b172c1d0eb3aea31bac4d` | [Release](https://github.com/Endiq-jar/VulkanMod-Android/releases/tag/Vul); differs from current main. Device-side saved profile snapshot matches its published JAR digest; live launcher selection remains unverified. |
| Iris target-matching `1.21.11` | `0a1fcaae55099356bf53410b4f5302753edb0ffc` | [ProgramSet](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/shaderpack/programs/ProgramSet.java), [TransformPatcher](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/pipeline/transform/TransformPatcher.java), [RenderTargets](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/targets/RenderTargets.java) |
| Iris current default `26.1` | `bff1e69cb6c5519d8745784aa9c8b92984de67e7` | Current source/dependency cross-check; do not use its game integration for 1.21.11. |
| Vitrail, `avpbynf/vitrail-shaders` | `7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e` | [ProgramTranslator](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/main/java/dev/vitrail/glsl/ProgramTranslator.java), [TargetSchedule](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/main/java/dev/vitrail/pack/target/TargetSchedule.java), [GlslCompilerMixin](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/mc26.2/java/dev/vitrail/mixin/GlslCompilerMixin.java) |
| Microsoft Bedrock creator documentation | `1ee68c332206196f4fa177c32b55a0f5dad54354` | [Vibrant Visuals resource packs](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/VVResourcePacks.md), versioned feature sources in [compatibility matrix](COMPATIBILITY_MATRIX.md) |

VulkanMod's release metadata advertises SHA-256 `36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977` for `VulkanMod-Android-0.6.8+1.21.11-dev-android.jar`. The source pairs relevant to the prototype were compared at release and main; that does not establish binary or full-renderer equivalence. The older `shindozk/VulkanMod-Android-ARM64` tree targets an exploded 1.21.5 artifact and must not be used as the 1.21.11 ABI specification.

### Read-only device evidence

Desktop Commander exposed a connected Termux device during the audit. Read-only commands reported model `2410CRP4CI`, Android `16`, ABI `arm64-v8a`. No Minecraft launch, build, native compilation or GPU test was performed there; no device source, artifact or profile was changed. Under `/data/data/com.termux/files/home/Pad7Dev/`:

| Observed file/state | Computed identity / implication |
| --- | --- |
| `incoming/current-profile/VulkanMod-current.jar` | SHA-256 `36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977`; metadata `0.6.8+1.21.11-dev-android`, matches public release digest. This is a saved snapshot, not proof of the currently selected launcher profile. |
| `source/VulkanMod-Android/build/libs/VulkanMod-Android-0.6.8+1.21.11-pad7-recovery-retry8.jar` | SHA-256 `429fff6eb65969c4a30bda97f58f8604472afea904f96c6ff457f8a115edf171`; distinct local recovery build. Do not confuse it with the release or install it as part of this audit. |
| `source/VulkanMod-Android/` | HEAD `6339b89`, branch `pad7-surface-recovery-retry1`, with existing uncommitted renderer/pipeline/terrain changes and added SurfaceRecovery/SPIRVUtils. Preserve the entire tree and diffs; public HEAD alone does not describe it. |
| Both inspected VulkanMod JARs | Contain arm32/arm64 shaderc and VMA `.so` entries. No directly bundled spvc `.so` entry was found. Actual launcher-provided native availability is still untested. |
| `releases/PrismaNativeEngine-v0.3-alpha.jar` | SHA-256 `4a9b943e60373c72f1347b3f7ed98e2aa2775df0e6824b26214c9e4abd7da583`, identical to repository release. Device NativePackSource and ShaderLoadMixin source hashes also match the checkout. |
| `source/PrismaNativeEngine/gradle/wrapper/gradle-wrapper.properties`, `logs/prismanative-v03-gradle.log` | Device wrapper uses Gradle 9.2.1; saved log says BUILD SUCCESSFUL, `test NO-SOURCE`. Wrapper is absent from Git. This corroborates a historical build, not a rerun or shader test. |

These observations narrow provenance but do not close M0. Its first step must establish the **live selected** renderer/native set and retain the existing local recovery changes. Future shader work must use a clean isolated checkout rather than modifying that dirty renderer tree.

## Prototype audit

| Existing file/component | Preserve/reuse | Defects, assumptions and missing proof |
| --- | --- | --- |
| `shader-engine/src/main/java/org/pad7/prismanative/NativePackSource.java` | Read-only opt-in config, immutable snapshot, explicit two-stage scope, bounded expanded reads (8 KiB manifest, 256 KiB/stage), real-path checks and ZIP closing. Keep `format=1,target=vulkanmod-terrain` as a legacy dialect. | No syntax, reflection, pipeline or resource validation. One-time static snapshot prevents reload and cross-profile reinitialization. Only selected ZIP entries are examined; no whole-archive count/size/duplicate policy. UTF-8 decoder replaces malformed sequences. Malformed Properties Unicode escapes can throw `IllegalArgumentException`, outside its IOException/SecurityException catch. A leading blank before `#version` passes validation but macro injection after the first physical line can place defines before `#version`. These need explicit regression tests. |
| `.../mixin/ShaderLoadMixin.java` | Exact three-argument JVM descriptor, `remap=false`, restricted source replacement. It agrees with inspected upstream method, unlike a name-only overload match. | RETURN injection occurs before upstream shaderc runs; it cannot catch compile/link/driver errors. Original sources still load first. Path `contains` checks are not backend identity validation. Macro grammar accepts `NAME`/`NAME=value`, but upstream supplies raw GLSL define text and can use `NAME value`; future valid defines could be silently dropped. No binding ABI validation. |
| `.../PrismaNativeMod.java` | Fabric client entrypoint and game-directory isolation. | It does not prove VulkanMod initialization ordering; source interception can call lazy initialization earlier. No engine lifecycle or recovery state. |
| `src/main/resources/prismanative.mixins.json`, `fabric.mod.json` | Client-only Java 21/game 1.21.11 declarations. | Mixin is `required=true`, `defaultRequire=1`, while VulkanMod dependency is `*`. A method change can fail class transformation even with effects disabled. Java compilation never resolves the string mixin target. Gate known ABI before applying optional hooks, and provide stock-renderer startup on mismatch. |
| `samples/build_samples.py`, `samples/templates/*` | Known narrow fixtures preserving packed lightmap, alpha cutout, fade and fog. Generator asserts substitution anchors. | Samples add local-light tint only, not new illumination/shadows/water. They depend on VulkanMod includes outside ZIPs. `COMPRESSED_VERTEX` is hardcoded. Generated ZIP timestamps are not deterministic. Template attribution says Apache-2.0; upstream includes conflicting README/retained licenses, so trace per-file provenance before redistributing modified shaders. |
| `tests/NativePackSourceTest.java`, `tests/test_native_pack_source.sh` | Standalone loader tests with a new JVM per configuration; correct for static snapshot. | Only missing-config, valid Natural ZIP and invalid-path cases plus scope/single-macro checks. WarmTorch, compile errors, malformed properties/ZIP, limits, includes, descriptor ABI and rendering are untested. |
| `build.gradle`, `gradle.properties`, `settings.gradle` | Java 21, official Mojang mappings, exact Minecraft target, client mod layout. | Loom `1.14-SNAPSHOT` is unpinned; README cites local Loom1.14.10 success but wrapper/tool distribution is absent. No compileOnly pinned VulkanMod artifact or ABI verification. No shader tool/native test, dependency verification, source/JAR provenance or reproducible build proof. |

The existing shell test was exercised in a scratch copy: sample generation passed and the three JVM cases passed using the host compiler module with a documented source/target 21 shim (host lacks `javac` and `ct.sym`). The unmodified `--release 21` invocation failed in this environment. No Gradle, shaderc, SPIR-V, Minecraft or Android test ran during this audit; read-only device inspection and the saved build log are separate evidence. See [testing strategy](TESTING_STRATEGY.md).

## VulkanMod integration contract

All paths here are upstream `src/main/java/net/vulkanmod/`, at the pinned Endiq revision. These are internal seams, not a guaranteed stable plugin API.

1. **Terrain pipeline:** `render/shader/PipelineManager.setShaderGetter(Function<TerrainRenderType,GraphicsPipeline>)` provides reversible selection. `Pipeline.Builder` accepts `setShaderSrc`, `setShaderSpirv`, config, UBOs and descriptors. Do not intercept stock source creation once a separately validated candidate is available. Preserve default getter behavior; there is a setter but no public getter for the original function, so cooperate with upstream or explicitly reject conflicting pipeline owners. Initialization resets the getter.
2. **Draw ABI:** `render/chunk/WorldRenderer.renderSectionLayer` rebinds the main target and hardcodes `pipeline.getUBO(2)` for SectionData. A new matrix/shader alone cannot redirect geometry into a shadow or offscreen pass. Terrain shadow replay needs a target-aware draw seam and light-frustum caster list, retaining VulkanMod batching.
3. **Terrain data:** `render/vertex/CustomVertexFormat.COMPRESSED_TERRAIN` is 16 bytes: short4 position/packed light, ushort2 UV, uint colour. UBO0 has MVP/CurrentTime, UBO1 fog/alpha/texture data, UBO2 4096-byte section offsets/fades, push constant ModelOffset; atlas binding3 and lightmap binding4. Inspect actual byte types/offsets: `PipelineConfigs` names TextureSize as vec2 while GLSL declares ivec2 and supplier writes integers. Sizes alone do not prove type correctness. No normals, tangents, IDs, velocity or mid-UV are provided.
4. **Other families:** `render/engine/VkGpuDevice` compiles Minecraft RenderPipeline programs through a separate shaderc/reflection path; `VkRenderPass.setPipeline` receives pipeline identity and draw bindings. Clouds have a third path: [`render/sky/CloudRenderer`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/sky/CloudRenderer.java) obtains `PipelineManager.getCloudsPipeline()` and binds its VBO directly, so the generic hook cannot cover clouds. Add an explicit world-family classifier and the separate cloud seam for terrain, entities/block entities, particles, water/translucency, sky, clouds and weather. Exclude GUI, menus, map/screens and overlays deliberately. Hand treatment/depth snapshots need their own documented policy.
5. **Frame ownership:** `vulkan/Renderer` owns frame fences, command buffers, begin/end, resize and presentation. Use its current graphics queue; no second device/swapchain. `MainPass`/`Renderer.setMainPass` is a global lifecycle seam, not a proven world-only hook. M2 must identify exact Minecraft world-before-UI sites and regression-test them before any decorator activates.
6. **Resources:** `Framebuffer`, `RenderPass` and `GraphicsPipeline` currently encode one colour attachment. MRT requires a separate coordinated backend extension, including per-attachment blends/formats/cache keys, not a serial rerender of the whole world. Depth-only shadow helpers also need examination. `Pipeline` currently creates one descriptor set, descriptor count=1 per binding, and indexes a compact binding array by binding number: use dense bindings or explicitly lower/reject sparse layouts and arrays until that helper is extended. Existing `VulkanImage.transitionImageLayout` does not model same-layout hazards. Use one shared image-state authority. `Renderer.beginRenderPass` compares framebuffer identity only; explicitly end the scope before changing load/store/pass semantics on the same framebuffer.

Source-level compiler risks are concrete: `SpirvCompiler` passes a shaderc environment-version constant in the target-environment argument, returns MemoryStack-backed include results past stack scope, uses global mutable compiler options, and has `shaderc_result_release` commented out. Treat these as native-test blockers and isolate/fix through a narrowly reviewed upstream patch or owned compiler adapter; do not characterize them as observed device crashes. Android shaderc/VMA binaries exist in the source tree, but ARM64 Android SPIRV-Cross availability is unverified. Desktop `natives-linux-arm64` is not automatically Android Bionic-compatible.

## Modules and proposed source layout

Keep one Fabric deliverable and one initial backend. These are Java package boundaries under `shader-engine/src/main/java/org/pad7/prismanative/`, **proposed files, not implemented classes**. Split Gradle modules only when a boundary needs independent tooling or dependency isolation.

| Package / principal proposed files | Contract and ownership |
| --- | --- |
| `api/{EngineCapabilities,ProgramSpec,MaterialSpec,FrameContext}.java` | Versioned backend-neutral immutable types; logical resource IDs and explicit stage/format requirements. No Minecraft/Vulkan handles in frontend models. |
| `backend/RendererBackend.java`, `backend/vulkanmod/{VulkanModBackend,VulkanModAbi,WorldRenderHooks}.java` | Sole bridge to pinned internal APIs. Capability discovery, world event boundaries, categorized draws, real pipeline realization, fenced retirement; renderer remains owner. Future backend implementations use this contract when needed. |
| `pack/{PackSource,PackManifest,NativePackLoader,PackCatalog}.java` | Bounded ZIP/directory virtual filesystem, pack hashes/dependencies/dialects. Legacy NativePackSource remains usable until migrated and tested. |
| `glsl/{IncludeResolver,PackPreprocessor,JavaPackParser,ProgramTranslator,UniformCatalog}.java` | Option-aware preprocess and stage-pair translation into ProgramSpec and graph requests; source maps and structured unsupported-feature diagnostics. |
| `compiler/{ShaderCompiler,ShadercCompiler,SpirvContract,ShaderCache}.java` | GLSL-to-SPIR-V ownership, target environment, reflection and compiler logs. SPIR-V is the native output, not an intermediate back to OpenGL. |
| `rendergraph/{RenderGraph,GraphCompiler,PassScheduler,ResourceUse}.java` | Logical passes, versions, ordering, liveness, barriers, attachments, load/store, depth snapshots, target flipping and history. No pack parsing. |
| `resource/{ResourceManager,DescriptorArena,UniformArena,RetirementQueue}.java` | Images/views/samplers, per-frame descriptors/UBO alignment, generations and budget accounting coordinated with renderer fences. |
| `material/{MaterialRegistry,TextureAtlasAdapter,VertexDataPlan}.java` | Linear/sRGB policy, albedo/normal/MERS/material IDs, atlas mip/borders, chunk upload ABI and family-specific data availability. |
| `bedrock/{BedrockImporter,SchemaReaders,ResourceMapping,CompatibilityReport}.java` | Resource-module import, version normalization, known identifier/UV/biome mappings and per-feature conversion report. No behavior/scripts/world installation. |
| `settings/{EngineSettings,ShaderOptions,QualityProfile,SettingsStore}.java`, `ui/{ShaderScreen,PackDetailsScreen}.java` | Stable pack identity, profiles, pending vs active options, atomic mod-owned persistence and in-game management. No input handlers or HUD modifications. |
| `performance/{ResolutionController,QualityController,LightSelector}.java`, `metrics/{FrameMetrics,ThermalMonitor}.java` | Bounded native-effect adaptation driven by measured frame/thermal data; no silent deletion of required PC-pack semantics. |
| `effects/{BuiltinPreset,SunShadowPass,WaterMaterial,Atmosphere}.java`, `engine/{EngineSession,ReloadTransaction,RecoveryJournal}.java` | Original visual implementation; lifecycle coordinating immutable pack generations and recoverability. |

```mermaid
flowchart LR
  Native[Native Vulkan packs] --> Pack[Pack source and metadata]
  Java[PC shader packs] --> GLSL[Preprocess and semantic translation]
  Bedrock[Bedrock resources] --> Import[Schema and material conversion]
  Pack --> IR[Program and material specifications]
  GLSL --> IR
  Import --> IR
  Settings[Options and profiles] --> IR
  IR --> Graph[Graph and binding compiler]
  Graph --> Compiler[shaderc and SPIR-V validation]
  Compiler --> Backend[VulkanMod adapter]
  Graph --> Resources[Resources and descriptors]
  Resources --> Backend
  Backend --> Renderer[VulkanMod device, draws and presentation]
  Metrics[Performance and thermal metrics] --> Settings
```

### Program and material contracts

`ProgramSpec` identifies family/pass, vertex+fragment stages, required attributes, descriptor set/binding/type/count, std140 layouts, push constants, output attachment routing, formats, raster/depth/blend state, source provenance and feature requirements. Its logical descriptor model can be broader than the initial backend: binding planning must lower to the actual one-set/dense/count=1 contract or reject unmet requirements. Programs have explicit fallback resolution; mandatory unsupported data is an error, not zero-filled uniforms. Keep frame/tick/draw update frequencies in UniformCatalog. OpenGL-to-Vulkan projection Z/Y, front-face, viewport/texture origin and gl_FragCoord rules must have exactly one owner and fixtures; native shaders already following Vulkan conventions must not be converted twice.

`MaterialSpec` carries albedo/opacity, data-map interpretation, normal orientation, roughness/metalness/emission/subsurface intent, UV/animation mapping, alpha mode and source provenance. Converting texture data does not prove that every Java mesh has a valid tangent basis. Flat derivative normals are useful for an original opaque native effect but are an approximation, not replacement Iris vertex attributes or general tangent-space PBR.

Iris supplies lessons in fallback programs, grouped AST transforms, uniform update timing and main/alternate target ownership. Vitrail supplies a translator/program model and whole-frame target schedule. Its current compiler intentionally delegates descriptor/location remapping to newer Minecraft's native Vulkan compiler, which PrismaNative does not have. Shaderc/glslang compiles Vulkan GLSL; it does not synthesize either project's rendering semantics. Parser/library reuse and license constraints are detailed in [COMPATIBILITY_MATRIX.md](COMPATIBILITY_MATRIX.md).

### Initial graph and lifetime model

Start with single-colour forward rendering, not a desktop G-buffer. Conceptual M2–M4 sequence:

1. Optional sun shadow casters (M4; independently culled, alpha parity).
2. World sky/opaque/cutout/entity draws into the world colour/depth sequence.
3. Opaque depth/colour snapshot **only when a declared consumer needs it**, then water/translucent/particles/weather in proven Minecraft order. A snapshot is a logical read version; compiler may alias/reuse only with evidence that values/lifetimes permit it.
4. One combined tone-map/resolve/upscale into the original main target if offscreen rendering/linear HDR requires it. Elide it when direct forward output suffices. Avoid duplicate post-process chains.
5. Original UI/HUD/overlays at original resolution, with their existing state and order. The world-hand placement must be explicitly tested rather than assumed.

This describes resource dependencies, not a requirement for one command render pass per family. Preserve a rendering scope across compatible draws to reduce tile store/load. Current main-target rebinds must be adapted before this graph can govern terrain.

Graph compile checks read-before-write, missing producers, illegal feedback, clear/load/history definitions, attachment compatibility, feature limits and resource budgets. Track reads/writes by image subresource, stage, access and layout, even when layout is unchanged. Start on the graphics queue with ordinary barriers. Do not assume synchronization2, timeline semaphores, storage images or descriptor indexing were enabled on the existing logical device.

Transient image reuse requires nonoverlapping GPU lifetimes and compatible allocation constraints; start with pooling by dimensions/format/usage rather than aggressive Vulkan memory aliasing. Any resource shared across frame slots requires explicit ordering; otherwise allocate per slot. Preserve pack history across frames and clear on resize, camera discontinuity or reload according to a declared policy. PC target flips are graph versions with scheduled read/write halves, not mutable globals during a draw.

`UniformArena` obeys minUniformBufferOffsetAlignment, noncoherent atom sizes/flushes and per-frame fence ownership. `DescriptorArena` separates persistent material descriptors from frame-slot descriptors; do not update an in-flight set. `RetirementQueue` records last submitted uses across all frame slots, coordinating VulkanMod MemoryManager rather than calling GraphicsPipeline.cleanUp immediately. Resize/swapchain recreation invalidates attachment-dependent pipelines and graph resources together.

### Transactional activation and recovery

State machine: `OFF -> LOADING -> VALIDATING -> READY -> ACTIVE`; failed candidate goes to `FAILED` while previous generation remains active. CPU archive/preprocess/translation work can be asynchronous and cancellable. Compiler concurrency requires owned compiler/options/callback lifetimes or a serialized queue. Vulkan handle creation/recording/activation occurs in the renderer's supported thread/lifecycle.

Before commit: validate whole stage pairs, reflection, resource graph, known pipeline-state variants and actual VkPipeline creation. Compile both stages before allocating Vulkan handles. VulkanMod's GraphicsPipeline constructor creates layouts before shader modules and lacks exception unwind; a failed constructor may never return an object to clean up. Use exception-safe staged creation/owned allocation scope, with a small backend patch if necessary, and test each partial failure. VulkanMod lazily creates state variants; module creation is insufficient. Unknown variants must have a safe pre-draw creation/failure path. At a frame boundary install the new generation, atomically update active settings, then fence-retire old generations. Keep stock shaders available independently of the source override. Cancellation or failure closes every candidate resource.

Write an atomic mod-owned activation journal before risky activation, clear after a documented probation period. A launch with an incomplete journal uses stock rendering and shows the report in the shader settings screen. Manual recovery keeps `enabled=false` and removing the PrismaNative JAR viable. A required Mixin failing before entrypoint cannot be fixed by the journal: M0 ABI-gated optional hooks are necessary. A native crash/device loss cannot reliably recover in-process; promise safe next-start behavior, not a catch-all GPU sandbox. A persistent hang may still require stopping the game process manually.

### Settings and management contract

Use an additional shader settings screen from video settings; retain gameplay, input handling and HUD behavior. It must provide catalog/ZIP import and removal, enable/disable, native/PC/Bedrock classification, compatibility details, options/profile screens, Performance/Balanced/Quality presets, actual internal dimensions/resolution scale, shadow/lighting/water controls, reload and compiler diagnostics. Show CPU/GPU frame time, memory and thermal state within this screen; do not add a gameplay HUD overlay. Disable or explain controls for absent capabilities.

Options affecting generated source/layout require a transaction; runtime scalar changes can update the appropriate frame uniform without a rebuild. Persist options by content hash plus stable pack identity; invalidate stale definitions on pack replacement. ZIP import uses file selection/copy from user-accessible files into the existing profile shaderpacks location or mod cache. Java desktop-style file pickers and Android Storage Access Framework access must be capability-probed; manual copying is a supported fallback. No launcher changes/root permission are assumed. Deletion affects only explicitly selected pack/cache files, never worlds.

## Minimum viable working rendering engine

M0–M3 establish the first engine acceptance gate: exact tested renderer artifact; guarded backend; transactional native pack pipeline; one-colour world graph with correct depth/resource retirement; terrain and explicit world-family routing; renderer-safe disable/reload; native scene lighting/water classification and original UI unaffected. It must render diagnostic and original native scene packs on the Pad 7, survive reload/resize/background cycles, and publish CPU/GPU/memory measurements. It need not yet support PC packs, Bedrock packs, PBR, SSR or sun shadows. Those missing features must be visible. M4 adds the first shadowed original visual preset. M1 alone is a safer prototype, not the completed MVP.

## Main risks and alternatives

| Risk / blocker | Preferred response | Alternative and cost |
| --- | --- | --- |
| Installed renderer/native ABI unknown | M0 hashes + bytecode/signature and native smoke tests | Pin and build a minimally patched renderer artifact in a separate shader-backend branch; do not overwrite launcher working branches. |
| Missing compiler ownership/native libraries | Reuse loaded LWJGL with owned compiler lifecycle and tested Android libraries | Built-in precompiled SPIR-V avoids some startup work; cannot replace runtime pack-option compilation or fix generic renderer reflection. |
| No stable world/UI/target seam | Small explicit upstream hook, draw classification and target override | Scoped mixins pinned to bytecode can bridge temporarily; broad MainPass replacement risks HUD/order correctness. |
| Missing normals/IDs/TBN | Measured chunk sidecar or expanded format, safe rebuild and retained batching | Restrict native effects/PC subset. Derivative normals only for declared approximations; do not fake full support. |
| Single-colour backend | Native forward path first; separate MRT extension | Reject MRT-required packs. Serial geometry rerender is expensive and can break order. |
| Desktop semantics exceed mobile budget | Advertised native profiles and exact PC pack/profile gates | User-selected documented degraded mode; never silently drop required passes/formats. |
| Bedrock resource/biome/UV mismatch | Explicit mappings and versioned schema normalization | Partial visual conversion with per-asset report; no binary RenderDragon translation. |
| Third-party provenance/licenses | Component inventory and notices before reuse/distribution | Implement documented contracts independently and use original fixtures. No proprietary Prizma source/assets. |

Recommended order and file-by-file acceptance contracts are in [IMPLEMENTATION_ROADMAP.md](IMPLEMENTATION_ROADMAP.md). Device budgets are in [ANDROID_OPTIMIZATION.md](ANDROID_OPTIMIZATION.md); art direction and comparison limits are in [PRIZMA_VISUAL_PRESET.md](PRIZMA_VISUAL_PRESET.md).
