# Implementation roadmap

Status: architecture proposal, 2026-10-30. **No implementation milestone below is completed by this documentation change.** Approval of the architecture precedes coding. A milestone is accepted only with its stated artifact and evidence; a successful Gradle build alone never closes a rendering gate.

## Workflow and sequencing

Base shader work on audited `pad7/prismanative-v03` commit `3c24b3fcc6bffb90280d40f1db8a7f31da2144c8`, then the reviewed architecture commit. Use isolated `pad7/prismanative-m0-*`, `...-m1-*` branches or worktrees. No launcher source/branches, gameplay, controls, input, HUD layout or world changes. Read-only Termux inspection found an existing dirty `Pad7Dev/source/VulkanMod-Android` recovery worktree and separate saved release/recovery JARs; preserve them and use a clean checkout. Identify which renderer is actually selected, rather than inferring it from build output names. A required renderer patch lives in a separate `pad7/prismanative-backend-*` workstream against the pinned VulkanMod source; it is not a launcher rewrite or a silent replacement JAR.

For each coherent change: implement its declared scope, build with the pinned toolchain, run applicable contract tests, fix failures, identify remaining GPU unknowns, publish artifact hashes and an evidence report, then review before the next rendering scope. Retain working legacy packs and stock rendering. Do not delete features or skip required tests to obtain a green build. A milestone can have small PRs; each PR must preserve the previous accepted path and can be reverted independently.

```mermaid
flowchart LR
  M0[M0 ABI and toolchain] --> M1[M1 Native transactions]
  M1 --> M2[M2 Graph and world/UI]
  M2 --> M3[M3 Families and material data]
  M3 --> M4[M4 Shadows and original preset]
  M2 --> M5[M5 Shader management]
  M4 --> M5
  M3 --> M6[M6 PC frontend subset]
  M5 --> M6
  M6 --> M7[M7 MRT and PC multipass]
  M4 -. PC shadows .-> M7
  M3 --> M8[M8 Bedrock conversion]
  M4 --> M8
  M5 --> M8
  M4 --> M9[M9 Measured Android profiles]
  M5 --> M9
```

M5 scaffolding can begin after M2, but full acceptance with preset quality controls needs M4. M5 is needed before broadly distributing user-selected experimental packs. M8 parsing/data tests may proceed early without claiming converted appearance. M7 PC shadows additionally depend on M4; M7 PBR additionally depends on M3's validated material ABI. M9 tunes the native preset first and records separate results for any later PC/Bedrock packs. Advanced compute/SSBO, geometry/tessellation, volumetrics, GI and broad pack support are separate future proposals, not hidden acceptance requirements of M9.

All paths below are relative to repository root. For brevity `J = shader-engine/src/main/java/org/pad7/prismanative`, `R = shader-engine/src/main/resources`, `T = shader-engine/src/test/java/org/pad7/prismanative`. Paths using these prefixes expand literally. Existing files are identified; other files are proposed. Test fixture names below are contracts for original diagnostic packs, not claims those ZIPs already exist. See [TESTING_STRATEGY.md](TESTING_STRATEGY.md) for the canonical corpus and reporting format.

## M0 — Reproducible build, artifact identity and safe backend gating

**First concrete coding milestone after approval.** It should produce a guarded, observable version of v0.3 with identical intended visual behavior. It does not begin GLSL translation or a new shading effect.

**Files/components**

- Existing `shader-engine/{build.gradle,settings.gradle,gradle.properties}`; add `shader-engine/gradlew`, `gradlew.bat`, `gradle/wrapper/{gradle-wrapper.properties,gradle-wrapper.jar}`, dependency verification/lock metadata and `gradle/vulkanmod.lock.json` under that project.
- Existing `J/PrismaNativeMod.java`, `J/mixin/ShaderLoadMixin.java`, `R/{fabric.mod.json,prismanative.mixins.json}`; proposed `J/backend/vulkanmod/{VulkanModAbi,VulkanModMixinPlugin}.java`, `J/diagnostics/EnvironmentReport.java`.
- `T/backend/VulkanModAbiTest.java`, `shader-engine/tools/native-smoke/`, `.github/workflows/shader-engine-checks.yml`, `shader-engine/THIRD_PARTY_NOTICES.md`, `docs/validation/M0.md`.

**Dependencies:** reviewed architecture; exact installed renderer JAR and selected Zalith/LWJGL native artifacts identified by hash, not just version string. Pin a real published Loom/compatible Gradle pair after verifying resolution; do not invent versions or commit external credentials. Compile against a legally available pinned VulkanMod artifact with verification; do not commit Minecraft binaries.

**Features:** make build commands work from a fresh Java 21 checkout; record Minecraft/loader/mappings/mod/JAR/native provenance. Verify exact ShaderLoadUtil descriptor and expected terrain config/vertex ABI using bytecode/ASM without eagerly initializing renderer classes. An IMixinConfigPlugin (or upstream optional-hook equivalent) skips incompatible PrismaNative hooks before required injection fails. In supported mode retain the old source loader; in unsupported mode show/report PrismaNative unavailable and allow stock VulkanMod startup. Native compiler/reflection smoke tools remain explicit developer tests, not arbitrary shader compilation during every normal startup.

**Difficulties:** metadata initialization ordering, mappings/remapping and version-vs-hash distinction; user builds may differ despite identical version; classloader access to nested native libraries; the upstream shaderc argument/include-lifetime issues may prevent certification. If they do, report/fix through a small separate backend/compiler patch before claiming M1 readiness. PrismaNative gating cannot repair a VulkanMod startup failure unrelated to its own hooks. Inventory upstream mixed license notices before distribution.

**Acceptance tests:** clean build/test on documented Java 21 toolchain; ABI fixture with supported method matches and deliberately altered signature is rejected before mixin application; effects disabled and unsupported-ABI paths avoid overriding sources; existing loader fixtures remain passing; installed-JAR digest, sources and natives produce a complete environment report. Native diagnostic compiles minimal vertex/fragment, an include, an intentional error and a reflection query, releasing all results. Distinguish failures from missing test tools.

**Expected artifact:** `PrismaNativeEngine-0.3.1-audit.jar` (proposed name), source/build checksum manifest, host test report, `environment-report.json`, native smoke report and third-party inventory. Version/name is assigned by implementation, not a preexisting release.

**Real Android GPU testing:** stock/off-mode startup and original two sample ZIPs on the exact Pad7 Android 16/Java 21/launcher profile; actual shaderc/SPIRV-Cross native load, include/error paths and pipeline creation. Without these, M0 may be host-complete but backend remains **uncertified** and M1 release blocked.

## M1 — Transactional native terrain program activation

**Files/components:** retain/adapt `J/NativePackSource.java`; add minimal `J/api/{ProgramSpec,EngineCapabilities}.java` and `J/backend/RendererBackend.java` contracts, `J/pack/{PackSource,PackManifest,NativePackLoader}.java`, `J/compiler/{ShaderCompiler,ShadercCompiler,SpirvContract,ShaderCache}.java`, `J/engine/{EngineSession,ReloadTransaction,RecoveryJournal}.java`, `J/backend/vulkanmod/VulkanModBackend.java`, `J/resource/RetirementQueue.java`. Narrow or disable existing source injection for managed mode, never execute both ownership paths. `T/{pack,compiler,engine}/`, original native-ABI and invalid-shader fixtures in `shader-engine/src/test/resources/packs/`.

**Dependencies:** M0 certified ABI/native set; known renderer-owned frame lifecycle, compiler ownership fix/adapter and legally selected reflection method. Preserve `format=1,target=vulkanmod-terrain` through an explicit legacy adapter; introduce versioned native ProgramSpec without silently relabeling old packs.

**Features:** load both stages and include DAG; hash source/options/compiler environment; compile/reflect full pair before allocating Vulkan handles, validate vertex/UBO/push/sampler/output contract and create candidate terrain pipeline. Initial backend layout is one descriptor set with dense bindings and descriptorCount=1; lower declarations to it where semantics permit, otherwise reject. Preserve SectionData binding2, lightmap/atlas and all chunk fade/cutout/fog paths. Atomically select candidate through the terrain getter after initialization; failed candidate retains previous/stock pipeline. Expose reload through an internal developer command/task until M5. Retire resources after all prior submitted uses, not immediate cleanup. Add persistent pending-activation journal, with stock mode on incomplete next launch.

**Difficulties:** compiler global state/native lifetimes; renderer lazy graphics-state variants; default getter has no public getter and other mods may own it; renderer init resets it; direct/early-Z paths may bypass the selected getter. Legacy samples require light.glsl/fog.glsl: provide a pinned, allowlisted backend include namespace through PackSource, not arbitrary filesystem/classpath access. GraphicsPipeline constructor allocates layouts before modules without exception unwind; require staged creation/owned allocation scope, with a small reviewed backend patch if needed, since cleanup cannot rely on a constructor returning. Observe all used paths and precreate relevant pipeline state variants before commit or safely intercept first use before drawing. Do not bundle a second LWJGL runtime.

**Acceptance tests:** identity native pair matches stock scene diagnostics; both v0.3 ZIPs still load with allowlisted includes; invalid syntax, missing include, incompatible binding/UBO size/output and canceled job never replace active generation. Inject failure after each layout/module/descriptor handle creation and prove all prior candidate allocations release exactly once, even when construction throws. Forced reload failure/cold-warm caches give identical contracts. Repeated success/failure reloads keep shaderc/native allocations bounded. Simulate interrupted activation journal; next launch selects stock. Disabled path works independently from broken candidate source.

**Expected artifact:** experimental Fabric JAR, native identity/legacy fixture ZIPs, compiler/reflection logs, transaction tests and `docs/validation/M1.md` with hashes. No external-pack support label.

**Real Android GPU testing:** actual lazy pipeline variants for solid/cutout/translucent terrain, 2–3 actual frame slots if supported, depth/alpha/fades/chunk edges; reload under movement/resize and background/resume; memory plateau and correct old-generation retirement. A native crash may require process restart; validate next-start recovery without deliberately injecting malformed GPU machine code.

## M2 — Single-colour render graph and world/UI ownership

**Files/components:** extend M1's `J/api/{EngineCapabilities,ProgramSpec}.java` and `J/backend/RendererBackend.java`, add `J/api/FrameContext.java`, `J/rendergraph/{RenderGraph,GraphCompiler,PassScheduler,ResourceUse}.java`, `J/resource/{ResourceManager,DescriptorArena,UniformArena}.java`, `J/backend/vulkanmod/WorldRenderHooks.java`, initial `J/metrics/{FrameMetrics,GpuTimestampQueries}.java` and resource-allocation counters; lifecycle changes in VulkanModBackend; `R/assets/prismanative/shaders/internal/{identity_resolve.vsh,identity_resolve.fsh}`. `T/rendergraph/{GraphCompilerTest,HazardPlannerTest}.java`, `T/resource/ResourceLifetimeTest.java`.

**Dependencies:** M1; exact world begin/end, late world draws, hand/UI ordering and swapchain lifecycle identified from matching Minecraft/VulkanMod source and bytecode. A target-aware terrain draw hook is necessary because renderSectionLayer rebinds main target. Any backend patch must be reviewed separately against pinned renderer classes `WorldRenderer`, `Renderer`, `MainPass`, `Framebuffer`, `RenderPass`, `VulkanImage`.

**Features:** logical world colour/depth resources, one ordered forward sequence and conditional combined resolve to original main target. Explicit barriers/read/write versions/load/store and fence-aware pooled resources; frames-in-flight accounting; resize and pause/no-image paths. Add minimal nonblocking whole-world GPU timestamps, CPU intervals and resource counters now so M3/M4 cost acceptance does not depend on M9; report unsupported queries as unavailable. UI/HUD remains original-resolution stock rendering. Optional depth/colour snapshots allocated only for a declared future consumer. Do not add MRT yet.

**Difficulties:** a broad main-pass decorator affects menus/HUD/screenshots; world drawing can span different RenderPipeline paths and multiple target binds. There is no verified ready-made world-only plugin callback. VulkanMod and PrismaNative must share image-layout tracking. Same-layout hazards cannot be solved by existing transition helper alone. Renderer.beginRenderPass compares framebuffer identity only: explicitly end a scope when changing pass/load/store semantics even if the framebuffer object is unchanged. Native disabled mode must restore renderer state rather than leaving an offscreen target bound.

**Acceptance tests:** graph rejects read-before-write, invalid feedback and insufficient format/budget; barrier tests include unchanged-layout write-to-read and same-framebuffer changed load/store scope; resize invalidates attachment-dependent pipelines together. Identity offscreen mode matches direct rendering within declared colour/resolve tolerance, HUD pixels match at native resolution, no HUD resolution scaling. Trace one world rendering sequence, no duplicate scene draw/fullscreen chain. Golden command schedule verifies no extra pass when direct mode suffices. Verify timestamp availability/wrap handling and resource counters before using them for M3/M4 comparisons; if actual GPU timing is unavailable, performance acceptance remains pending, not inferred from CPU waits.

**Expected artifact:** JAR, identity-graph fixture, emitted graph/resource/hazard trace and `docs/validation/M2.md`. A fake backend can test plans; acceptance still requires real Vulkan execution.

**Real Android GPU testing:** orientation/size/swapchain recreation, screenshots, hand/GUI/menu/world transitions, underwater effects, two frame slots, depth sampling orientation and background/resume. Validation layer findings where tools permit; otherwise clearly mark validation-layer coverage absent.

## M3 — World programs and material/vertex data contract (first engine MVP)

**Files/components:** `J/backend/vulkanmod/{WorldProgramRouter,WorldRenderHooks,CloudProgramAdapter}.java`, `J/api/MaterialSpec.java`, `J/material/{MaterialRegistry,TextureAtlasAdapter,VertexDataPlan}.java`, `J/glsl/UniformCatalog.java` (shared semantics, no PC translation yet), `J/effects/{WaterMaterial,Atmosphere}.java`. Explicit upstream seam in `render/sky/CloudRenderer`/`PipelineManager` for direct cloud pipeline selection, alongside VkGpuDevice/VkRenderPass routing. Original world-family diagnostic shaders/manifest under `R/assets/prismanative/shaders/diagnostic/`; `T/{material,backend}/` contract tests.

**Dependencies:** M2; exact Minecraft RenderPipeline IDs/vertex formats and generic VulkanMod reflection path certified in M0. Choose extended terrain format versus indexed sidecar with measured chunk/upload/bandwidth cost; implement only one first. Changing shader declarations without rebuilding matching chunk data is unacceptable.

**Features:** route explicit terrain/entity/block-entity/particle/water/sky/cloud/weather programs, each with actual available inputs and stock fallback policy. Preserve render order, blend/cull/depth and vanilla effects. Capture read-only world/camera/lighting state at correct frequencies. Supply tested face normals/material IDs and UV orientation for the initial supported block set, then TBN for mapped normal maps; retain chunk batching. Add original directional lighting/analytic sky and correctly classified simple water (sky reflection/glint), not merely post tint.

**Difficulties:** each world family has distinct formats, instancing and light/overlay semantics; render mods add unknown pipelines; transparent order and alpha coverage; chunk rebuild/format changes can race uploads. Derivatives are insufficient for general tangent/material data. Preserve blindness/darkness/dimension visibility state and hand behavior. Extra visual lights must not alter actual block light/gameplay.

**Acceptance tests:** diagnostic colours identify every documented family and unknown ones remain stock/report partial coverage; asymmetric normals/material/UV patterns render correctly on all six block faces, animated atlas and entities. No shader is routed into HUD/menu/map GUI. Native scene pack has actual directional/material-dependent response, sky and water, with resize/reload/fallback still passing. Report missing families/materials rather than claim entire scene coverage. Benchmark vertex-data memory/upload/build cost against compressed stock.

**Expected artifact:** first native-engine MVP JAR, versioned native multi-program fixture ZIP, material/vertex ABI schema, screenshot suite, resource accounting and `docs/validation/M3.md`. M1 terrain-only JAR is not this MVP.

**Real Android GPU testing:** all world families in matched scenes; chunk builds during travel, cutout foliage/translucent water/glass sorting, weather/particles/overlays, material mip transitions, HUD equality, CPU/GPU cost and memory. No 60 FPS guarantee. Complex PBR families not yet tested remain unavailable.

## M4 — Directional shadows and original visual preset

**Files/components:** `J/effects/{BuiltinPreset,SunShadowPass,WaterMaterial,Atmosphere}.java`, `J/settings/QualityProfile.java`, graph shadow resource/pass and frame uniforms; authored assets under `R/assets/prismanative/presets/prisma-natural/` as enumerated in [preset document](PRIZMA_VISUAL_PRESET.md). Backend hook for light-view terrain/entity caster draw, depth-only target and compare sampler. `T/effects/ShadowPlanTest.java`, shadow diagnostic/reference fixtures.

**Dependencies:** M3, especially normals/material classification; M2 attachment/lifetime model; verified depth format and sampling capabilities. Author original assets. Obtain authorized, versioned appearance references before claiming Prizma similarity; absence does not block developing original art from the stated ten priorities.

**Features:** single stable sun shadow map first, light-frustum caster visibility and cutout parity, snapped projection/bias/small PCF. Warm sunlight, time/weather sky/sunset curves, sky-reflective water, lightmap-conditioned torches/caves, distance fog and bounded night darkness. Fuse analytic terms into scene/final passes. Optional mapped PBR uses M3 data; refraction requires actual opaque colour/depth snapshot. Do not implement SSR, volumetric ray marches, GI or dynamic light shadows here.

**Difficulties:** camera-frustum-only shadows miss offscreen casters; target-specific draw seam/rebinding; depth-only helpers may assume colour. Shadow CPU submissions and scene replay can dominate. Near/far stability, acne/peter-panning, leaf alpha coverage, sunlight leaking indoors and night visibility need moving-camera tests.

**Acceptance tests:** offscreen caster, alpha foliage, shadow-map orientation/compare and bias fixtures; sunset/day/moon/cave scenes satisfy documented art guardrails; available features match each profile. Record per-effect A/B GPU/CPU/memory deltas; reject undocumented expensive additions. Differences from references remain measured/qualified, never pixel-identical claims.

**Expected artifact:** JAR plus original `PrismaNatural` native preset pack/profile data, licenses/provenance, captures and `docs/validation/M4.md`.

**Real Android GPU testing:** moving shadows, water motion/shores/underwater, cave/night transitions, sun map sizes and caster distances, realistic draw load and sustained thermals. Quality defaults stay provisional until M9.

## M5 — In-game shader management and operational recovery

**Files/components:** `J/settings/{EngineSettings,ShaderOptions,QualityProfile,SettingsStore}.java`, `J/ui/{ShaderScreen,PackDetailsScreen,ShaderOptionsScreen,ImportFlow}.java`, `J/pack/PackCatalog.java`, existing engine transaction/journal; `R/assets/prismanative/lang/en_us.json`; tests for settings migration/selection/import/failed activation. Add a scoped video-settings entry hook; no gameplay input/HUD hook.

**Dependencies:** M2/M1 transaction/lifecycle; M4 for shadow/lighting/water feature controls. UI models may be built earlier with capabilities disabling unavailable settings. File picker capabilities must be checked on Zalith; support manual ZIP copy if no suitable picker/SAF bridge exists. No requirement to modify the launcher.

**Features:** pack list, import/management, enable/disable, explicit compatibility report, quality profiles, per-shader options/screens, profile selection, actual internal resolution, shadow/lighting/water quality, reload, compilation progress/cancel/errors, metrics screen and stock-mode recovery. M5 consumes a generic/native typed option/profile schema; M6 later adapts shaders.properties/GLSL option discovery, PC profile inheritance and menu metadata into it, while M8 supplies conversion-report adapters. No PC parser is a prerequisite for this UI. Pending option edits do not destroy active rendering. Atomic mod-owned settings; preserve old properties migration and manual disable.

**Difficulties:** GL-style file picker assumptions on Android Java; large lists/images; persistence after process kill; per-pack option invalidation/versioning; avoiding recompiles for runtime-only scalar settings. Metrics must not block render thread. UI explanations should describe visible effects and costs, keeping implementation details in diagnostic reports.

**Acceptance tests:** import invalid ZIP yields report without activation; switch/reload/cancel retains previous valid generation; options/profile survive restart and content-hash change resets stale options deliberately. Disabled features explain capability. No unrelated settings/world files change. UI test/model coverage plus in-game navigation. Metrics show unavailable GPU/thermal values honestly.

**Expected artifact:** JAR, settings schema/migration fixtures, UI captures and `docs/validation/M5.md`. A settings mock alone is not accepted.

**Real Android GPU testing:** touch/game navigation with unchanged input semantics, long paths/content URIs if supported, pause/rotation/resume during compile, stock recovery after failed activation, pack import memory. HUD and movement remain unchanged.

## M6 — PC pack frontend and explicitly small one-output subset

**Files/components:** `J/glsl/{IncludeResolver,PackPreprocessor,JavaPackParser,ProgramTranslator,UniformCatalog}.java`, `J/pack/JavaShaderPackLoader.java`, ProgramSpec/binding planner extensions; `T/glsl/{PreprocessorTest,StagePairTest,UniformLayoutTest,JavaPackRequirementsTest}.java`; original PC subset fixtures in canonical corpus.

**Dependencies:** M3 world semantics and M5 report/options UI; selected parser/preprocessor licenses and dependencies inventoried. M1 compiler/reflection validated; use shaderc's Vulkan target, not OpenGL SPIR-V decorations. Decide include dialect explicitly (Iris expands include graph before preprocessing; Vitrail evaluates conditional inclusion differently).

**Features:** pack directory/ZIP structure, shaders.properties/options/profiles, dimensions/program fallback; version/macros/include source maps; grouped vertex/fragment translation, legacy inputs/matrices and supported uniform/sampler aliases; deterministic explicit Vulkan locations/bindings. Initial activation is **only** for shaders whose required data/stages/one-output graph are genuinely available. Expose frontend-only/compile-only status independently from render-supported.

**Difficulties:** parser grammar/macros/reserved-name collisions; arrays/matrices/struct std140 layout; uniforms that need correct inverse/previous matrices and update times; GL clip/texture/depth conventions; alpha/blend/state directives and program fallbacks. Token translation is possible but requires semantic symbol/interface tracking; regex replacement alone is insufficient. Vitrail's newer-game descriptor assignment cannot be assumed here.

**Acceptance tests:** all required preprocess/interface/layout/source-map and convention fixtures in compatibility matrix; reject required unsupported MRT/shadow/compute/attributes rather than drop them. Stage-pair reflection and known pixel patterns verify values/location routing. At least one original complete small PC pack renders correctly across its declared world families/profile, with documented omissions disqualifying broader support.

**Expected artifact:** JAR, owned PC subset fixture pack, machine-readable requirements/report and `docs/validation/M6.md`. External pack reference trials are exploratory until exact revision/profile/device evidence exists.

**Real Android GPU testing:** actual translated outputs against desktop Iris captures of the same owned fixture; depth/culling/UV/matrix/uniform timing, weather/dimension/time changes and reload. Host compilation success is not pack support.

## M7 — Coordinated MRT extension and PC multipass semantics

**Files/components:** separate pinned VulkanMod backend patch to `vulkan/framebuffer/{Framebuffer,RenderPass}.java`, `vulkan/shader/{GraphicsPipeline,PipelineState}.java` and related format/cache-key/descriptor paths; PrismaNative `J/rendergraph/{TargetSchedule,HistoryResources}.java`, `J/glsl/{RenderTargetDirectives,PipelineStateDirectives}.java`, `J/backend/vulkanmod/VulkanModBackend.java`; MRT/flip/depth/history fixtures/tests.

**Dependencies:** M6/M2; actual Vulkan maxColorAttachments/per-format attachment/sample/filter/blend/MSAA limits; M4 for shadow programs; M3 for requested extended attributes/PBR. A source extension not available on the installed renderer is reported as such. Do not claim the docs authorize overwriting the working renderer installation.

**Features:** explicit supported attachment-count/format subset; output routing (including noncontiguous DRAWBUFFERS/RENDERTARGETS), independent blends where enabled, target sizes/clears/persistent halves, ordered begin/prepare/deferred/composite/final passes and declared depth snapshots. Integrate PC shadows with the real caster path, not a placeholder texture. History and previous matrices invalidate coherently on resize/reload/dimension/camera discontinuity.

**Difficulties:** changing one builder limit is insufficient; every attachment array, dynamic rendering format list, blend state and pipeline cache key must agree. Same-target feedback needs separate versions/images; integer targets cannot be replaced with normalized RGBA8. External packs assume particular pass opening/flipping/depth-copy semantics and can exceed mobile bandwidth dramatically.

**Acceptance tests:** output-index checkerboard, two composites read/write flipping, explicit flip=false, clear=false history, pre-translucent/pre-hand depth, disabled pass scheduling, dimension fallback, blend/format mismatch rejection. Device limits change acceptance deterministically. Desktop GPU/CPU Vulkan tests catch validation failures before Android; compare matched rendered diagnostics on device.

**Expected artifact:** separately identifiable backend patch/source artifact and PrismaNative JAR, fixture ZIPs, graph traces, format/capability report and `docs/validation/M7.md`. Pair source and binary hashes; baseline stock/native path remains available.

**Real Android GPU testing:** all supported MRT formats/counts/blends at working resolutions, depth snapshots/MSAA policy, history synchronization over many frames, tile store/load bandwidth, per-pack GPU/memory/thermal costs. Only tested exact pack/profile combinations enter compatibility registry.

## M8 — Bedrock visual resource importer

**Files/components:** `J/bedrock/{BedrockImporter,SchemaReaders,ResourceMapping,CompatibilityReport}.java`, `J/material/{TextureSetConverter,MaterialRegistry,TextureAtlasAdapter}.java`, native preset parameter adapters, `R/assets/prismanative/bedrock/{schema-support.json,vanilla-block-map.json,biome-map.json}`; original `.mcpack`/`.mcaddon` fixtures and schema/material/time tests.

**Dependencies:** M3 materials/TBN/atlas, M4 native lighting/water/fog/shadows and M5 report/preview/activation. Data-only importer and reports can be unit-tested before rendering is available; label generated material data separately from visually validated conversion.

**Features:** bounded resource-module containers and manifest/dependency precedence; version-normalized texture sets including MER/MERS/uniform values, normal/height intent, source-pack-local resolution, mapped vanilla block materials/biomes; keyframe phase conversion and known global/biome lighting/fog/sky/water/grading parameters. Content-addressed outputs in mod cache; original pack preserved. Per JSON pointer/material report: supported/approximated/unsupported/invalid, mapping, reason, profile/capability and visual downgrade. Never execute/install behaviors/scripts/worlds or proprietary renderer binaries.

**Difficulties:** current docs and older starter use different schema/file layouts; numeric version comparison, per-biome precedence, time wrapping and no-blend parameters; Bedrock-vs-Java UV/ID/animation differences; normal orientation and MERS alpha data; lux/exposure/spectral water parameters require calibration, not numeric copying. Imported emissive data is not gameplay illumination. Full RenderDragon reproduction remains out of scope.

**Acceptance tests:** archive budgets/traversal/duplicates/ambiguous roots/behavior-world rejection; independent channel ramps and MERS tie/precedence/normal-vs-height rules; old/new local lighting and shadow layouts; keyframe day seam and biome transitions; missing asset/mapping/schema reports before activation. Render mapped original block fixture and validate all six face normals, material mipmaps, underwater and cave/night behavior.

**Expected artifact:** JAR with importer, original tiny Bedrock fixture packs, converted native cache/artifact plus compatibility JSON, captures and `docs/validation/M8.md`. An archive opening or JSON report is not visual compatibility.

**Real Android GPU testing:** converted materials, atlas borders, lighting/exposure calibration, biome/water spatial blending, reload/size memory and thermal cost. One converted pack does not establish universal Bedrock support.

## M9 — Measured Pad7 profiles, adaptive scale and release evidence

**Files/components:** `J/performance/{ResolutionController,QualityController,LightSelector}.java`, new `J/metrics/ThermalMonitor.java` and extensions to M2's `FrameMetrics`/`GpuTimestampQueries` for mature telemetry; ShaderCache/pipeline-cache persistence, preset/profile JSON and benchmark tools/capture manifests; `T/performance/{ResolutionControllerTest,BudgetPolicyTest}.java`, `docs/validation/M9.md`.

**Dependencies:** M4/M5 stable native rendering and transaction/recovery; M7/M8 only for packs claiming those modes. Real Pad7/Android 16/driver/native-runtime access is mandatory; emulator or desktop lavapipe is insufficient for performance selection.

**Features:** timestamp queries with availability/wrap handling and asynchronous readback; separate CPU/GPU/presentation metrics, image allocation/retirement accounting and optional public-API thermal bridge. Hysteretic bounded resolution adapts only advertised-compatible effects; scale changes retire resources safely and reset affected history. Warm shader/pipeline caches use complete source/options/ABI/format/device-driver UUID keys with corrupt/incompatible fallback. Select point lights by bounded relevance, avoid unmeasured expensive defaults. Tune Performance/Balanced/Quality using A/B evidence.

**Difficulties:** no Android Context in a standard Fabric Java mod, optional launcher/JNI thermal access, release-driver AGI/counter restrictions, GPU-bound vs CPU-bound scale decisions, cache portability, sustained throttling/battery state. If GPU timing or thermal data is unavailable, explicitly show unavailable and use conservative policies; do not label present-wall time as GPU time.

**Acceptance tests:** deterministic synthetic timing/controller tests, no scale oscillation or scaling under CPU-only bottleneck, resource plateau after repeated resize/reload, corrupt-cache rebuild, warm/cold image equality, actual GPU metrics validity. Fixed-scene 20–30-minute runs record p50/p95/p99 CPU/GPU/frame intervals, late frames, memory high-water/steady-state, thermal state and quality captures. Report per-effect costs and settings; aspirational stable 60 FPS means whole-frame 16.67 ms budget, not 16.67 ms allocated to shaders. Publish misses honestly.

**Expected artifact:** candidate release JAR/preset ZIPs with checksums/source IDs, exact tested compatibility registry, recommended measured device settings, sustained benchmark/capture bundle and recovery instructions. Optional SSR/AO/bloom require separate switchable experiments and measured cost before inclusion; no implementation requirement to add them for release.

**Real Android GPU testing:** the full acceptance surface; especially hot/cold sustained runs, actual rendering/native libraries/driver, visual quality and motion, frame pacing, lifecycle, input/HUD non-regression. A stable average FPS alone does not pass.

## Review gates and stop conditions

After this audit, approve the module contracts and M0 scope first. Do not start the whole engine in one task. M0 stops short of advertising a renderer ABI if installed artifacts/native tests are missing. M2 cannot activate offscreen rendering until the world/UI seam is proven. M3 cannot advertise PBR/PC attributes with guessed normals or IDs. M7 requires an explicit backend extension and supported device formats. M8 cannot label an imported pack visually supported from parsing alone. M9 cannot manufacture a 60 FPS result from a desktop build.

For untested features retain the previous working renderer and publish the exact missing evidence, following [TESTING_STRATEGY.md](TESTING_STRATEGY.md). Architectural alternatives and backend constraints are in [ARCHITECTURE.md](ARCHITECTURE.md); promised compatibility must stay bounded by [COMPATIBILITY_MATRIX.md](COMPATIBILITY_MATRIX.md).
